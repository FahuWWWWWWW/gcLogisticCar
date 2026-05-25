/**
 * @file    T3_Odometry.c
 * @brief   T3_Odometry 任务实现
 */

#include "T3_Odometry.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

void T3_Odometry_Task(void *argument)
{
    (void)argument;
    RTT_LogPrintf(RTT_TERM_TASK, "[T3] Odometry task started\n");
    for (;;) {
        osDelay(10);
    }
}
