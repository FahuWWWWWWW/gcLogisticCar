/**
 * @file    path_follow_test.c
 * @brief   ??????????
 *
 * ?? HIL?Hardware-in-the-Loop????
 *   - ??????????????
 *   - ??????? RTT/????
 *   - ????????????????????
 *
 * ?????
 *   g_t7_test_step          ???????-1=???0~N=????99=?????
 *   g_t7_test_arrived_ms    ????????? tick (ms)
 *   g_t7_test_chassis_enabled ???????
 */

#include "path_follow_test.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

volatile int      g_t7_test_step = -1;
volatile uint32_t g_t7_test_arrived_ms = 0;
volatile bool     g_t7_test_chassis_enabled = false;

void T7_PathFollowTest_Start(void)
{
    g_t7_test_step = 0;
    g_t7_test_arrived_ms = osKernelGetTickCount();
    g_t7_test_chassis_enabled = true;
    RTT_LOG_T7("[T7-TEST] Path follow test STARTED at t=%lu ms\n",
               (unsigned long)g_t7_test_arrived_ms);
}

void T7_PathFollowTest_OnArrived(float x, float y, float theta)
{
    g_t7_test_arrived_ms = osKernelGetTickCount();
    int step = g_t7_test_step;  /* ????????? */

    RTT_LOG_T7("[T7-TEST] === Waypoint %d ARRIVED at t=%lu ms ===\n",
               step, (unsigned long)g_t7_test_arrived_ms);
    RTT_LOG_T7("[T7-TEST]     status: step=%d  chassis_enabled=%d\n",
               step, (int)g_t7_test_chassis_enabled);

    /* ?????? */
    g_t7_test_step = step + 1;

    /* ??????????????? */
    if (step >= 3)
    {
        g_t7_test_step = 99;
        RTT_LOG_T7("[T7-TEST] *** ALL WAYPOINTS COMPLETE *** at t=%lu ms\n",
                   (unsigned long)g_t7_test_arrived_ms);
    }
}

