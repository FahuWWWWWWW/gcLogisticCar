/**
 * @file    T7_Path_Exec.c
 * @brief   T7_Path_Exec 任务实现
 */

#include "T7_Path_Exec.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

void T7_Path_Exec_Task(void *argument)
{
    (void)argument;
    RTT_LOG_T7("[T7] Path Exec task started\n");
    for (;;) {
        osDelay(50);
    }
}
