/**
 * @file    T4_Chassis_Ctrl.c
 * @brief   T4_Chassis_Ctrl 任务实现
 */

#include "T4_Chassis_Ctrl.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

void T4_Chassis_Ctrl_Task(void *argument)
{
    (void)argument;
    RTT_LogPrintf(RTT_TERM_TASK, "[T4] Chassis Ctrl task started\n");
    for (;;) {
        osDelay(10);
    }
}
