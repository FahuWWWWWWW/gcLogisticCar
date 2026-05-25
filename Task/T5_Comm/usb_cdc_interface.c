/**
 ******************************************************************************
 * @file    usb_cdc_interface.c
 * @brief   USB CDC 虚拟串口 FreeRTOS 接口层（T5_Comm）
 ******************************************************************************
 */

#include "usb_cdc_interface.h"
#include "T5_Comm.h"
#include "comm_led.h"
#include "usbd_cdc_if.h"
#include "rtt_channel.h"
#include <stdarg.h>
#include <stdio.h>

/* 会话超时必须用 FreeRTOS tick（与 NoteHostActivityFromISR 一致，勿用 HAL_GetTick/TIM6） */
static uint32_t usb_cdc_now_tick(void)
{
    return (uint32_t)xTaskGetTickCount();
}

StreamBufferHandle_t g_cdc_rx_stream = NULL;
StreamBufferHandle_t g_cdc_tx_stream = NULL;
SemaphoreHandle_t g_cdc_tx_sem = NULL;
SemaphoreHandle_t g_cdc_printf_mutex = NULL;
volatile uint8_t g_cdc_connected = 0;
static uint32_t s_host_last_activity_tick;
static uint8_t s_host_session_active;

void USB_CDC_Interface_Init(void)
{
    RTT_LogPrintf(RTT_TERM_LOG, "[USB_CDC] Interface Init Start\r\n");

    g_cdc_rx_stream = xStreamBufferCreate(USB_CDC_RX_STREAM_SIZE, USB_CDC_TRIGGER_LEVEL);
    if (g_cdc_rx_stream == NULL) {
        while (1) {
        }
    }

    g_cdc_tx_stream = xStreamBufferCreate(USB_CDC_TX_STREAM_SIZE, USB_CDC_TRIGGER_LEVEL);
    if (g_cdc_tx_stream == NULL) {
        while (1) {
        }
    }

    g_cdc_tx_sem = xSemaphoreCreateBinary();
    if (g_cdc_tx_sem == NULL) {
        while (1) {
        }
    }
    xSemaphoreGive(g_cdc_tx_sem);

    g_cdc_printf_mutex = xSemaphoreCreateMutex();
    if (g_cdc_printf_mutex == NULL) {
        while (1) {
        }
    }

    if (xTaskCreate(T5_Comm_USB_TxTask, "USB_TX", 256, NULL, 2, NULL) != pdPASS) {
        while (1) {
        }
    }
    if (xTaskCreate(T5_Comm_USB_RxTask, "USB_RX", 256, NULL, 2, NULL) != pdPASS) {
        while (1) {
        }
    }

    RTT_LogPrintf(RTT_TERM_LOG, "[USB_CDC] Interface Init Complete\r\n");
}

uint8_t USB_CDC_IsConnected(void)
{
    return g_cdc_connected;
}

void USB_CDC_NoteHostActivityFromISR(void)
{
    /* 部分主机不发 DTR，但有数据；收到首包即视为会话建立以便应答 */
    if (!g_cdc_connected) {
        g_cdc_connected = 1U;
        s_host_session_active = 1U;
        CommLed_OnUsbLink(1U);
    }
    s_host_last_activity_tick = xTaskGetTickCountFromISR();
    if (!s_host_session_active) {
        s_host_session_active = 1U;
        CommLed_OnUsbLink(1U);
    }
}

void USB_CDC_NoteHostActivity(void)
{
    s_host_last_activity_tick = usb_cdc_now_tick();
    s_host_session_active = 1U;
}

uint8_t USB_CDC_IsHostSessionActive(void)
{
    if (!g_cdc_connected) {
        return 0U;
    }
    if (!s_host_session_active) {
        return 0U;
    }
    if (s_host_last_activity_tick == 0U) {
        /* DTR 已置位、尚未收到数据：视为已打开串口 */
        return 1U;
    }
    return (uint8_t)((usb_cdc_now_tick() - s_host_last_activity_tick) <
                     pdMS_TO_TICKS(USB_CDC_HOST_SESSION_TIMEOUT_MS));
}

void USB_CDC_PollHostSession(void)
{
    if (!g_cdc_connected) {
        if (s_host_session_active) {
            s_host_session_active = 0U;
            CommLed_OnUsbLink(0U);
        }
        return;
    }
    if (s_host_session_active && !USB_CDC_IsHostSessionActive()) {
        /* 仅灭灯/会话标记；保留 g_cdc_connected(DTR) 以免影响 USB_CDC_Send 应答 */
        s_host_session_active = 0U;
        CommLed_OnUsbLink(0U);
        RTT_LogPrintf(RTT_TERM_TASK, "[USB_CDC] host session timeout (PC likely closed port)\r\n");
    }
}

size_t USB_CDC_Send(const uint8_t *data, size_t len, uint32_t timeout_ms)
{
    TickType_t timeout;

    /* 应答发送不依赖 DTR 标志（避免 g_cdc_connected 未置位导致 0/6 超时） */
    if (g_cdc_tx_stream == NULL || data == NULL || len == 0) {
        return 0;
    }

    timeout = (timeout_ms == 0) ? 0 : pdMS_TO_TICKS(timeout_ms);
    return xStreamBufferSend(g_cdc_tx_stream, data, len, timeout);
}

size_t USB_CDC_SendFromISR(const uint8_t *data, size_t len)
{
    BaseType_t woken = pdFALSE;
    size_t sent;

    if (g_cdc_tx_stream == NULL || data == NULL || len == 0) {
        return 0;
    }

    sent = xStreamBufferSendFromISR(g_cdc_tx_stream, data, len, &woken);
    portYIELD_FROM_ISR(woken);
    return sent;
}

size_t USB_CDC_Receive(uint8_t *buf, size_t max_len, uint32_t timeout_ms)
{
    TickType_t timeout;

    if (g_cdc_rx_stream == NULL || buf == NULL || max_len == 0) {
        return 0;
    }

    timeout = (timeout_ms == 0) ? 0 : pdMS_TO_TICKS(timeout_ms);
    return xStreamBufferReceive(g_cdc_rx_stream, buf, max_len, timeout);
}

void USB_CDC_Printf(const char *fmt, ...)
{
    static char buf[256];
    va_list args;

    if (g_cdc_printf_mutex == NULL || fmt == NULL) {
        return;
    }

    if (xSemaphoreTake(g_cdc_printf_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        va_start(args, fmt);
        int len = vsnprintf(buf, sizeof(buf), fmt, args);
        va_end(args);

        if (len > 0 && len < (int)sizeof(buf)) {
            USB_CDC_Send((uint8_t *)buf, (size_t)len, 100);
        }
        xSemaphoreGive(g_cdc_printf_mutex);
    }
}

void USB_CDC_SetConnected(uint8_t connected)
{
    g_cdc_connected = connected;
    if (connected) {
        s_host_session_active = 1U;
        s_host_last_activity_tick = 0U;
        CommLed_OnUsbLink(1U);
    } else {
        s_host_session_active = 0U;
        s_host_last_activity_tick = 0U;
        CommLed_OnUsbLink(0U);
    }
}
