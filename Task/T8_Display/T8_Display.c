/**
 * @file    T8_Display.c
 * @brief   T8_Display 任务实现
 */

#include "T8_Display.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

void T8_Display_Task(void *argument)
{
    (void)argument;
    RTT_LogPrintf(RTT_TERM_TASK, "[T8] Display task started\n");
    for (;;) {
        osDelay(100);
    }
}
