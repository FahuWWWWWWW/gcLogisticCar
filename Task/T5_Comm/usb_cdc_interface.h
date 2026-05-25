/**
 ******************************************************************************
 * @file    usb_cdc_interface.h
 * @brief   USB CDC 虚拟串口 FreeRTOS 接口层（T5_Comm）
 ******************************************************************************
 */

#ifndef USB_CDC_INTERFACE_H
#define USB_CDC_INTERFACE_H

#include <stdint.h>
#include <stddef.h>
#include "FreeRTOS.h"
#include "task.h"
#include "stream_buffer.h"
#include "semphr.h"

#define USB_CDC_RX_STREAM_SIZE   512
#define USB_CDC_TX_STREAM_SIZE   512
#define USB_CDC_TRIGGER_LEVEL    1

extern StreamBufferHandle_t g_cdc_rx_stream;
extern StreamBufferHandle_t g_cdc_tx_stream;
extern SemaphoreHandle_t g_cdc_tx_sem;
extern volatile uint8_t g_cdc_connected;

/** 主机会话无收包超时（FreeRTOS tick，用于 LED；不清 DTR 以免影响应答发送） */
#define USB_CDC_HOST_SESSION_TIMEOUT_MS  1500U

void USB_CDC_Interface_Init(void);
uint8_t USB_CDC_IsConnected(void);
/** 1=PC 端串口会话仍有效（DTR + 未超时）；单方面关串口后约 1.5s 变 0 */
uint8_t USB_CDC_IsHostSessionActive(void);
void USB_CDC_NoteHostActivity(void);
void USB_CDC_NoteHostActivityFromISR(void);
void USB_CDC_PollHostSession(void);
size_t USB_CDC_Send(const uint8_t *data, size_t len, uint32_t timeout_ms);
size_t USB_CDC_SendFromISR(const uint8_t *data, size_t len);
size_t USB_CDC_Receive(uint8_t *buf, size_t max_len, uint32_t timeout_ms);
void USB_CDC_Printf(const char *fmt, ...);
void USB_CDC_SetConnected(uint8_t connected);

#endif
