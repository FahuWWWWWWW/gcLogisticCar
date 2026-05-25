/**
 * @file    T1_IMU_Rx.c
 * @brief   T1_IMU_Rx 任务实现
 */

#include "T1_IMU_Rx.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

void T1_IMU_Rx_Task(void *argument)
{
    (void)argument;
    RTT_LogPrintf(RTT_TERM_TASK, "[T1] IMU Rx task started\n");
    for (;;) {
        
        osDelay(10);
    }
}
