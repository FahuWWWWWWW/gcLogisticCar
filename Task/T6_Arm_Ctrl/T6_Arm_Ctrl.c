/**
 * @file    T6_Arm_Ctrl.c
 * @brief   T6_Arm_Ctrl 任务实现
 */

#include "T6_Arm_Ctrl.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

void T6_Arm_Ctrl_Task(void *argument)
{
    (void)argument;
    RTT_LogPrintf(RTT_TERM_TASK, "[T6] Arm Ctrl task started\n");
    for (;;) {
        osDelay(10);
    }
}
