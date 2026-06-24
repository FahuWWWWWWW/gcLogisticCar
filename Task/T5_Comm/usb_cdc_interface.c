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



static uint32_t usb_cdc_now_tick(void)

{

    return (uint32_t)xTaskGetTickCount();

}



StreamBufferHandle_t g_cdc_rx_stream = NULL;

StreamBufferHandle_t g_cdc_tx_stream = NULL;

SemaphoreHandle_t g_cdc_tx_sem = NULL;

SemaphoreHandle_t g_cdc_printf_mutex = NULL;

volatile uint8_t g_cdc_connected = 0;



static uint32_t s_boot_guard_tick;

static uint8_t s_host_serial_open;

static uint8_t s_host_session_active;

static uint8_t s_host_dtr_asserted;

static uint32_t s_host_dtr_low_tick;



static void usb_cdc_host_serial_open(const char *reason)

{

    g_cdc_connected = 1U;

    s_host_serial_open = 1U;

    s_host_session_active = 1U;

    s_host_dtr_low_tick = 0U;

    CommLed_OnUsbLink(1U);

    RTT_LogPrintf(RTT_TERM_T5, "[USB_CDC] serial open (%s)\r\n", reason);

}



static void usb_cdc_host_serial_open_isr(void)

{

    g_cdc_connected = 1U;

    s_host_serial_open = 1U;

    s_host_session_active = 1U;

    s_host_dtr_low_tick = 0U;

}



static void usb_cdc_host_serial_close(const char *reason)

{

    s_host_serial_open = 0U;

    s_host_session_active = 0U;

    s_host_dtr_asserted = 0U;

    s_host_dtr_low_tick = 0U;

    CommLed_OnUsbLink(0U);

    RTT_LogPrintf(RTT_TERM_T5, "[USB_CDC] serial close (%s)\r\n", reason);

}



void USB_CDC_Interface_Init(void)

{

    s_boot_guard_tick = usb_cdc_now_tick();

    s_host_serial_open = 0U;

    s_host_session_active = 0U;

    s_host_dtr_asserted = 0U;

    s_host_dtr_low_tick = 0U;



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



void USB_CDC_OnSetLineCoding(void)

{

    uint32_t now = usb_cdc_now_tick();



    if ((now - s_boot_guard_tick) < pdMS_TO_TICKS(USB_CDC_BOOT_LINE_CODING_IGNORE_MS)) {

        return;

    }

    usb_cdc_host_serial_open("line_coding");

}



void USB_CDC_SetConnected(uint8_t connected)

{

    if (connected) {

        s_host_dtr_asserted = 1U;

        usb_cdc_host_serial_open("dtr");

    } else {

        g_cdc_connected = 0U;

        usb_cdc_host_serial_close("usb deinit");

    }

}



void USB_CDC_OnHostPortCloseRequest(void)
{
    s_host_dtr_asserted = 0U;
    s_host_dtr_low_tick = 0U;
    if (s_host_serial_open) {
        usb_cdc_host_serial_close("dtr low");
    }
}



void USB_CDC_NoteHostActivityFromISR(void)

{

    if (!s_host_serial_open) {

        usb_cdc_host_serial_open_isr();

    }

    if (!g_cdc_connected) {

        g_cdc_connected = 1U;

    }

}



void USB_CDC_NoteHostActivity(void)

{

    if (!s_host_serial_open) {

        usb_cdc_host_serial_open("rx");

    }

}



uint8_t USB_CDC_IsHostSessionActive(void)

{

    return (uint8_t)(s_host_serial_open && s_host_session_active);

}



void USB_CDC_PollHostSession(void)

{

    if (!g_cdc_connected) {

        if (s_host_session_active) {

            usb_cdc_host_serial_close("usb down");

        }

    }
}



size_t USB_CDC_Send(const uint8_t *data, size_t len, uint32_t timeout_ms)

{

    TickType_t timeout;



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


