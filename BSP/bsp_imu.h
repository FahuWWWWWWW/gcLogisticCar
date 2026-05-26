/**
 * @file    bsp_imu.h
 * @brief   HWT101CT 陀螺仪驱动头文件（FreeRTOS 版本）
 * @note    使用 USART2 + DMA + IDLE 中断 + lwrb 环形缓冲区
 * @warning [未验证] 此文件为新增代码，尚未进行硬件测试
 */

#ifndef __BSP_IMU_H__
#define __BSP_IMU_H__

#include <stdint.h>
#include <stdbool.h>

/**
 * @brief  IMU 数据结构体
 */
typedef struct
{
  float yaw;          // 偏航角（度）
  float pitch;        // 俯仰角（度）
  float roll;         // 横滚角（度）
  float gyro_x;       // X 轴角速度（度/秒）
  float gyro_y;       // Y 轴角速度（度/秒）
  float gyro_z;       // Z 轴角速度（度/秒）
  float acc_x;        // X 轴加速度（g）
  float acc_y;        // Y 轴加速度（g）
  float acc_z;        // Z 轴加速度（g）
  uint32_t timestamp; // 时间戳（ms）
  bool valid;         // 数据有效标志
} IMU_Data_t;

/**
 * @brief  IMU 校准状态
 */
typedef enum
{
  IMU_CALIB_IDLE = 0,    // 空闲
  IMU_CALIB_IN_PROGRESS, // 校准中
  IMU_CALIB_DONE         // 校准完成
} IMU_CalibState_t;

/**
 * @brief  初始化 IMU 驱动
 * @retval true: 初始化成功, false: 初始化失败
 * @note   启动 USART2 DMA 接收，配置 100Hz 输出频率
 */
bool BSP_IMU_Init(void);

/**
 * @brief  获取最新的 IMU 数据
 * @param  data: IMU 数据结构体指针
 * @retval true: 获取成功, false: 无有效数据
 */
bool BSP_IMU_GetData(IMU_Data_t *data);

/**
 * @brief  获取偏航角（已校准）
 * @retval 偏航角（度），范围 -180~180
 */
float BSP_IMU_GetYaw(void);

/**
 * @brief  获取角速度 Z 轴（用于里程计融合）
 * @retval 角速度（度/秒）
 */
float BSP_IMU_GetGyroZ(void);

/**
 * @brief  触发 IMU 校准
 * @retval None
 * @note   在静止状态下调用，校准需要约 2 秒
 */
void BSP_IMU_StartCalibration(void);

/**
 * @brief  获取校准状态
 * @retval 校准状态
 */
IMU_CalibState_t BSP_IMU_GetCalibState(void);

/**
 * @brief  重置偏航角为 0
 * @retval None
 */
void BSP_IMU_ResetYaw(void);

/**
 * @brief  IMU 数据处理任务（在 T1_IMU_Rx 中调用）
 * @retval None
 * @note   从环形缓冲区读取数据并解析
 */
void BSP_IMU_ProcessTask(void);

/**
 * @brief  UART IDLE 中断回调（在 HAL_UARTEx_RxEventCallback 中调用）
 * @param  size: 接收到的字节数
 * @retval None
 */
void BSP_IMU_RxIdleCallback(uint16_t size);

#endif /* __BSP_IMU_H__ */
