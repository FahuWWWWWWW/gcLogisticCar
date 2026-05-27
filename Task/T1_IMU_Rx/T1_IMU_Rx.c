/**
 * @file    T1_IMU_Rx.c
 * @brief   HWT101 接收：BSP 解析；可选低频入队；T3 直接读 BSP 双缓冲
 */

#include "T1_IMU_Rx.h"
#include "bsp_imu.h"
#include "task_queues.h"
#include "rtt_channel.h"
#include "main.h"
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"

#ifndef T1_IMU_QUEUE_EVERY_N
#define T1_IMU_QUEUE_EVERY_N  10U
#endif

/** KEY_USR 按下为高（与 key_app SKY_KEY_ACTIVE_LEVEL 一致） */
#define T1_KEY_USR_ACTIVE   GPIO_PIN_SET
/** 长按约 1s 触发软件零点 */
#define T1_KEY_ZERO_HOLD_MS 1000U

extern osMessageQueueId_t Queue_IMURawDataHandle;

static void T1_IMU_QueuePutLatest(const IMU_QueueMsg_t *qmsg, uint32_t *queue_fail)
{
  if (osMessageQueuePut(Queue_IMURawDataHandle, qmsg, 0U, 0U) == osOK)
  {
    BSP_IMU_NotifyQueuePut();
    return;
  }

  IMU_QueueMsg_t drop;
  (void)osMessageQueueGet(Queue_IMURawDataHandle, &drop, NULL, 0U);
  if (osMessageQueuePut(Queue_IMURawDataHandle, qmsg, 0U, 0U) == osOK)
  {
    BSP_IMU_NotifyQueuePut();
  }
  else if (queue_fail != NULL)
  {
    (*queue_fail)++;
  }
}

void T1_IMU_Rx_Task(void *argument)
{
  (void)argument;

  uint32_t last_sample_seq = 0U;
  uint32_t log_tick = 0U;
  uint32_t queue_fail = 0U;
  uint32_t key_hold_ms = 0U;
  uint8_t key_zero_armed = 1U;
  IMU_SwZeroState_t sw_zero_logged = IMU_SW_ZERO_IDLE;

  osDelay(200);

  BSP_IMU_SetNotifyTask((void *)osThreadGetId());

#if BSP_IMU_APPLY_MODULE_CONFIG_AT_BOOT
  (void)BSP_IMU_ApplyDefaultModuleConfig();
  RTT_LOG_T1("[T1] IMU module cfg 100Hz (USART2)\n");
  osDelay(100);
#endif

  if (!BSP_IMU_Init())
  {
    RTT_LOG_T1("[T1] IMU init FAILED (USART2)\n");
    for (;;)
    {
      osDelay(1000);
    }
  }

#if BSP_IMU_MODULE_YAW_ZERO_AT_BOOT
  BSP_IMU_SetModuleYawZero();
  RTT_LOG_T1("[T1] IMU module yaw zero saved\n");
#endif

#if BSP_IMU_ZERO_AUTO_ON_BOOT
  BSP_IMU_RequestSoftwareZero();
  RTT_LOG_T1("[T1] IMU sw-zero: auto still=%d yaw=%d gyro=%d n=%u (KEY_USR 1s=redo)\n",
             BSP_IMU_ZERO_REQUIRE_STILL ? 1 : 0,
             BSP_IMU_ZERO_YAW_AT_BOOT ? 1 : 0,
             BSP_IMU_ZERO_GYRO_AT_BOOT ? 1 : 0,
             (unsigned)BSP_IMU_BOOT_ZERO_SAMPLES);
#else
  RTT_LOG_T1("[T1] IMU sw-zero: manual KEY_USR 1s (yaw=%d gyro=%d n=%u)\n",
             BSP_IMU_ZERO_YAW_AT_BOOT ? 1 : 0,
             BSP_IMU_ZERO_GYRO_AT_BOOT ? 1 : 0,
             (unsigned)BSP_IMU_BOOT_ZERO_SAMPLES);
#endif

  {
    BSP_IMU_Stats_t boot_stats;
    BSP_IMU_GetStats(&boot_stats);
    RTT_LOG_T1("[T1] IMU ok yaw=%.2f deg gz=%.3f dps valid=%u ang=%lu gyro=%lu\n",
                (double)BSP_IMU_GetYaw(),
                (double)BSP_IMU_GetGyroZ(),
                BSP_IMU_IsAngleValid() ? 1U : 0U,
                (unsigned long)boot_stats.angle_frames,
                (unsigned long)boot_stats.gyro_frames);
  }

  last_sample_seq = BSP_IMU_GetSampleSeq();

  for (;;)
  {
    (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10));

    BSP_IMU_ProcessTask();
    BSP_IMU_ProcessSoftwareZero();

    if (HAL_GPIO_ReadPin(KEY_USR_GPIO_Port, KEY_USR_Pin) == T1_KEY_USR_ACTIVE)
    {
      key_hold_ms += 10U;
      if ((key_hold_ms >= T1_KEY_ZERO_HOLD_MS) && (key_zero_armed != 0U))
      {
        key_zero_armed = 0U;
        BSP_IMU_RequestSoftwareZero();
        RTT_LOG_T1("[T1] IMU sw-zero: KEY_USR long press\n");
      }
    }
    else
    {
      key_hold_ms = 0U;
      key_zero_armed = 1U;
    }

    {
      IMU_SwZeroState_t sz = BSP_IMU_GetSoftwareZeroState();
      if (sz != sw_zero_logged)
      {
        sw_zero_logged = sz;
        RTT_LOG_T1("[T1] IMU sw-zero state=%d (0=idle 1=wait 2=collect 3=done 4=fail)\n",
                   (int)sz);
      }
    }

    uint32_t seq = BSP_IMU_GetSampleSeq();
    if ((seq != last_sample_seq) && ((seq % T1_IMU_QUEUE_EVERY_N) == 0U) && BSP_IMU_IsValid())
    {
      IMU_Data_t imu;
      IMU_QueueMsg_t qmsg;

      if (BSP_IMU_GetPose(&imu))
      {
        last_sample_seq = seq;
        qmsg.yaw_deg = imu.yaw_deg;
        qmsg.gyro_z_dps = imu.gyro_z_dps;
        qmsg.timestamp_ms = imu.timestamp_ms;
        T1_IMU_QueuePutLatest(&qmsg, &queue_fail);
      }
    }
    else if (seq != last_sample_seq)
    {
      last_sample_seq = seq;
    }

    {
      uint32_t now = osKernelGetTickCount();
      if ((now - log_tick) >= pdMS_TO_TICKS(200))
      {
        BSP_IMU_Stats_t stats;
        log_tick = now;
        BSP_IMU_GetStats(&stats);
        RTT_LOG_T1("[T1] yaw=%.2f deg cont=%.2f gz=%.3f dps raw(yaw=%d,wy=%d) valid=%u link=%u q=%lu fail=%lu\n",
                   (double)BSP_IMU_GetYaw(),
                   (double)BSP_IMU_GetYawContinuous(),
                   (double)BSP_IMU_GetGyroZ(),
                   (int)stats.last_yaw_raw,
                   (int)stats.last_gz_raw,
                   BSP_IMU_IsValid() ? 1U : 0U,
                   BSP_IMU_IsLinkOk() ? 1U : 0U,
                   (unsigned long)BSP_IMU_GetQueuePutCount(),
                   (unsigned long)queue_fail);
      }
    }
  }
}
