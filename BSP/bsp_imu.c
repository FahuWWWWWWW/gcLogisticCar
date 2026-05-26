/**
 * @file    bsp_imu.c
 * @brief   HWT101CT 陀螺仪驱动实现（FreeRTOS 版本）
 * @note    使用 USART2 + DMA + IDLE 中断 + lwrb 环形缓冲区
 * @warning [未验证] 此文件为新增代码，尚未进行硬件测试
 */

#include "bsp_imu.h"
#include "bsp_ringbuffer.h"
#include "bsp_delay.h"
#include "usart.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>
#include <math.h>

/* HWT101CT 协议定义 */
#define IMU_FRAME_HEADER_1 0x55
#define IMU_FRAME_HEADER_2 0x53
#define IMU_FRAME_LENGTH 11
#define IMU_DMA_BUFFER_SIZE 64
#define IMU_RINGBUFFER_SIZE 512

/* 陀螺仪数据转换常数 */
#define GYRO_SCALE 32768.0f     // 2^15
#define ANGLE_SCALE 180.0f      // 角度转换
#define GYRO_RATE_SCALE 2000.0f // 角速度量程 ±2000°/s
#define ACC_SCALE 16.0f         // 加速度量程 ±16g

/* 校准参数 */
#define CALIB_SAMPLE_COUNT 20
#define CALIB_THRESHOLD 0.5f // 校准阈值（度）

/* DMA 接收缓冲区 */
static uint8_t g_imu_dma_buf[IMU_DMA_BUFFER_SIZE];

/* 环形缓冲区 */
static BSP_RingBuffer_t g_imu_rb;
static uint8_t g_imu_rb_mem[IMU_RINGBUFFER_SIZE];

/* IMU 数据 */
static IMU_Data_t g_imu_data = {0};
static float g_yaw_offset = 0.0f;
static IMU_CalibState_t g_calib_state = IMU_CALIB_IDLE;
static uint8_t g_calib_counter = 0;
static float g_calib_yaw_sum = 0.0f;

/**
 * @brief  初始化 IMU 驱动
 */
bool BSP_IMU_Init(void)
{
  // 初始化环形缓冲区
  if (!BSP_RB_Init(&g_imu_rb, g_imu_rb_mem, sizeof(g_imu_rb_mem)))
  {
    return false;
  }

  // 启动 USART2 DMA 接收（IDLE 中断模式）
  if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, g_imu_dma_buf, sizeof(g_imu_dma_buf)) != HAL_OK)
  {
    return false;
  }

  // 配置 HWT101CT 输出频率为 100Hz
  // 发送命令：FF AA 03 08 00（设置输出频率 100Hz）
  uint8_t cmd_freq[] = {0xFF, 0xAA, 0x03, 0x08, 0x00};
  HAL_UART_Transmit(&huart2, cmd_freq, sizeof(cmd_freq), 100);
  BSP_DelayMs(10);

  // 保存设置：FF AA 00 00 00
  uint8_t cmd_save[] = {0xFF, 0xAA, 0x00, 0x00, 0x00};
  HAL_UART_Transmit(&huart2, cmd_save, sizeof(cmd_save), 100);
  BSP_DelayMs(10);

  return true;
}

/**
 * @brief  UART IDLE 中断回调
 */
void BSP_IMU_RxIdleCallback(uint16_t size)
{
  // 将接收到的数据写入环形缓冲区
  size_t wrote = BSP_RB_Write(&g_imu_rb, g_imu_dma_buf, size);

  // 检查溢出
  if (wrote < size)
  {
    // TODO: 溢出计数
  }

  // 重启 DMA 接收
  HAL_UARTEx_ReceiveToIdle_DMA(&huart2, g_imu_dma_buf, sizeof(g_imu_dma_buf));
}

/**
 * @brief  解析 HWT101CT 数据帧
 */
static bool parse_imu_frame(const uint8_t *frame, IMU_Data_t *data)
{
  if (frame[0] != IMU_FRAME_HEADER_1 || frame[1] != IMU_FRAME_HEADER_2)
  {
    return false;
  }

  // 解析角度数据（0x55 0x53）
  int16_t roll_raw = (int16_t)((frame[3] << 8) | frame[2]);
  int16_t pitch_raw = (int16_t)((frame[5] << 8) | frame[4]);
  int16_t yaw_raw = (int16_t)((frame[7] << 8) | frame[6]);

  data->roll = (float)roll_raw * ANGLE_SCALE / GYRO_SCALE;
  data->pitch = (float)pitch_raw * ANGLE_SCALE / GYRO_SCALE;
  data->yaw = (float)yaw_raw * ANGLE_SCALE / GYRO_SCALE;

  // 应用偏航角偏移
  data->yaw -= g_yaw_offset;

  // 归一化到 -180~180
  while (data->yaw > 180.0f)
    data->yaw -= 360.0f;
  while (data->yaw < -180.0f)
    data->yaw += 360.0f;

  data->timestamp = HAL_GetTick();
  data->valid = true;

  return true;
}

/**
 * @brief  IMU 数据处理任务
 */
void BSP_IMU_ProcessTask(void)
{
  uint8_t temp_buf[64];
  size_t available;

  while ((available = BSP_RB_GetFull(&g_imu_rb)) >= IMU_FRAME_LENGTH)
  {
    // 读取数据到临时缓冲区
    size_t read_len = (available > sizeof(temp_buf)) ? sizeof(temp_buf) : available;
    BSP_RB_Read(&g_imu_rb, temp_buf, read_len);

    // 查找帧头
    for (size_t i = 0; i < read_len - IMU_FRAME_LENGTH + 1; i++)
    {
      if (temp_buf[i] == IMU_FRAME_HEADER_1 && temp_buf[i + 1] == IMU_FRAME_HEADER_2)
      {
        // 解析数据帧
        if (parse_imu_frame(&temp_buf[i], &g_imu_data))
        {
          // 校准处理
          if (g_calib_state == IMU_CALIB_IN_PROGRESS)
          {
            g_calib_yaw_sum += g_imu_data.yaw + g_yaw_offset; // 使用原始值
            g_calib_counter++;

            if (g_calib_counter >= CALIB_SAMPLE_COUNT)
            {
              g_yaw_offset = g_calib_yaw_sum / CALIB_SAMPLE_COUNT;
              g_calib_state = IMU_CALIB_DONE;
              g_calib_counter = 0;
              g_calib_yaw_sum = 0.0f;
            }
          }
        }
        break;
      }
    }
  }
}

/**
 * @brief  获取最新的 IMU 数据
 */
bool BSP_IMU_GetData(IMU_Data_t *data)
{
  if (data == NULL || !g_imu_data.valid)
  {
    return false;
  }

  taskENTER_CRITICAL();
  *data = g_imu_data;
  taskEXIT_CRITICAL();

  return true;
}

/**
 * @brief  获取偏航角（已校准）
 */
float BSP_IMU_GetYaw(void)
{
  return g_imu_data.yaw;
}

/**
 * @brief  获取角速度 Z 轴
 */
float BSP_IMU_GetGyroZ(void)
{
  return g_imu_data.gyro_z;
}

/**
 * @brief  触发 IMU 校准
 */
void BSP_IMU_StartCalibration(void)
{
  g_calib_state = IMU_CALIB_IN_PROGRESS;
  g_calib_counter = 0;
  g_calib_yaw_sum = 0.0f;
}

/**
 * @brief  获取校准状态
 */
IMU_CalibState_t BSP_IMU_GetCalibState(void)
{
  return g_calib_state;
}

/**
 * @brief  重置偏航角为 0
 */
void BSP_IMU_ResetYaw(void)
{
  g_yaw_offset = g_imu_data.yaw + g_yaw_offset;
}
