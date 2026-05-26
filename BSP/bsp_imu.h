/**
 * @file    bsp_imu.h
 * @brief   HWT101CT 陀螺仪驱动（USART2 + DMA IDLE + lwrb）
 */

#ifndef __BSP_IMU_H__
#define __BSP_IMU_H__

#include <stdint.h>
#include <stdbool.h>
/** 最新解算结果（入队载荷见 Task/include/task_queues.h IMU_QueueMsg_t） */
typedef struct
{
  float yaw_deg;
  float gyro_z_dps;
  uint32_t timestamp_ms;
  bool valid;
} IMU_Data_t;

typedef struct
{
  uint32_t angle_frames;
  uint32_t gyro_frames;
  uint32_t checksum_errors;
  uint32_t parse_errors;
  uint32_t rx_bytes;
  uint32_t rb_overflow;
} BSP_IMU_Stats_t;

typedef enum
{
  IMU_CALIB_IDLE = 0,
  IMU_CALIB_IN_PROGRESS,
  IMU_CALIB_DONE
} IMU_CalibState_t;

bool BSP_IMU_Init(void);
void BSP_IMU_ProcessTask(void);
void BSP_IMU_RxIdleCallback(uint16_t size);

bool BSP_IMU_GetData(IMU_Data_t *data);
float BSP_IMU_GetYaw(void);
float BSP_IMU_GetGyroZ(void);
bool BSP_IMU_IsValid(void);

void BSP_IMU_StartCalibration(void);
IMU_CalibState_t BSP_IMU_GetCalibState(void);
void BSP_IMU_ResetYaw(void);

void BSP_IMU_GetStats(BSP_IMU_Stats_t *stats);
uint32_t BSP_IMU_GetQueuePutCount(void);
void BSP_IMU_NotifyQueuePut(void);

#endif /* __BSP_IMU_H__ */
