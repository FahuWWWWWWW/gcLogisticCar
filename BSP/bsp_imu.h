/**
 * @file    bsp_imu.h
 * @brief   HWT101CT 陀螺仪驱动（USART2 + DMA IDLE + lwrb）
 */

#ifndef __BSP_IMU_H__
#define __BSP_IMU_H__

#include <stdint.h>
#include <stdbool.h>

/* HWT101 Wit 配置命令（原 Gyro_comtx.h，经 USART2 发送 0xFF 0xAA 帧） */
#define HWT101_CMD_SAVE_CONFIG     0x00U
#define HWT101_CMD_SET_BAUD_RATE     0x04U
#define HWT101_CMD_SET_OUTPUT_RATE   0x03U
#define HWT101_CMD_SET_AXIS_CONFIG   0x06U
#define HWT101_CMD_CALIBRATE_YAW     0xA7U
#define HWT101_CMD_YAW_ZERO          0x76U
#define HWT101_CMD_UNLOCK_KEY        0x69U
#define HWT101_CMD_RST_REGISTERS     0x7FU

#define HWT101_UNLOCK_VALUE          0xB588U
#define HWT101_CALIBRATE_YAW_VALUE   0x0000U

#define HWT101_BAUD_4800             0x01U
#define HWT101_BAUD_9600             0x02U
#define HWT101_BAUD_19200            0x03U
#define HWT101_BAUD_38400            0x04U
#define HWT101_BAUD_57600            0x05U
#define HWT101_BAUD_115200           0x06U
#define HWT101_BAUD_230400           0x07U

#define HWT101_OUTPUT_RATE_0_2HZ     0x01U
#define HWT101_OUTPUT_RATE_0_5HZ     0x02U
#define HWT101_OUTPUT_RATE_1HZ       0x03U
#define HWT101_OUTPUT_RATE_2HZ       0x04U
#define HWT101_OUTPUT_RATE_5HZ       0x05U
#define HWT101_OUTPUT_RATE_10HZ      0x06U
#define HWT101_OUTPUT_RATE_20HZ      0x07U
#define HWT101_OUTPUT_RATE_50HZ      0x08U
#define HWT101_OUTPUT_RATE_100HZ     0x09U
#define HWT101_OUTPUT_RATE_200HZ     0x0BU
#define HWT101_OUTPUT_RATE_500HZ     0x0CU
#define HWT101_OUTPUT_RATE_1000HZ    0x0DU

/** 1：T1 启动前经 USART2 写模块为 100Hz（已配置好可改 0） */
#ifndef BSP_IMU_APPLY_MODULE_CONFIG_AT_BOOT
#define BSP_IMU_APPLY_MODULE_CONFIG_AT_BOOT  0
#endif

/** 1：Init 时静止采集多帧角度求平均作为 g_yaw_offset（推荐） */
#ifndef BSP_IMU_ZERO_YAW_AT_BOOT
#define BSP_IMU_ZERO_YAW_AT_BOOT  1
#endif

/** 1：Init 时静止采集多帧 0x52 角速度求平均作为 g_gyro_z_offset（仅减偏置，与航向零点无关） */
#ifndef BSP_IMU_ZERO_GYRO_AT_BOOT
#define BSP_IMU_ZERO_GYRO_AT_BOOT  1
#endif

/** 上电软件零点采样帧数（模块须已输出 0x52+0x53，上电后约 2s 内保持静止） */
#ifndef BSP_IMU_BOOT_ZERO_SAMPLES
#define BSP_IMU_BOOT_ZERO_SAMPLES  20U
#endif

/** 1：每次上电写模块 0x76 零点（耗 Flash，一般关闭） */
#ifndef BSP_IMU_MODULE_YAW_ZERO_AT_BOOT
#define BSP_IMU_MODULE_YAW_ZERO_AT_BOOT  0
#endif

/**
 * 1：HWT101 的 0x52 角速度包用 Wy(byte4-5)，不用常为 0 的 Wz(byte6-7)
 * 0x53 航向角仍用 byte6-7（与原先可收到角度时一致，勿改 byte2-3）
 */
#ifndef BSP_IMU_HWT101_GYRO_USE_WY
#define BSP_IMU_HWT101_GYRO_USE_WY  1
#endif

/** J-Link / 标定脚本可读的调试快照（由 bsp_imu 周期更新） */
typedef struct
{
  float yaw_offset_deg;
  float gyro_offset_dps;
  float gyro_scale;
  float yaw_deg;
  float yaw_deg_cont;
  float gyro_z_dps;
  int16_t last_yaw_raw;
  int16_t last_gz_raw;
  uint32_t angle_frames;
  uint32_t gyro_frames;
  uint32_t checksum_errors;
  uint8_t boot_zero_done;
  uint8_t angle_ok;
  uint8_t gyro_ok;
} BSP_IMU_Dbg_t;

extern BSP_IMU_Dbg_t g_bsp_imu_dbg;

/** 最新解算结果（T3 请用 GetPose；队列载荷见 task_queues.h） */
typedef struct
{
  float yaw_deg;
  float yaw_deg_cont;
  float gyro_z_dps;
  uint32_t timestamp_ms;
  uint32_t angle_time_ms;
  uint32_t gyro_time_ms;
  bool valid;
  bool angle_ok;
  bool gyro_ok;
} IMU_Data_t;

typedef struct
{
  uint32_t angle_frames;
  uint32_t gyro_frames;
  uint32_t checksum_errors;
  uint32_t parse_errors;
  uint32_t rx_bytes;
  uint32_t rb_overflow;
  int16_t last_yaw_raw;
  int16_t last_gz_raw;
} BSP_IMU_Stats_t;

typedef enum
{
  IMU_CALIB_IDLE = 0,
  IMU_CALIB_IN_PROGRESS,
  IMU_CALIB_DONE
} IMU_CalibState_t;

bool BSP_IMU_Init(void);
void BSP_IMU_SetNotifyTask(void *task_handle);
void BSP_IMU_ProcessTask(void);
void BSP_IMU_RxIdleCallback(uint16_t size);

bool BSP_IMU_GetData(IMU_Data_t *data);
bool BSP_IMU_GetPose(IMU_Data_t *pose);
uint32_t BSP_IMU_GetSampleSeq(void);
float BSP_IMU_GetYaw(void);
float BSP_IMU_GetYawContinuous(void);
float BSP_IMU_GetGyroZ(void);
bool BSP_IMU_IsValid(void);
bool BSP_IMU_IsAngleValid(void);
bool BSP_IMU_IsLinkOk(void);
void BSP_IMU_ZeroYaw(void);

void BSP_IMU_StartCalibration(void);
IMU_CalibState_t BSP_IMU_GetCalibState(void);
void BSP_IMU_ResetYaw(void);

void BSP_IMU_GetStats(BSP_IMU_Stats_t *stats);
uint32_t BSP_IMU_GetQueuePutCount(void);
void BSP_IMU_NotifyQueuePut(void);

/* 模块配置/校准（阻塞发送，仅在任务上下文调用；改波特率后须重配 Cube USART） */
bool BSP_IMU_SendCommand(uint8_t cmd, uint16_t data);
void BSP_IMU_SaveConfig(void);
void BSP_IMU_SetModuleBaudRate(uint8_t baud_reg);
void BSP_IMU_SetModuleOutputRate(uint8_t rate_reg);
bool BSP_IMU_ApplyDefaultModuleConfig(void);
void BSP_IMU_ModuleCalibrateYaw(void);
void BSP_IMU_SetModuleYawZero(void);
void BSP_IMU_ModuleResetDefaults(void);

void BSP_IMU_GetCalibView(BSP_IMU_Dbg_t *view);

#endif /* __BSP_IMU_H__ */
