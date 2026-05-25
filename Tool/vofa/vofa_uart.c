/**
 * ============================================================================
 * @file    vofa_uart.c
 * @brief   VOFA+ JustFloat 协议发送：发送 float 数组 + 固定帧尾 0x00 0x00 0x80 0x7F。
 * ============================================================================
 * 重要提醒：
 * - 当前实现使用 HAL_UART_Transmit 且 timeout=HAL_MAX_DELAY，为“阻塞发送”。
 * - 若在 FFT/闭环等实时路径中高频调用，可能拉长主循环周期并影响采样/控制稳定性。
 * - 如需长期在线波形，可考虑替换为 UART DMA/空闲中断发送（但这属于功能扩展，不在本次注释改动范围）。
 */

#include "vofa_uart.h"

#include <stddef.h>

void Vofa_SendJustFloatByUart(UART_HandleTypeDef *huart, const float *data, uint16_t count)
{
    const uint8_t tail[4] = {0x00, 0x00, 0x80, 0x7F};

    if (huart == NULL || data == NULL || count == 0U)
    {
        return;
    }

    (void)HAL_UART_Transmit(huart, (uint8_t *)data, (uint16_t)(count * sizeof(float)), HAL_MAX_DELAY);
    (void)HAL_UART_Transmit(huart, (uint8_t *)tail, sizeof(tail), HAL_MAX_DELAY);
}