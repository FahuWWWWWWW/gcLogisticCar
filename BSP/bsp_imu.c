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
#include <math.h>
#include <string.h>

#if defined(__has_include)
#  if __has_include("imu_calib_apply.h")
#    include "imu_calib_apply.h"
#  endif
#endif

#ifndef IMU_HOST_YAW_OFFSET_DEG
#define IMU_HOST_YAW_OFFSET_DEG  0.0f
#endif
#ifndef IMU_HOST_GYRO_OFFSET_DPS
#define IMU_HOST_GYRO_OFFSET_DPS 0.0f
#endif
#ifndef IMU_HOST_GYRO_SCALE
#define IMU_HOST_GYRO_SCALE      1.0f
#endif

#define IMU_FRAME_HEADER     0x55U
#define IMU_TYPE_GYRO        0x52U
#define IMU_TYPE_ANGLE       0x53U
#define IMU_FRAME_LEN        11U
#define IMU_DMA_BUFFER_SIZE  64U
#define IMU_RINGBUFFER_SIZE  512U

#define GYRO_SCALE     32768.0f
#define ANGLE_SCALE    180.0f
#define GYRO_DPS_SCALE 2000.0f

#define CALIB_SAMPLE_COUNT       BSP_IMU_BOOT_ZERO_SAMPLES
#define IMU_FRAME_WAIT_MS        800U
#define IMU_SW_ZERO_TIMEOUT_MS   60000U
#define IMU_STALE_MS             100U
#define SW_ZERO_STILL_GYRO_DDPS  1.0f
#define SW_ZERO_STILL_GYRO_N     25U
#define SW_ZERO_STILL_YAW_DEG    0.5f
#define SW_ZERO_STILL_YAW_N      15U

#define HWT101_CFG_FRAME_LEN  5U
#define HWT101_CFG_UNLOCK_MS  10U
#define HWT101_CFG_SAVE_MS    10U
#define HWT101_MODULE_CAL_MS  25000U

typedef struct
{
  IMU_Data_t data;
  uint32_t seq;
} IMU_Snap_t;

static uint8_t g_imu_dma_buf[IMU_DMA_BUFFER_SIZE];
static BSP_RingBuffer_t g_imu_rb;
static uint8_t g_imu_rb_mem[IMU_RINGBUFFER_SIZE];

static IMU_Data_t g_imu_work;
static IMU_Snap_t g_imu_snap[2];
static volatile uint8_t g_imu_active;
static uint32_t g_sample_seq;

static BSP_IMU_Stats_t g_stats;
static uint32_t g_queue_puts;
static uint32_t g_last_rx_ms;

static TaskHandle_t g_notify_task;

BSP_IMU_Dbg_t g_bsp_imu_dbg;

static float g_yaw_offset;
static float g_gyro_z_offset;
static float g_gyro_scale;
static float g_yaw_deg_cont;
static float g_yaw_wrapped_prev;
static uint8_t g_yaw_cont_inited;
static IMU_CalibState_t g_calib_state = IMU_CALIB_IDLE;
static uint8_t g_calib_counter;
static float g_calib_yaw_sum;

static IMU_SwZeroState_t g_sw_zero_state = IMU_SW_ZERO_IDLE;
static uint32_t g_sw_zero_t0;
static uint8_t g_sw_zero_yaw_n;
static uint8_t g_sw_zero_gyro_n;
static float g_sw_zero_yaw_sum;
static float g_sw_zero_gyro_sum;
static uint8_t g_sw_zero_still_gyro_n;
static uint8_t g_sw_zero_still_yaw_n;
static float g_sw_zero_last_yaw_deg;
static uint8_t g_sw_zero_have_yaw;
static float g_sw_zero_last_gyro_dps;
static uint8_t g_sw_zero_have_gyro;
static int16_t g_sw_zero_last_gz_raw;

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

static int16_t wit_i16_le(const uint8_t *frame, uint8_t idx)
{
  return (int16_t)((uint16_t)frame[idx] | ((uint16_t)frame[idx + 1U] << 8));
}

/** 0x53：Roll/Pitch/Yaw 标准布局，航向在 byte6-7 */
static int16_t imu_parse_yaw_raw(const uint8_t *frame)
{
  return wit_i16_le(frame, 6U);
}

/** 0x52：HWT101 用 Wy@4-5；WT61 用 Wz@6-7 */
static int16_t imu_parse_yaw_rate_raw(const uint8_t *frame)
{
#if BSP_IMU_HWT101_GYRO_USE_WY
  return wit_i16_le(frame, 4U);
#else
  return wit_i16_le(frame, 6U);
#endif
}

static void imu_snapshot_publish(void);
static void imu_parse_stream(void);

static void imu_dbg_refresh(void)
{
  g_bsp_imu_dbg.yaw_offset_deg = g_yaw_offset;
  g_bsp_imu_dbg.gyro_offset_dps = g_gyro_z_offset;
  g_bsp_imu_dbg.gyro_scale = g_gyro_scale;
  g_bsp_imu_dbg.yaw_deg = g_imu_work.yaw_deg;
  g_bsp_imu_dbg.yaw_deg_cont = g_yaw_deg_cont;
  g_bsp_imu_dbg.gyro_z_dps = g_imu_work.gyro_z_dps;
  g_bsp_imu_dbg.last_yaw_raw = g_stats.last_yaw_raw;
  g_bsp_imu_dbg.last_gz_raw = g_stats.last_gz_raw;
  g_bsp_imu_dbg.angle_frames = g_stats.angle_frames;
  g_bsp_imu_dbg.gyro_frames = g_stats.gyro_frames;
  g_bsp_imu_dbg.checksum_errors = g_stats.checksum_errors;
  g_bsp_imu_dbg.boot_zero_done =
      (g_sw_zero_state == IMU_SW_ZERO_DONE) ? 1U : 0U;
  g_bsp_imu_dbg.angle_ok = g_imu_work.angle_ok ? 1U : 0U;
  g_bsp_imu_dbg.gyro_ok = g_imu_work.gyro_ok ? 1U : 0U;
}

static void imu_yaw_zero_apply_to_work(void)
{
  g_yaw_deg_cont = 0.0f;
  g_yaw_wrapped_prev = 0.0f;
  g_yaw_cont_inited = 1U;
  g_imu_work.yaw_deg = 0.0f;
  g_imu_work.yaw_deg_cont = 0.0f;
}

static void imu_gyro_zero_apply_to_work(int16_t gz_raw)
{
  g_sw_zero_last_gz_raw = gz_raw;
  g_imu_work.gyro_z_dps =
      (int16_to_gyro_dps(gz_raw) - g_gyro_z_offset) * g_gyro_scale;
  g_imu_work.gyro_ok = true;
  g_imu_work.gyro_time_ms = HAL_GetTick();
}

/** 采集中用已累加样本的滑动平均作临时偏置，使 gz 逐步趋近 0 */
static float imu_sw_zero_gyro_offset_effective(void)
{
  if ((g_sw_zero_state == IMU_SW_ZERO_COLLECTING) && BSP_IMU_ZERO_GYRO_AT_BOOT
      && (g_sw_zero_gyro_n > 0U))
  {
    return g_sw_zero_gyro_sum / (float)g_sw_zero_gyro_n;
  }
  return g_gyro_z_offset;
}

static void imu_sw_zero_reset_samples(void)
{
  g_sw_zero_yaw_n = 0U;
  g_sw_zero_gyro_n = 0U;
  g_sw_zero_yaw_sum = 0.0f;
  g_sw_zero_gyro_sum = 0.0f;
}

static void imu_sw_zero_reset_still(void)
{
  g_sw_zero_still_gyro_n = 0U;
  g_sw_zero_still_yaw_n = 0U;
  g_sw_zero_have_yaw = 0U;
  g_sw_zero_have_gyro = 0U;
}

static bool imu_sw_zero_still_satisfied(void)
{
  bool gyro_ok = !BSP_IMU_ZERO_GYRO_AT_BOOT
                 || (g_sw_zero_still_gyro_n >= SW_ZERO_STILL_GYRO_N);
  bool yaw_ok = !BSP_IMU_ZERO_YAW_AT_BOOT
                || (g_sw_zero_still_yaw_n >= SW_ZERO_STILL_YAW_N);
  return gyro_ok && yaw_ok;
}

static void imu_sw_zero_begin_collect(void)
{
  g_sw_zero_state = IMU_SW_ZERO_COLLECTING;
  imu_sw_zero_reset_samples();
}

static void imu_sw_zero_try_finish(void)
{
  bool yaw_done = !BSP_IMU_ZERO_YAW_AT_BOOT
                  || (g_sw_zero_yaw_n >= CALIB_SAMPLE_COUNT);
  bool gyro_done = !BSP_IMU_ZERO_GYRO_AT_BOOT
                   || (g_sw_zero_gyro_n >= CALIB_SAMPLE_COUNT);

  if (!yaw_done || !gyro_done)
  {
    return;
  }

#if BSP_IMU_ZERO_YAW_AT_BOOT
  g_yaw_offset = g_sw_zero_yaw_sum / (float)CALIB_SAMPLE_COUNT;
  g_yaw_offset += IMU_HOST_YAW_OFFSET_DEG;
  imu_yaw_zero_apply_to_work();
#else
  g_yaw_offset = IMU_HOST_YAW_OFFSET_DEG;
#endif

#if BSP_IMU_ZERO_GYRO_AT_BOOT
  g_gyro_z_offset = g_sw_zero_gyro_sum / (float)CALIB_SAMPLE_COUNT;
  g_gyro_z_offset += IMU_HOST_GYRO_OFFSET_DPS;
  imu_gyro_zero_apply_to_work(g_sw_zero_last_gz_raw);
#else
  g_gyro_z_offset = IMU_HOST_GYRO_OFFSET_DPS;
#endif

  g_gyro_scale = IMU_HOST_GYRO_SCALE;

  g_sw_zero_state = IMU_SW_ZERO_DONE;
  imu_snapshot_publish();
  imu_dbg_refresh();
}

static void imu_sw_zero_on_still_gyro(int16_t gz_raw)
{
  float dps = int16_to_gyro_dps(gz_raw);

  g_sw_zero_last_gz_raw = gz_raw;

  if (g_sw_zero_have_gyro != 0U)
  {
    float dg = dps - g_sw_zero_last_gyro_dps;
    if (fabsf(dg) < SW_ZERO_STILL_GYRO_DDPS)
    {
      if (g_sw_zero_still_gyro_n < 255U)
      {
        g_sw_zero_still_gyro_n++;
      }
    }
    else
    {
      g_sw_zero_still_gyro_n = 0U;
    }
  }

  g_sw_zero_last_gyro_dps = dps;
  g_sw_zero_have_gyro = 1U;

  if (imu_sw_zero_still_satisfied())
  {
    imu_sw_zero_begin_collect();
  }
}

static void imu_sw_zero_on_still_angle(int16_t yaw_raw)
{
  float yaw_deg = int16_to_angle_deg(yaw_raw);

  if (g_sw_zero_have_yaw != 0U)
  {
    float dy = yaw_deg - g_sw_zero_last_yaw_deg;
    if (dy > 180.0f)
    {
      dy -= 360.0f;
    }
    if (dy < -180.0f)
    {
      dy += 360.0f;
    }
    if (fabsf(dy) < SW_ZERO_STILL_YAW_DEG)
    {
      if (g_sw_zero_still_yaw_n < 255U)
      {
        g_sw_zero_still_yaw_n++;
      }
    }
    else
    {
      g_sw_zero_still_yaw_n = 0U;
    }
  }

  g_sw_zero_last_yaw_deg = yaw_deg;
  g_sw_zero_have_yaw = 1U;

  if (imu_sw_zero_still_satisfied())
  {
    imu_sw_zero_begin_collect();
  }
}

static void imu_sw_zero_on_angle(int16_t yaw_raw)
{
  if (g_sw_zero_state == IMU_SW_ZERO_WAIT_STILL)
  {
    imu_sw_zero_on_still_angle(yaw_raw);
    return;
  }

  if (g_sw_zero_state != IMU_SW_ZERO_COLLECTING || !BSP_IMU_ZERO_YAW_AT_BOOT)
  {
    return;
  }
  if (g_sw_zero_yaw_n >= CALIB_SAMPLE_COUNT)
  {
    imu_sw_zero_try_finish();
    return;
  }

  g_sw_zero_yaw_sum += int16_to_angle_deg(yaw_raw);
  g_sw_zero_yaw_n++;
  imu_sw_zero_try_finish();
}

static void imu_sw_zero_on_gyro(int16_t gz_raw)
{
  if (g_sw_zero_state == IMU_SW_ZERO_WAIT_STILL)
  {
    imu_sw_zero_on_still_gyro(gz_raw);
    return;
  }

  if (g_sw_zero_state != IMU_SW_ZERO_COLLECTING || !BSP_IMU_ZERO_GYRO_AT_BOOT)
  {
    return;
  }

  g_sw_zero_last_gz_raw = gz_raw;

  if (g_sw_zero_gyro_n >= CALIB_SAMPLE_COUNT)
  {
    imu_sw_zero_try_finish();
    return;
  }

  g_sw_zero_gyro_sum += int16_to_gyro_dps(gz_raw);
  g_sw_zero_gyro_n++;
  imu_sw_zero_try_finish();
}

void BSP_IMU_RequestSoftwareZero(void)
{
  if ((g_sw_zero_state == IMU_SW_ZERO_WAIT_STILL)
      || (g_sw_zero_state == IMU_SW_ZERO_COLLECTING))
  {
    return;
  }

  if (!BSP_IMU_ZERO_YAW_AT_BOOT && !BSP_IMU_ZERO_GYRO_AT_BOOT)
  {
    g_sw_zero_state = IMU_SW_ZERO_DONE;
    imu_dbg_refresh();
    return;
  }

  g_sw_zero_t0 = HAL_GetTick();
  imu_sw_zero_reset_samples();
  imu_sw_zero_reset_still();

#if BSP_IMU_ZERO_REQUIRE_STILL
  g_sw_zero_state = IMU_SW_ZERO_WAIT_STILL;
#else
  g_sw_zero_state = IMU_SW_ZERO_COLLECTING;
#endif

  imu_dbg_refresh();
}

IMU_SwZeroState_t BSP_IMU_GetSoftwareZeroState(void)
{
  return g_sw_zero_state;
}

void BSP_IMU_ProcessSoftwareZero(void)
{
  if ((g_sw_zero_state != IMU_SW_ZERO_WAIT_STILL)
      && (g_sw_zero_state != IMU_SW_ZERO_COLLECTING))
  {
    return;
  }

  if ((HAL_GetTick() - g_sw_zero_t0) >= IMU_SW_ZERO_TIMEOUT_MS)
  {
    g_sw_zero_state = IMU_SW_ZERO_FAILED;
    imu_dbg_refresh();
  }
}

static void imu_snapshot_publish(void)
{
  uint8_t back = (uint8_t)(g_imu_active ^ 1U);
  uint32_t now = HAL_GetTick();

  g_imu_work.yaw_deg_cont = g_yaw_deg_cont;
  g_imu_work.valid = g_imu_work.angle_ok;
  g_imu_work.timestamp_ms = now;

  g_imu_snap[back].data = g_imu_work;
  g_imu_snap[back].seq = ++g_sample_seq;
  __DMB();
  g_imu_active = back;
  imu_dbg_refresh();
}

static void imu_on_angle_frame(const uint8_t *frame)
{
  int16_t yaw_raw = imu_parse_yaw_raw(frame);

  imu_sw_zero_on_angle(yaw_raw);

  float yaw = int16_to_angle_deg(yaw_raw) - g_yaw_offset;

  while (yaw > 180.0f)
  {
    yaw -= 360.0f;
  }
  while (yaw < -180.0f)
  {
    yaw += 360.0f;
  }

  g_stats.last_yaw_raw = yaw_raw;
  g_imu_work.yaw_deg = yaw;

  if (!g_yaw_cont_inited)
  {
    g_yaw_deg_cont = yaw;
    g_yaw_wrapped_prev = yaw;
    g_yaw_cont_inited = 1U;
  }
  else
  {
    float dy = yaw - g_yaw_wrapped_prev;
    if (dy > 180.0f)
    {
      dy -= 360.0f;
    }
    if (dy < -180.0f)
    {
      dy += 360.0f;
    }
    g_yaw_deg_cont += dy;
    g_yaw_wrapped_prev = yaw;
  }

  g_imu_work.angle_ok = true;
  g_imu_work.angle_time_ms = HAL_GetTick();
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
      imu_yaw_zero_apply_to_work();
    }
  }

  imu_snapshot_publish();
}

static void imu_on_gyro_frame(const uint8_t *frame)
{
  int16_t gz_raw = imu_parse_yaw_rate_raw(frame);

  imu_sw_zero_on_gyro(gz_raw);

  g_stats.last_gz_raw = gz_raw;
  {
    float off = imu_sw_zero_gyro_offset_effective();
    g_imu_work.gyro_z_dps = (int16_to_gyro_dps(gz_raw) - off) * g_gyro_scale;
  }
  g_imu_work.gyro_ok = true;
  g_imu_work.gyro_time_ms = HAL_GetTick();
  g_stats.gyro_frames++;

  imu_snapshot_publish();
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
    if ((b == IMU_TYPE_GYRO) || (b == IMU_TYPE_ANGLE))
    {
      g_frame[1] = b;
      g_frame_idx = 2U;
      g_sync_state = 2U;
    }
    else if (b == IMU_FRAME_HEADER)
    {
      g_frame[0] = b;
      g_frame_idx = 1U;
    }
    else
    {
      g_sync_state = 0U;
      g_frame_idx = 0U;
    }
    break;

  case 2:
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

static IMU_Data_t imu_read_active(void)
{
  uint8_t idx = g_imu_active;
  __DMB();
  return g_imu_snap[idx].data;
}

static bool imu_angle_fresh(IMU_Data_t d)
{
  if (!d.angle_ok)
  {
    return false;
  }
  return ((HAL_GetTick() - d.angle_time_ms) <= IMU_STALE_MS);
}

static bool imu_gyro_fresh(IMU_Data_t d)
{
  if (!d.gyro_ok)
  {
    return false;
  }
  return ((HAL_GetTick() - d.gyro_time_ms) <= IMU_STALE_MS);
}

static bool imu_wait_for_stream(uint32_t timeout_ms)
{
  uint32_t t0 = HAL_GetTick();

  while ((HAL_GetTick() - t0) < timeout_ms)
  {
    imu_parse_stream();
    if (imu_angle_fresh(imu_read_active()))
    {
      return true;
    }
    BSP_DelayMs(5);
  }
  return false;
}

static void imu_notify_task_from_isr(void)
{
  if (g_notify_task == NULL)
  {
    return;
  }

  BaseType_t hp = pdFALSE;
  vTaskNotifyGiveFromISR(g_notify_task, &hp);
  portYIELD_FROM_ISR(hp);
}

bool BSP_IMU_Init(void)
{
  memset(&g_imu_work, 0, sizeof(g_imu_work));
  memset(g_imu_snap, 0, sizeof(g_imu_snap));
  memset(&g_stats, 0, sizeof(g_stats));
  g_imu_active = 0U;
  g_sample_seq = 0U;
  g_queue_puts = 0U;
  g_last_rx_ms = 0U;
  memset(&g_bsp_imu_dbg, 0, sizeof(g_bsp_imu_dbg));
  g_yaw_offset = 0.0f;
  g_gyro_z_offset = 0.0f;
  g_gyro_scale = IMU_HOST_GYRO_SCALE;
  g_sw_zero_state = IMU_SW_ZERO_IDLE;
  g_yaw_deg_cont = 0.0f;
  g_yaw_wrapped_prev = 0.0f;
  g_yaw_cont_inited = 0U;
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

  if (!BSP_IMU_ZERO_YAW_AT_BOOT)
  {
    g_yaw_offset = IMU_HOST_YAW_OFFSET_DEG;
  }
  if (!BSP_IMU_ZERO_GYRO_AT_BOOT)
  {
    g_gyro_z_offset = IMU_HOST_GYRO_OFFSET_DPS;
  }
  g_gyro_scale = IMU_HOST_GYRO_SCALE;
  imu_dbg_refresh();

  return true;
}

void BSP_IMU_SetNotifyTask(void *task_handle)
{
  g_notify_task = (TaskHandle_t)task_handle;
}

static bool imu_restart_rx_dma(void)
{
  huart2.hdmarx->State = HAL_DMA_STATE_READY;
  huart2.hdmarx->Lock = HAL_UNLOCKED;
  huart2.ReceptionType = HAL_UART_RECEPTION_TOIDLE;

  if (HAL_DMA_Start_IT(huart2.hdmarx, (uint32_t)&huart2.Instance->DR,
                       (uint32_t)g_imu_dma_buf, IMU_DMA_BUFFER_SIZE) != HAL_OK)
  {
    return false;
  }

  __HAL_UART_CLEAR_IDLEFLAG(&huart2);
  huart2.Instance->CR3 |= USART_CR3_DMAR;
  huart2.Instance->CR1 |= USART_CR1_IDLEIE;
  return true;
}

void BSP_IMU_RxIdleCallback(uint16_t size)
{
  if (size == 0U)
  {
    return;
  }

  g_stats.rx_bytes += size;
  g_last_rx_ms = HAL_GetTick();

  size_t wrote = BSP_RB_Write(&g_imu_rb, g_imu_dma_buf, size);
  if (wrote < size)
  {
    g_stats.rb_overflow++;
  }

  imu_notify_task_from_isr();

  if (!imu_restart_rx_dma())
  {
    g_stats.parse_errors++;
  }
}

bool BSP_IMU_RecoverRx(void)
{
  if (BSP_IMU_IsLinkOk())
  {
    return true;
  }

  NVIC_DisableIRQ(USART2_IRQn);
  bool ok = imu_restart_rx_dma();
  NVIC_EnableIRQ(USART2_IRQn);
  return ok;
}

void BSP_IMU_ProcessTask(void)
{
  imu_parse_stream();
}

bool BSP_IMU_GetData(IMU_Data_t *data)
{
  return BSP_IMU_GetPose(data);
}

bool BSP_IMU_GetPose(IMU_Data_t *pose)
{
  IMU_Data_t d;

  if (pose == NULL)
  {
    return false;
  }

  d = imu_read_active();
  *pose = d;
  return imu_angle_fresh(d) && imu_gyro_fresh(d);
}

uint32_t BSP_IMU_GetSampleSeq(void)
{
  uint8_t idx = g_imu_active;
  __DMB();
  return g_imu_snap[idx].seq;
}

float BSP_IMU_GetYaw(void)
{
  return imu_read_active().yaw_deg;
}

float BSP_IMU_GetYawContinuous(void)
{
  return imu_read_active().yaw_deg_cont;
}

float BSP_IMU_GetGyroZ(void)
{
  return imu_read_active().gyro_z_dps;
}

bool BSP_IMU_IsValid(void)
{
  IMU_Data_t d = imu_read_active();
  return imu_angle_fresh(d) && imu_gyro_fresh(d);
}

bool BSP_IMU_IsAngleValid(void)
{
  return imu_angle_fresh(imu_read_active());
}

bool BSP_IMU_IsLinkOk(void)
{
  if (g_last_rx_ms == 0U)
  {
    return false;
  }
  return ((HAL_GetTick() - g_last_rx_ms) <= IMU_STALE_MS);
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

void BSP_IMU_ZeroYaw(void)
{
  g_yaw_offset += imu_read_active().yaw_deg;
  imu_yaw_zero_apply_to_work();
  imu_snapshot_publish();
}

void BSP_IMU_ResetYaw(void)
{
  BSP_IMU_ZeroYaw();
}

void BSP_IMU_GetCalibView(BSP_IMU_Dbg_t *view)
{
  if (view == NULL)
  {
    return;
  }
  taskENTER_CRITICAL();
  imu_dbg_refresh();
  *view = g_bsp_imu_dbg;
  taskEXIT_CRITICAL();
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

static void imu_cfg_delay_ms(uint32_t ms)
{
  if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING)
  {
    vTaskDelay(pdMS_TO_TICKS(ms));
  }
  else
  {
    BSP_DelayMs(ms);
  }
}

static void imu_cfg_unlock(void)
{
  (void)BSP_IMU_SendCommand(HWT101_CMD_UNLOCK_KEY, HWT101_UNLOCK_VALUE);
  imu_cfg_delay_ms(HWT101_CFG_UNLOCK_MS);
}

bool BSP_IMU_SendCommand(uint8_t cmd, uint16_t data)
{
  uint8_t buffer[HWT101_CFG_FRAME_LEN];

  buffer[0] = 0xFFU;
  buffer[1] = 0xAAU;
  buffer[2] = cmd;
  buffer[3] = (uint8_t)(data & 0xFFU);
  buffer[4] = (uint8_t)((data >> 8) & 0xFFU);

  return (HAL_UART_Transmit(&huart2, buffer, sizeof(buffer), 100U) == HAL_OK);
}

void BSP_IMU_SaveConfig(void)
{
  imu_cfg_unlock();
  (void)BSP_IMU_SendCommand(HWT101_CMD_SAVE_CONFIG, 0U);
  imu_cfg_delay_ms(HWT101_CFG_SAVE_MS);
}

void BSP_IMU_SetModuleBaudRate(uint8_t baud_reg)
{
  imu_cfg_unlock();
  (void)BSP_IMU_SendCommand(HWT101_CMD_SET_BAUD_RATE, baud_reg);
  imu_cfg_delay_ms(HWT101_CFG_UNLOCK_MS);
  BSP_IMU_SaveConfig();
}

void BSP_IMU_SetModuleOutputRate(uint8_t rate_reg)
{
  imu_cfg_unlock();
  (void)BSP_IMU_SendCommand(HWT101_CMD_SET_OUTPUT_RATE, rate_reg);
  imu_cfg_delay_ms(HWT101_CFG_UNLOCK_MS);
  BSP_IMU_SaveConfig();
}

bool BSP_IMU_ApplyDefaultModuleConfig(void)
{
  BSP_IMU_SetModuleOutputRate(HWT101_OUTPUT_RATE_100HZ);
  return true;
}

void BSP_IMU_ModuleCalibrateYaw(void)
{
  imu_cfg_unlock();
  (void)BSP_IMU_SendCommand(HWT101_CMD_CALIBRATE_YAW, HWT101_CALIBRATE_YAW_VALUE);
  imu_cfg_delay_ms(HWT101_MODULE_CAL_MS);
  imu_cfg_unlock();
  (void)BSP_IMU_SendCommand(HWT101_CMD_YAW_ZERO, 0U);
  imu_cfg_delay_ms(HWT101_CFG_UNLOCK_MS);
  BSP_IMU_SaveConfig();
}

void BSP_IMU_SetModuleYawZero(void)
{
  imu_cfg_unlock();
  (void)BSP_IMU_SendCommand(HWT101_CMD_YAW_ZERO, 0U);
  imu_cfg_delay_ms(HWT101_CFG_UNLOCK_MS);
  BSP_IMU_SaveConfig();
}

void BSP_IMU_ModuleResetDefaults(void)
{
  imu_cfg_unlock();
  (void)BSP_IMU_SendCommand(HWT101_CMD_RST_REGISTERS, 0U);
  imu_cfg_delay_ms(HWT101_CFG_UNLOCK_MS);
}
