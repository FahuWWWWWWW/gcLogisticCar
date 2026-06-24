#include "hmi_uart.h"
#include "hmi_protocol.h"
#include "usart.h"
#include "rtt_channel.h"

static uint8_t s_rx_byte;

void HMI_UART_Init(void)
{
    if (HAL_UART_Receive_IT(&huart5, &s_rx_byte, 1) != HAL_OK) {
        RTT_LOG_T8("[HMI] UART5 RX IT start failed\n");
    }
}

void HMI_UART_Send(const uint8_t *data, size_t len)
{
    HAL_UART_Transmit(&huart5, (uint8_t *)data, len, 100);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == UART5) {
        HMI_Proto_FeedByte(s_rx_byte);
        HAL_UART_Receive_IT(&huart5, &s_rx_byte, 1);
    }
}
