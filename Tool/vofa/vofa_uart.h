#ifndef __VOFA_UART_H__
#define __VOFA_UART_H__

#include <stdint.h>
#include "usart.h"

/**
 * @brief 按 VOFA+ JustFloat 协议通过 UART 发送浮点数组。
 * @param huart UART 句柄
 * @param data  浮点数据首地址
 * @param count 浮点元素个数
 */
void Vofa_SendJustFloatByUart(UART_HandleTypeDef *huart, const float *data, uint16_t count);

#endif /* __VOFA_UART_H__ */