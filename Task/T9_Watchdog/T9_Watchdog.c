/**
 * @file    T9_Watchdog.c
 * @brief   T9_Watchdog 任务实现
 */

#include "T9_Watchdog.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

void T9_Watchdog_Task(void *argument)
{
    (void)argument;
    RTT_LogPrintf(RTT_TERM_TASK, "[T9] Watchdog task started\n");
    for (;;) {
        osDelay(100);
    }
}
