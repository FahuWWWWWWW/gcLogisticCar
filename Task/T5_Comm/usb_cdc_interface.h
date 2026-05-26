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



/** 上电后忽略首次枚举 Line Coding，避免「一上电就亮」 */

#define USB_CDC_BOOT_LINE_CODING_IGNORE_MS  2500U

/** 关串口：DTR 拉低持续该时间后灭灯（不关 g_cdc_connected，协议仍可发） */

#define USB_CDC_DTR_CLOSE_DEBOUNCE_MS       200U



void USB_CDC_Interface_Init(void);

uint8_t USB_CDC_IsConnected(void);

/** 1=PC 串口已打开（亮 LED）；无收包超时 */

uint8_t USB_CDC_IsHostSessionActive(void);

void USB_CDC_NoteHostActivity(void);

void USB_CDC_NoteHostActivityFromISR(void);

void USB_CDC_PollHostSession(void);

size_t USB_CDC_Send(const uint8_t *data, size_t len, uint32_t timeout_ms);

size_t USB_CDC_SendFromISR(const uint8_t *data, size_t len);

size_t USB_CDC_Receive(uint8_t *buf, size_t max_len, uint32_t timeout_ms);

void USB_CDC_Printf(const char *fmt, ...);



void USB_CDC_SetConnected(uint8_t connected);

void USB_CDC_OnSetLineCoding(void);

void USB_CDC_OnHostPortCloseRequest(void);



#endif


