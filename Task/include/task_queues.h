/**
 * @file    task_queues.h
 * @brief   FreeRTOS 队列载荷定义（与 freertos.c 中 osMessageQueueNew 尺寸一致）
 */

#ifndef TASK_QUEUES_H
#define TASK_QUEUES_H

#include "cmsis_os2.h"
#include <stdint.h>

/** IMU 队列消息（8×12 字节，见 Core/Src/freertos.c） */
typedef struct
{
  float yaw_deg;
  float gyro_z_dps;
  uint32_t timestamp_ms;
} IMU_QueueMsg_t;

extern osMessageQueueId_t Queue_IMURawDataHandle;

#endif
