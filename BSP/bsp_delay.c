/**
 * @file    bsp_delay.c
 * @brief   调度器感知的延时辅助实现
 */

#include "bsp_delay.h"
#include "stm32f4xx_hal.h"
#include "FreeRTOS.h"
#include "task.h"
#include "cmsis_os2.h"

/**
 * @brief  判断当前是否在 ISR 上下文
 */
static inline uint32_t is_in_isr(void)
{
    /* SCB->ICSR 的 VECTACTIVE 字段非 0 表示当前处于 ISR */
    return (SCB->ICSR & SCB_ICSR_VECTACTIVE_Msk);
}

/**
 * @brief  调度器感知的毫秒延时
 */
void BSP_DelayMs(uint32_t ms)
{
    if (ms == 0)
    {
        return;
    }

    /* ISR 中禁止阻塞延时，直接返回 */
    if (is_in_isr())
    {
        return;
    }

    /* 调度器未启动时使用 HAL_Delay（busy-wait SysTick） */
    if (osKernelGetState() != osKernelRunning)
    {
        HAL_Delay(ms);
        return;
    }

    /* 调度器运行中使用 osDelay（让出 CPU） */
    osDelay(pdMS_TO_TICKS(ms));
}
