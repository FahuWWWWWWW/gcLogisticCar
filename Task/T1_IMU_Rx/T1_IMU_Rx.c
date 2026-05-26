/**
 * @file    T1_IMU_Rx.c
 * @brief   HWT101CT 接收任务：BSP 解包 → Queue_IMURawData → RTT
 */

#include "T1_IMU_Rx.h"
#include "bsp_imu.h"
#include "task_queues.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include <stdio.h>

extern osMessageQueueId_t Queue_IMURawDataHandle;

void T1_IMU_Rx_Task(void *argument)
{
  (void)argument;

  uint32_t last_angle_frames = 0U;
  uint32_t log_tick = 0U;
  uint32_t queue_fail = 0U;

  osDelay(200);

  if (!BSP_IMU_Init())
  {
    RTT_LogPrintf(RTT_TERM_TASK, "[T1] IMU init FAILED (USART2)\n");
    for (;;)
    {
      osDelay(1000);
    }
  }

  {
    BSP_IMU_Stats_t boot_stats;
    BSP_IMU_GetStats(&boot_stats);
    RTT_LogPrintf(RTT_TERM_TASK,
                  "[T1] IMU ok USART2 115200 valid=%u ang=%lu rxB=%lu DMA+IDLE\n",
                  BSP_IMU_IsValid() ? 1U : 0U,
                  (unsigned long)boot_stats.angle_frames,
                  (unsigned long)boot_stats.rx_bytes);
  }

  for (;;)
  {
    BSP_IMU_ProcessTask();

    BSP_IMU_Stats_t stats;
    BSP_IMU_GetStats(&stats);

    if (BSP_IMU_IsValid())
    {
      IMU_Data_t imu;
      IMU_QueueMsg_t qmsg;

      if (BSP_IMU_GetData(&imu))
      {
        if (stats.angle_frames != last_angle_frames)
        {
          last_angle_frames = stats.angle_frames;

          qmsg.yaw_deg = imu.yaw_deg;
          qmsg.gyro_z_dps = imu.gyro_z_dps;
          qmsg.timestamp_ms = imu.timestamp_ms;

          if (osMessageQueuePut(Queue_IMURawDataHandle, &qmsg, 0U, 0U) != osOK)
          {
            queue_fail++;
          }
          else
          {
            BSP_IMU_NotifyQueuePut();
          }
        }
      }
    }

    uint32_t now = osKernelGetTickCount();
    if ((now - log_tick) >= pdMS_TO_TICKS(200))
    {
      log_tick = now;
      /* RTT printf 无浮点：yaw 用 cdeg，gz 用 mdps */
      int32_t yaw_cdeg = (int32_t)(BSP_IMU_GetYaw() * 100.0f);
      int32_t gz_mdps = (int32_t)(BSP_IMU_GetGyroZ() * 1000.0f);
      RTT_LogPrintf(RTT_TERM_TASK,
                    "[T1] yaw_cdeg=%ld gz_mdps=%ld valid=%u ang=%lu gyro=%lu q=%lu qfail=%lu rxB=%lu\n",
                    (long)yaw_cdeg,
                    (long)gz_mdps,
                    BSP_IMU_IsValid() ? 1U : 0U,
                    (unsigned long)stats.angle_frames,
                    (unsigned long)stats.gyro_frames,
                    (unsigned long)BSP_IMU_GetQueuePutCount(),
                    (unsigned long)queue_fail,
                    (unsigned long)stats.rx_bytes);
    }

    osDelay(5);
  }
}
