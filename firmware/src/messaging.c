/* Raw lwIP MQTT API: called only by the network task. All task crossings copy. */
#include "app.h"
#include "settings.h"
#include "console.h"
#include "task.h"
#include "lwip/apps/mqtt.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define TELEMETRY TOPIC_ROOT "/telemetry"
#define STATUS TOPIC_ROOT "/status"
#define CMD TOPIC_ROOT "/cmd/indicator"
#define ACK TOPIC_ROOT "/ack"
static mqtt_client_t *client;
static bool connecting, subscribed, incoming_ok;
static uint32_t last_attempt,last_report,sequence,publish_errors;
static char incoming[192],payload[1536];
static size_t incoming_size,expected;
static bool pending_ack;
static Ack held_ack;
static void request_done(void *arg,err_t err)
{
    (void)arg; if (err!=ERR_OK) ++publish_errors;
}
static err_t publish(const char *topic,const char *text)
{
    err_t e=mqtt_publish(client,topic,text,(u16_t)strlen(text),1,0,request_done,NULL);
    if (e!=ERR_OK) ++publish_errors;
    return e;
}
static void subscribed_cb(void *arg,err_t err)
{
    (void)arg; subscribed=err==ERR_OK;
    if (!subscribed) {++publish_errors; mqtt_disconnect(client); connecting=false;}
}
static void connected(mqtt_client_t *c,void *arg,mqtt_connection_status_t status)
{
    (void)arg; connecting=false; subscribed=false;
    console_printf("MQTT connection=%d\r\n",status);
    if (status==MQTT_CONNECT_ACCEPTED) {
        if (mqtt_subscribe(c,CMD,1,subscribed_cb,NULL)!=ERR_OK) mqtt_disconnect(c);
        last_report=xTaskGetTickCount()-5000;
    }
}
static void incoming_publish(void *arg,const char *topic,u32_t total)
{
    (void)arg; incoming_size=0; expected=total;
    incoming_ok=!strcmp(topic,CMD)&&total>0&&total<sizeof incoming;
    if (!incoming_ok) ++command_drops;
}
static void incoming_data(void *arg,const u8_t *data,u16_t len,u8_t flags)
{
    (void)arg;
    if (!incoming_ok) return;
    if (incoming_size+len>=sizeof incoming) {incoming_ok=false; ++command_drops; return;}
    memcpy(incoming+incoming_size,data,len); incoming_size+=len;
    if (flags&MQTT_DATA_FLAG_LAST) {
        Command c;
        if (incoming_size==expected && parse_command(incoming,incoming_size,&c)) {
            if (xQueueSend(command_queue,&c,0)!=pdPASS) ++command_drops;
        } else {
            ++command_drops;
            Ack reject={.accepted=false,.on=app_output(),.ms=xTaskGetTickCount(),.reason="malformed"};
            strcpy(reject.id,"invalid");
            if (xQueueSend(ack_queue,&reject,0)!=pdPASS) ++command_drops;
        }
    }
}
void messaging_init(void)
{
    client=mqtt_client_new();
    configASSERT(client);
    mqtt_set_inpub_callback(client,incoming_publish,incoming_data,NULL);
    last_attempt=(uint32_t)-5000;
}
void messaging_stop(void)
{
    if (client) mqtt_disconnect(client);
    connecting=subscribed=false;
    last_attempt=xTaskGetTickCount();
}
static void number(char *out,size_t size,int value,unsigned divisor,bool valid)
{
    if (!valid) snprintf(out,size,"null");
    else snprintf(out,size,"%s%u.%03u",value<0?"-":"",(unsigned)abs(value)/divisor,((unsigned)abs(value)%divisor)*1000/divisor);
}
static void report(uint32_t now)
{
    Sample s={0}; (void)xQueuePeek(sample_queue,&s,0);
    if (now-s.ms>3000) s.valid=0;
    char t[20],rh[20],lux[20],prox[20],axis[6][20];
    number(t,sizeof t,s.temp_dC,10,s.valid&CLIMATE); number(rh,sizeof rh,s.humidity_dPct,10,s.valid&CLIMATE);
    number(lux,sizeof lux,s.lux,1,s.valid&LIGHT); number(prox,sizeof prox,s.proximity,1,s.valid&PROXIMITY);
    const int values[]={s.x_mg,s.y_mg,s.z_mg,s.gx_dps10,s.gy_dps10,s.gz_dps10};
    for(unsigned i=0;i<6;i++) number(axis[i],20,values[i],i<3?1000:10,s.valid&MOTION);
    int n=snprintf(payload,sizeof payload,
        "{\"device_id\":\"%s\",\"boot_id\":\"%s\",\"sequence\":%lu,\"uptime_ms\":%lu,\"sample_ms\":%lu,\"valid\":%u,"
        "\"temperature_c\":%s,\"humidity_pct\":%s,\"light_lux\":%s,\"proximity\":%s,"
        "\"accel_x_g\":%s,\"accel_y_g\":%s,\"accel_z_g\":%s,\"gyro_x_dps\":%s,\"gyro_y_dps\":%s,\"gyro_z_dps\":%s,"
        "\"motion\":%s,\"motion_events\":%lu,\"output_on\":%s,\"local_lock\":%s,\"sensor_cycles\":%lu,"
        "\"heap_min_bytes\":%lu,\"control_late_ms\":%lu,\"command_drops\":%lu,\"publish_errors\":%lu}",
        DEVICE_ID,boot_id,(unsigned long)++sequence,(unsigned long)now,(unsigned long)s.ms,s.valid,t,rh,lux,prox,
        axis[0],axis[1],axis[2],axis[3],axis[4],axis[5],(s.valid&MOTION)?(s.moved?"true":"false"):"null",
        (unsigned long)s.motion_events,app_output()?"true":"false",app_local_lock()?"true":"false",
        (unsigned long)sensor_cycles,(unsigned long)xPortGetMinimumEverFreeHeapSize(),(unsigned long)control_late_ms,
        (unsigned long)command_drops,(unsigned long)publish_errors);
    if (n>0 && n<(int)sizeof payload) (void)publish(TELEMETRY,payload);
    snprintf(payload,sizeof payload,"{\"device_id\":\"%s\",\"boot_id\":\"%s\",\"online\":true,\"uptime_ms\":%lu,\"output_on\":%s,\"local_lock\":%s}",DEVICE_ID,boot_id,(unsigned long)now,app_output()?"true":"false",app_local_lock()?"true":"false");
    (void)publish(STATUS,payload);
}
void messaging_poll(bool ip_ready)
{
    if (!ip_ready || !client || !MQTT_PASSWORD[0]) return;
    uint32_t now=xTaskGetTickCount();
    if (!mqtt_client_is_connected(client)) {
        if (!connecting && now-last_attempt>=5000) {
            last_attempt=now; ip_addr_t address;
            if (!ipaddr_aton(MQTT_HOST,&address)) return;
            const struct mqtt_connect_client_info_t info={
                .client_id=DEVICE_ID,.client_user=MQTT_USER,.client_pass=MQTT_PASSWORD,.keep_alive=15,
                .will_topic=STATUS,.will_msg="{\"device_id\":\"" DEVICE_ID "\",\"online\":false}",.will_qos=1,.will_retain=0};
            connecting=mqtt_client_connect(client,&address,MQTT_PORT_NUMBER,connected,NULL,&info)==ERR_OK;
        }
        return;
    }
    if (!subscribed) return;
    if (!pending_ack) pending_ack=xQueueReceive(ack_queue,&held_ack,0)==pdPASS;
    if (pending_ack) {
        snprintf(payload,sizeof payload,"{\"device_id\":\"%s\",\"boot_id\":\"%s\",\"command_id\":\"%s\",\"accepted\":%s,\"output_on\":%s,\"uptime_ms\":%lu,\"reason\":\"%s\"}",DEVICE_ID,boot_id,held_ack.id,held_ack.accepted?"true":"false",held_ack.on?"true":"false",(unsigned long)held_ack.ms,held_ack.reason);
        if (publish(ACK,payload)==ERR_OK) pending_ack=false;
    }
    if (now-last_report>=5000) {last_report=now; report(now);}
}
