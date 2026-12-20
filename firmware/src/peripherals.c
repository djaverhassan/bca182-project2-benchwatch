/* HW1.1 SK6805 matrix: PA7 data, PF2 active-low buffer enable.
 * TIM1 update -> DMA2 stream5/channel6 -> GPIOA BSRR, three 416.7 ns
 * slots per bit at 168 MHz. DMA keeps waveform timing independent of tasks.
 * Nineteen pixels, GRB, deliberately low brightness. */
#include "main.h"
#include "peripherals.h"
#include "FreeRTOS.h"
#include "task.h"
static DMA_HandleTypeDef matrix_dma;
static uint32_t waveform[19*24*3];
static volatile uint32_t ir_count;
void EXTI9_5_IRQHandler(void)
{
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_8)) {
        __HAL_GPIO_EXTI_CLEAR_IT(GPIO_PIN_8); ++ir_count;
    }
}
uint32_t ir_edges(void) { return ir_count; }
bool card_present(void) { return HAL_GPIO_ReadPin(GPIOF,GPIO_PIN_3)==GPIO_PIN_RESET; }
void peripherals_init(void)
{
    GPIO_InitTypeDef g={.Mode=GPIO_MODE_OUTPUT_PP,.Speed=GPIO_SPEED_FREQ_VERY_HIGH};
    HAL_GPIO_WritePin(GPIOA,GPIO_PIN_7,GPIO_PIN_RESET);
    g.Pin=GPIO_PIN_7; HAL_GPIO_Init(GPIOA,&g);
    HAL_GPIO_WritePin(GPIOF,GPIO_PIN_2,GPIO_PIN_RESET);
    g.Pin=GPIO_PIN_2; HAL_GPIO_Init(GPIOF,&g);
    g.Mode=GPIO_MODE_INPUT; g.Pull=GPIO_PULLUP;
    g.Pin=GPIO_PIN_3; HAL_GPIO_Init(GPIOF,&g);
    g.Pin=GPIO_PIN_1|GPIO_PIN_5; HAL_GPIO_Init(GPIOC,&g);
    g.Pin=GPIO_PIN_8; g.Mode=GPIO_MODE_IT_FALLING; HAL_GPIO_Init(GPIOF,&g);
    HAL_NVIC_SetPriority(EXTI9_5_IRQn,7,0); HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);
    /* IR emitter is inactive unless a future tested transmitter driver owns it. */
    g.Pin=GPIO_PIN_1; g.Mode=GPIO_MODE_OUTPUT_PP; g.Pull=GPIO_NOPULL;
    HAL_GPIO_WritePin(GPIOB,GPIO_PIN_1,GPIO_PIN_RESET); HAL_GPIO_Init(GPIOB,&g);
    __HAL_RCC_DMA2_CLK_ENABLE(); __HAL_RCC_TIM1_CLK_ENABLE();
    matrix_dma.Instance=DMA2_Stream5; matrix_dma.Init.Channel=DMA_CHANNEL_6;
    matrix_dma.Init.Direction=DMA_MEMORY_TO_PERIPH;
    matrix_dma.Init.PeriphInc=DMA_PINC_DISABLE; matrix_dma.Init.MemInc=DMA_MINC_ENABLE;
    matrix_dma.Init.PeriphDataAlignment=DMA_PDATAALIGN_WORD;
    matrix_dma.Init.MemDataAlignment=DMA_MDATAALIGN_WORD;
    matrix_dma.Init.Mode=DMA_NORMAL; matrix_dma.Init.Priority=DMA_PRIORITY_LOW;
    matrix_dma.Init.FIFOMode=DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&matrix_dma)!=HAL_OK) Error_Handler();
    TIM1->PSC=0; TIM1->ARR=69; TIM1->EGR=TIM_EGR_UG;
}
bool matrix_status(bool alarm)
{
    const uint32_t high=GPIO_PIN_7,low=(uint32_t)GPIO_PIN_7<<16;
    unsigned n=0;
    /* Green means all three sensors valid; red means unavailable or movement. */
    uint32_t colour=alarm?0x000600:0x060000;
    for (unsigned pixel=0;pixel<19;pixel++) {
        for (int bit=23;bit>=0;bit--) {
            waveform[n++]=high;
            waveform[n++]=(colour&(1U<<bit))?high:low;
            waveform[n++]=low;
        }
    }
    TIM1->CR1=0; TIM1->CNT=0;
    if (HAL_DMA_Start(&matrix_dma,(uint32_t)waveform,(uint32_t)&GPIOA->BSRR,n)!=HAL_OK) return false;
    TIM1->DIER=TIM_DIER_UDE; TIM1->CR1=TIM_CR1_CEN;
    /* Wait by sleeping; waveform itself is hardware driven. */
    vTaskDelay(pdMS_TO_TICKS(2));
    bool ok=HAL_DMA_PollForTransfer(&matrix_dma,HAL_DMA_FULL_TRANSFER,2)==HAL_OK;
    TIM1->CR1=0; TIM1->DIER=0;
    if (!ok) (void)HAL_DMA_Abort(&matrix_dma);
    GPIOA->BSRR=low;
    vTaskDelay(pdMS_TO_TICKS(1));
    return ok;
}
