#include "main.h"
#include "app.h"
#include "sensors.h"
#include "network.h"
#include "console.h"
#include "lcd.h"
#include "peripherals.h"
#include "task.h"
#include <stdio.h>
#include <string.h>

QueueHandle_t sample_queue, command_queue, ack_queue;
char boot_id[17];
volatile uint32_t command_drops, sensor_cycles, control_late_ms;
static volatile bool actual, locked;
static TaskHandle_t sensors_handle, control_handle;
bool app_output(void) { return actual; }
bool app_local_lock(void) { return locked; }

static void set_output(bool on)
{
    HAL_GPIO_WritePin(BOARD_LED_R_GPIO_Port, BOARD_LED_R_Pin, on?GPIO_PIN_RESET:GPIO_PIN_SET);
    actual=HAL_GPIO_ReadPin(BOARD_LED_R_GPIO_Port, BOARD_LED_R_Pin)==GPIO_PIN_RESET;
}
static void sensor_task(void *arg)
{
    (void)arg;
    TickType_t wake=xTaskGetTickCount();
    uint32_t events=0; bool was_moving=false;
    for (;;) {
        Sample s={0}; sensors_read(&s);
        if ((s.valid&MOTION) && s.moved && !was_moving) ++events;
        was_moving=(s.valid&MOTION) && s.moved;
        s.sequence=++sensor_cycles; s.motion_events=events;
        xQueueOverwrite(sample_queue,&s);
        vTaskDelayUntil(&wake,pdMS_TO_TICKS(250));
    }
}
static void control_task(void *arg)
{
    (void)arg;
    TickType_t wake=xTaskGetTickCount();
    uint32_t local_at=0, tone_at=0, old_events=0;
    unsigned left=0,right=0;
    char recent[16][33]={{0}}; unsigned slot=0;
    for (;;) {
        uint32_t now=xTaskGetTickCount();
        uint32_t late=now-wake;
        if (late>control_late_ms) control_late_ms=late;
        left=((left<<1)|(HAL_GPIO_ReadPin(GPIOC,KEY_ACK)==GPIO_PIN_RESET))&7;
        right=((right<<1)|(HAL_GPIO_ReadPin(GPIOC,KEY_TEST)==GPIO_PIN_RESET))&7;
        static bool left_held,right_held;
        if ((left==7&&!left_held)||(right==7&&!right_held)) {
            set_output(left==7?false:!actual); locked=true; local_at=now;
        }
        left_held=left==7; right_held=right==7;
        if (locked && now-local_at>=10000) locked=false;
        Command c;
        if (xQueueReceive(command_queue,&c,0)==pdPASS) {
            Ack a={.ms=now,.reason="ok"}; strcpy(a.id,c.id);
            bool duplicate=false;
            for (unsigned i=0;i<16;i++) if (!strcmp(recent[i],c.id)) duplicate=true;
            if (!command_fresh(&c,boot_id,now)) a.reason="expired_or_wrong_boot";
            else if (locked) a.reason="local_override";
            else if (duplicate) a.reason="duplicate";
            else if (!uxQueueSpacesAvailable(ack_queue)) a.reason="ack_queue_full";
            else {
                set_output(c.on); a.accepted=true;
                strcpy(recent[slot++%16],c.id);
            }
            a.on=actual;
            if (xQueueSend(ack_queue,&a,0)!=pdPASS) ++command_drops;
        }
        Sample s;
        if (xQueuePeek(sample_queue,&s,0)==pdPASS && s.motion_events!=old_events) {
            old_events=s.motion_events; tone_at=now;
        }
        buzzer_set(tone_at && now-tone_at<100);
        HAL_GPIO_WritePin(BOARD_LED_B_GPIO_Port,BOARD_LED_B_Pin,(now/500)%2?GPIO_PIN_SET:GPIO_PIN_RESET);
        vTaskDelayUntil(&wake,pdMS_TO_TICKS(20));
    }
}
static void row(unsigned y,const char *text,uint16_t colour)
{
    lcd_fill_rect(4,y,232,20,LCD_BLACK);
    lcd_draw_string(4,y,text,LCD_FONT_16,colour,LCD_BLACK);
}
static void display_task(void *arg)
{
    (void)arg;
    lcd_clear(LCD_BLACK);
    row(4,"BenchWatch | HW1.1",LCD_CYAN);
    NetState net=NET_START;
    for (;;) {
        Sample s={0}; char line[40];
        (void)xQueuePeek(sample_queue,&s,0);
        if ((uint32_t)(xTaskGetTickCount()-s.ms)>3000) s.valid=0;
        (void)network_receive(&net);
        if (s.valid&CLIMATE) snprintf(line,sizeof line,"T %d.%u C  RH %u.%u %%",s.temp_dC/10,(unsigned)(s.temp_dC<0?-s.temp_dC:s.temp_dC)%10,s.humidity_dPct/10,s.humidity_dPct%10);
        else strcpy(line,"Climate unavailable");
        row(32,line,LCD_WHITE);
        if (s.valid&LIGHT) snprintf(line,sizeof line,"Light %u lx",s.lux);
        else strcpy(line,"Light unavailable");
        row(56,line,LCD_WHITE);
        if (s.valid&PROXIMITY) snprintf(line,sizeof line,"Proximity %u count",s.proximity);
        else strcpy(line,"Proximity unavailable");
        row(80,line,LCD_WHITE);
        if (s.valid&MOTION) snprintf(line,sizeof line,"XYZ %d %d %d mg",s.x_mg,s.y_mg,s.z_mg);
        else strcpy(line,"IMU unavailable");
        row(104,line,LCD_WHITE);
        snprintf(line,sizeof line,"Motion events %lu",(unsigned long)s.motion_events); row(128,line,s.moved?LCD_ORANGE:LCD_WHITE);
        snprintf(line,sizeof line,"LED %s %s",actual?"ON":"OFF",locked?"LOCAL LOCK":""); row(152,line,LCD_GREEN);
        snprintf(line,sizeof line,"WiFi %s valid=%02x",network_name(net),s.valid); row(176,line,LCD_WHITE);
        row(200,"LEFT off | RIGHT toggle",LCD_GRAY);
        bool matrix_ok=matrix_status(s.valid!=ALL_READINGS || s.moved);
        uint32_t rtc_s=0; bool rtc_ok=rtc_seconds(&rtc_s);
        console_printf("rtc_running=%u rtc_unsynced_seconds=%lu output_on=%u local_lock=%u\r\n",rtc_ok,(unsigned long)rtc_s,actual,locked);
        console_printf("matrix_dma=%u ir_edges=%lu card_present=%u up=%u down=%u\r\n",matrix_ok,(unsigned long)ir_edges(),card_present(),HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_5)==GPIO_PIN_RESET,HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_1)==GPIO_PIN_RESET);
        console_printf("sample=%lu ms=%lu valid=%02x T10=%d RH10=%u light=%u prox=%u\r\n",(unsigned long)s.sequence,(unsigned long)s.ms,s.valid,s.temp_dC,s.humidity_dPct,s.lux,s.proximity);
        console_printf("accel_mg=%d,%d,%d gyro_dps10=%d,%d,%d events=%lu\r\n",s.x_mg,s.y_mg,s.z_mg,s.gx_dps10,s.gy_dps10,s.gz_dps10,(unsigned long)s.motion_events);
        console_printf("heap_min=%lu sensor_stack=%u control_stack=%u late_ms=%lu cmd_drops=%lu\r\n",(unsigned long)xPortGetMinimumEverFreeHeapSize(),(unsigned)uxTaskGetStackHighWaterMark(sensors_handle),(unsigned)uxTaskGetStackHighWaterMark(control_handle),(unsigned long)control_late_ms,(unsigned long)command_drops);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}
void start_application(void)
{
    MX_I2C2_Init(); aht_init(); buzzer_init(); set_output(false); peripherals_init();
    /* Unique boot session from the hardware RNG. No fabricated wall clock. */
    __HAL_RCC_RNG_CLK_ENABLE();
    RNG_HandleTypeDef rng={.Instance=RNG}; uint32_t a,b;
    if (HAL_RNG_Init(&rng)!=HAL_OK || HAL_RNG_GenerateRandomNumber(&rng,&a)!=HAL_OK || HAL_RNG_GenerateRandomNumber(&rng,&b)!=HAL_OK) Error_Handler();
    snprintf(boot_id,sizeof boot_id,"%08lx%08lx",(unsigned long)a,(unsigned long)b);
    HAL_RNG_DeInit(&rng);
    console_printf("AHT model=%u boot=%s; no wall clock; LED defaults OFF\r\n",AHT_MODEL,boot_id);
    sample_queue=xQueueCreate(1,sizeof(Sample));
    command_queue=xQueueCreate(8,sizeof(Command)); ack_queue=xQueueCreate(8,sizeof(Ack));
    if (!sample_queue||!command_queue||!ack_queue) Error_Handler();
    if (xTaskCreate(sensor_task,"sensors",768,NULL,2,&sensors_handle)!=pdPASS ||
        xTaskCreate(control_task,"control",1024,NULL,3,&control_handle)!=pdPASS ||
        xTaskCreate(display_task,"display",768,NULL,1,NULL)!=pdPASS) Error_Handler();
    network_create();
}
