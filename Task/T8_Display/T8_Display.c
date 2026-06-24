#include "T8_Display.h"
#include "hmi_uart.h"
#include "hmi_protocol.h"
#include "qr_queue.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include <string.h>
#include <stdio.h>

#define PAGE_CTRL   1
#define CTRL_TASK_TEXT  0

static void reset_display_state(void)
{
    for (int i = 0; i < 6; i++) {
        char cmd[16];
        snprintf(cmd, sizeof(cmd), "n%d.val=0", i);
        HMI_SendCmd(cmd);
        osDelay(5);
    }
    HMI_SendCmd("t0.txt=\"SCAN\"");
}

static void send_qr_digits(const char *text)
{
    char cmd[32];
    const char *sep = strchr(text, '+');
    const char *p1 = text;
    const char *p2 = sep ? sep + 1 : text;
    int pairs[6] = {0};

    for (int i = 0; i < 3; i++) {
        if (p1[i] && p1[i] >= '0' && p1[i] <= '9')
            pairs[i] = p1[i] - '0';
        else
            pairs[i] = 0;
    }
    for (int i = 0; i < 3; i++) {
        if (p2[i] && p2[i] >= '0' && p2[i] <= '9')
            pairs[3 + i] = p2[i] - '0';
        else
            pairs[3 + i] = 0;
    }

    for (int i = 0; i < 6; i++) {
        snprintf(cmd, sizeof(cmd), "n%d.val=%d", i, pairs[i]);
        HMI_SendCmd(cmd);
        osDelay(10);
    }
}

static void hmi_power_on_init(void)
{
    /* 串口屏与 MCU 同时上电时，等屏完成自检并切换到目标波特率 */
    osDelay(300);

    /* 握手帧：0x00 0xFF 0xFF 0xFF */
    const uint8_t sync[4] = {0x00, 0xFF, 0xFF, 0xFF};
    HMI_UART_Send(sync, sizeof(sync));

    /* 打开返回值，便于调试；唤醒屏幕 */
    HMI_SendCmd("bkcmd=3");
    HMI_SendCmd("sleep=0");
}

void T8_Display_Task(void *argument)
{
    (void)argument;
    RTT_LOG_T8("[T8] Display task started\n");

    HMI_Proto_Init();
    HMI_UART_Init();
    hmi_power_on_init();
    QR_Queue_Init();
    RTT_LOG_T8("[T8] HMI UART initialized\n");

    for (;;) {
        RTT_LOG_T8("[T8] Waiting for start...\n");

        int heartbeat = 0;
        while (!HMI_Proto_GetRawCode(HMI_RAW_START)) {
            if (++heartbeat >= 250) {
                heartbeat = 0;
                RTT_LOG_T8("[T8] Waiting for start...\n");
            }
            osDelay(20);
        }
        RTT_LOG_T8("[T8] Start button pressed\n");

        reset_display_state();

        RTT_LOG_T8("[T8] Waiting for QR scan...\n");
        char qr_buf[QR_MSG_MAX];
        uint8_t qr_len;
        while (QR_Queue_Recv(qr_buf, &qr_len, 100) != 0) {
            osDelay(20);
        }

        qr_buf[qr_len] = '\0';
        RTT_LOG_T8("[T8] QR received: %s\n", qr_buf);

        send_qr_digits(qr_buf);

        RTT_LOG_T8("[T8] Waiting for screen confirm...\n");
        int confirmed = 0;
        int timeout = 0;
        while (!confirmed && timeout < 150) {  /* 150 * 20ms = 3000ms */
            if (HMI_Proto_GetRawCode(HMI_RAW_DONE)) {
                confirmed = 1;
            }
            osDelay(20);
            timeout++;
        }

        if (confirmed) {
            HMI_SendCmd("t0.txt=\"OK\"");
            RTT_LOG_T8("[T8] Display confirmed, done\n");
        } else {
            HMI_SendCmd("t0.txt=\"ERR\"");
            RTT_LOG_T8("[T8] Display confirm timeout\n");
        }
    }
}
