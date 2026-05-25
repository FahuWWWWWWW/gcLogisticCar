/**
 * @file    T5_Comm.c
 * @brief   T5_Comm 任务：USB-CDC 与树莓派协议
 */

#include "T5_Comm.h"
#include "usb_cdc_interface.h"
#include "pi_protocol.h"
#include "comm_led.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

extern uint8_t CDC_Transmit_FS(uint8_t *Buf, uint16_t Len);

void T5_Comm_PlatformInit(void)
{
    CommLed_Init();
    USB_CDC_Interface_Init();
    RTT_LogPrintf(RTT_TERM_TASK, "USB CDC Interface Initialized\r\n");
}

void T5_Comm_Task(void *argument)
{
    (void)argument;

    RTT_LogPrintf(RTT_TERM_TASK, "[T5] Comm task started\n");
    RPI_Proto_Init();

    while (!USB_CDC_IsHostSessionActive()) {
        CommLed_Poll();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    RTT_LogPrintf(RTT_TERM_TASK, "[T5] USB host session active, PI protocol ready\r\n");

    for (;;) {
        CommLed_Poll();
        osDelay(20);
    }
}

void T5_Comm_USB_TxTask(void *pvParameters)
{
    uint8_t txBuf[256];
    size_t txLen;

    (void)pvParameters;

    while (!USB_CDC_IsConnected()) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    RTT_LogPrintf(RTT_TERM_TASK, "USB CDC TX Task started\r\n");

    for (;;) {
        txLen = xStreamBufferReceive(g_cdc_tx_stream, txBuf, sizeof(txBuf), portMAX_DELAY);
        if (txLen > 0U && xSemaphoreTake(g_cdc_tx_sem, portMAX_DELAY) == pdTRUE) {
            CDC_Transmit_FS(txBuf, (uint16_t)txLen);
        }
    }
}

void T5_Comm_USB_RxTask(void *pvParameters)
{
    uint8_t rxBuf[256];
    size_t rxLen;
    rpi_proto_frame_t *frame;

    (void)pvParameters;
    RTT_LogPrintf(RTT_TERM_TASK, "USB CDC RX Task started\r\n");

    for (;;) {
        rxLen = xStreamBufferReceive(g_cdc_rx_stream, rxBuf, sizeof(rxBuf), portMAX_DELAY);
        if (rxLen > 0U) {
            for (size_t i = 0; i < rxLen; i++) {
                frame = RPI_Proto_ProcessByte(rxBuf[i]);
                if (frame != NULL) {
                    RPI_Proto_Dispatch(frame);
                }
            }
        }
    }
}
