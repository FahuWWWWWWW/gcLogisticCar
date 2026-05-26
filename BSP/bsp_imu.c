/**
 * @file    bsp_imu.c
 * @brief   HWT101CT @ USART2（Wit 0x55 0x52/0x53 帧，115200）
 */

#include "bsp_imu.h"
#include "bsp_ringbuffer.h"
#include "bsp_delay.h"
#include "usart.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>

#define IMU_FRAME_HEADER     0x55U
#define IMU_TYPE_GYRO        0x52U
#define IMU_TYPE_ANGLE       0x53U
#define IMU_FRAME_LEN        11U
#define IMU_DMA_BUFFER_SIZE  64U
#define IMU_RINGBUFFER_SIZE  512U

#define GYRO_SCALE     32768.0f
#define ANGLE_SCALE    180.0f
#define GYRO_DPS_SCALE 2000.0f

#define CALIB_SAMPLE_COUNT 20U
#define IMU_FRAME_WAIT_MS  800U

static uint8_t g_imu_dma_buf[IMU_DMA_BUFFER_SIZE];
static BSP_RingBuffer_t g_imu_rb;
static uint8_t g_imu_rb_mem[IMU_RINGBUFFER_SIZE];

static IMU_Data_t g_imu_data;
static BSP_IMU_Stats_t g_stats;
static uint32_t g_queue_puts;

static float g_yaw_offset;
static IMU_CalibState_t g_calib_state = IMU_CALIB_IDLE;
static uint8_t g_calib_counter;
static float g_calib_yaw_sum;

static uint8_t g_frame[IMU_FRAME_LEN];
static uint8_t g_frame_idx;
static uint8_t g_sync_state;

static bool wit_checksum_ok(const uint8_t *frame)
{
  uint8_t sum = 0;
  for (uint8_t i = 0; i < 10U; i++)
  {
    sum += frame[i];
  }
  return (sum == frame[10]);
}

static float int16_to_angle_deg(int16_t raw)
{
  return ((float)raw * ANGLE_SCALE) / GYRO_SCALE;
}

static float int16_to_gyro_dps(int16_t raw)
{
  return ((float)raw * GYRO_DPS_SCALE) / GYRO_SCALE;
}

static void imu_on_angle_frame(const uint8_t *frame)
{
  int16_t yaw_raw = (int16_t)((uint16_t)frame[7] | ((uint16_t)frame[6] << 8));
  float yaw = int16_to_angle_deg(yaw_raw) - g_yaw_offset;

  while (yaw > 180.0f)
  {
    yaw -= 360.0f;
  }
  while (yaw < -180.0f)
  {
    yaw += 360.0f;
  }

  g_imu_data.yaw_deg = yaw;
  g_imu_data.timestamp_ms = HAL_GetTick();
  g_imu_data.valid = true;
  g_stats.angle_frames++;

  if (g_calib_state == IMU_CALIB_IN_PROGRESS)
  {
    g_calib_yaw_sum += int16_to_angle_deg(yaw_raw);
    g_calib_counter++;
    if (g_calib_counter >= CALIB_SAMPLE_COUNT)
    {
      g_yaw_offset = g_calib_yaw_sum / (float)CALIB_SAMPLE_COUNT;
      g_calib_state = IMU_CALIB_DONE;
      g_calib_counter = 0;
      g_calib_yaw_sum = 0.0f;
    }
  }
}

static void imu_on_gyro_frame(const uint8_t *frame)
{
  int16_t gz_raw = (int16_t)((uint16_t)frame[7] | ((uint16_t)frame[6] << 8));
  g_imu_data.gyro_z_dps = int16_to_gyro_dps(gz_raw);
  g_imu_data.timestamp_ms = HAL_GetTick();
  g_stats.gyro_frames++;
}

static void imu_dispatch_frame(const uint8_t *frame)
{
  if (!wit_checksum_ok(frame))
  {
    g_stats.checksum_errors++;
    return;
  }

  switch (frame[1])
  {
  case IMU_TYPE_ANGLE:
    imu_on_angle_frame(frame);
    break;
  case IMU_TYPE_GYRO:
    imu_on_gyro_frame(frame);
    break;
  default:
    g_stats.parse_errors++;
    break;
  }
}

static void imu_feed_byte(uint8_t b)
{
  switch (g_sync_state)
  {
  case 0:
    if (b == IMU_FRAME_HEADER)
    {
      g_frame[0] = b;
      g_frame_idx = 1U;
      g_sync_state = 1U;
    }
    break;
  case 1:
    g_frame[g_frame_idx++] = b;
    if (g_frame_idx >= IMU_FRAME_LEN)
    {
      imu_dispatch_frame(g_frame);
      g_sync_state = 0U;
      g_frame_idx = 0U;
    }
    break;
  default:
    g_sync_state = 0U;
    g_frame_idx = 0U;
    break;
  }
}

static void imu_parse_stream(void)
{
  uint8_t b;

  while (BSP_RB_Read(&g_imu_rb, &b, 1U) == 1U)
  {
    imu_feed_byte(b);
  }
}

static bool imu_wait_for_stream(uint32_t timeout_ms)
{
  uint32_t t0 = HAL_GetTick();

  while ((HAL_GetTick() - t0) < timeout_ms)
  {
    imu_parse_stream();
    if ((g_stats.angle_frames > 0U) || (g_stats.gyro_frames > 0U))
    {
      return true;
    }
    BSP_DelayMs(5);
  }
  return false;
}

bool BSP_IMU_Init(void)
{
  memset(&g_imu_data, 0, sizeof(g_imu_data));
  memset(&g_stats, 0, sizeof(g_stats));
  g_queue_puts = 0U;
  g_yaw_offset = 0.0f;
  g_sync_state = 0U;
  g_frame_idx = 0U;

  if (!BSP_RB_Init(&g_imu_rb, g_imu_rb_mem, sizeof(g_imu_rb_mem)))
  {
    return false;
  }

  if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, g_imu_dma_buf, sizeof(g_imu_dma_buf)) != HAL_OK)
  {
    return false;
  }

  if (!imu_wait_for_stream(IMU_FRAME_WAIT_MS))
  {
    (void)HAL_UART_AbortReceive(&huart2);
    return false;
  }

  return true;
}

void BSP_IMU_RxIdleCallback(uint16_t size)
{
  if (size == 0U)
  {
    return;
  }

  g_stats.rx_bytes += size;
  size_t wrote = BSP_RB_Write(&g_imu_rb, g_imu_dma_buf, size);
  if (wrote < size)
  {
    g_stats.rb_overflow++;
  }

  (void)HAL_UARTEx_ReceiveToIdle_DMA(&huart2, g_imu_dma_buf, sizeof(g_imu_dma_buf));
}

void BSP_IMU_ProcessTask(void)
{
  imu_parse_stream();
}

bool BSP_IMU_GetData(IMU_Data_t *data)
{
  if ((data == NULL) || !g_imu_data.valid)
  {
    return false;
  }

  taskENTER_CRITICAL();
  *data = g_imu_data;
  taskEXIT_CRITICAL();
  return true;
}

float BSP_IMU_GetYaw(void)
{
  return g_imu_data.yaw_deg;
}

float BSP_IMU_GetGyroZ(void)
{
  return g_imu_data.gyro_z_dps;
}

bool BSP_IMU_IsValid(void)
{
  return g_imu_data.valid;
}

void BSP_IMU_StartCalibration(void)
{
  g_calib_state = IMU_CALIB_IN_PROGRESS;
  g_calib_counter = 0U;
  g_calib_yaw_sum = 0.0f;
}

IMU_CalibState_t BSP_IMU_GetCalibState(void)
{
  return g_calib_state;
}

void BSP_IMU_ResetYaw(void)
{
  g_yaw_offset += g_imu_data.yaw_deg;
}

void BSP_IMU_GetStats(BSP_IMU_Stats_t *stats)
{
  if (stats == NULL)
  {
    return;
  }
  taskENTER_CRITICAL();
  *stats = g_stats;
  taskEXIT_CRITICAL();
}

uint32_t BSP_IMU_GetQueuePutCount(void)
{
  return g_queue_puts;
}

void BSP_IMU_NotifyQueuePut(void)
{
  g_queue_puts++;
}
