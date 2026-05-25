/**
 * @file    T2_Encoder_Rx.c
 * @brief   T2_Encoder_Rx 任务实现
 */

#include "T2_Encoder_Rx.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

void T2_Encoder_Rx_Task(void *argument)
{
    (void)argument;
    RTT_LogPrintf(RTT_TERM_TASK, "[T2] Encoder Rx task started\n");
    for (;;) {
        osDelay(5);
    }
}
