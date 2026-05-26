/**
 * @file    bsp_delay.h
 * @brief   调度器感知的延时辅助（FreeRTOS / 裸机自动切换）
 * @note    在 osKernelStart 之前自动用 HAL_Delay；之后自动用 osDelay
 *          所有 BSP/Modules 层应优先使用本接口，避免在任务中阻塞调度器
 */

#ifndef __BSP_DELAY_H__
#define __BSP_DELAY_H__

#include <stdint.h>

/**
 * @brief  调度器感知的毫秒延时
 * @param  ms: 延时毫秒数
 * @retval None
 * @note   - 调度器未启动时：使用 HAL_Delay（忙等 SysTick）
 *         - 调度器运行中：使用 osDelay（让出 CPU）
 *         - ISR 中调用：直接返回（禁止阻塞 ISR）
 */
void BSP_DelayMs(uint32_t ms);

#endif /* __BSP_DELAY_H__ */
