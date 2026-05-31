/**
 * @file    T2_Encoder_Rx.c
 * @brief   四轮编码器 CAN（Emm 固件）：S_VEL/S_CPOS、ISR 队列、自测、供 T3/视觉
 */

#include "T2_Encoder_Rx.h"
#include "chassis_bench.h"
#include "emm_api_test.h"
#include "bsp_can.h"
#include "can.h"
#include "bsp_zdt_motor.h"
#include "task_queues.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>

/** 台架仅接 0x01 时置 1；整车四轮置 0 */
#ifndef T2_BENCH_SINGLE_MOTOR
#define T2_BENCH_SINGLE_MOTOR 1
#endif

/** 1=每次读速打印 CAN 十六进制（联调） */
#ifndef T2_VERBOSE_CAN_LOG
#define T2_VERBOSE_CAN_LOG 0
#endif

/* 与 T3 ODOM_WHEEL_R_M 一致：驱动轮半径 77/2 mm */
/* C1 与 T3 ODOM_WHEEL_R_M 一致：R = 77/2 mm */
#define T2_WHEEL_RADIUS_M (38.5f / 1000.0f)

#define T2_POLL_INTERVAL_MS 20U
#if (T2_BENCH_SINGLE_MOTOR != 0)
#define T2_CAN_RX_WAIT_MS 120U
#else
#define T2_CAN_RX_WAIT_MS 200U
#endif
#define T2_STATUS_LOG_MS 5000U

static const uint8_t s_motor_ids[] = {0x01U, 0x02U, 0x03U, 0x04U};
#if (T2_BENCH_SINGLE_MOTOR != 0)
#define T2_NUM_MOTORS 1U
#else
#define T2_NUM_MOTORS 4U
#endif

static uint16_t g_wheel_rpm[4];
static uint8_t g_wheel_dir[4];
static uint32_t g_wheel_ts[4];
static uint8_t g_wheel_valid[4];
static float g_wheel_pos_deg[4];
static uint8_t g_wheel_pos_valid[4];
static uint8_t g_poll_read_cpos;
static uint32_t g_enc_rx_ok;
static uint32_t g_enc_rx_timeout;
#if (T2_NUM_MOTORS > 1U)
static uint16_t g_vel_poll_miss[4];
#endif
extern osMessageQueueId_t Queue_EncoderDataHandle;

static int8_t t2_motor_index(uint8_t motor_id)
{
  for (uint8_t i = 0U; i < T2_NUM_MOTORS; i++)
  {
    if (s_motor_ids[i] == motor_id)
    {
      return (int8_t)i;
    }
  }
  return -1;
}

static void t2_apply_encoder_sample(const EncoderData_t *enc)
{
  int8_t idx;

  if (enc == NULL)
  {
    return;
  }

  idx = t2_motor_index(enc->motor_id);
  if (idx < 0)
  {
    return;
  }

  g_wheel_rpm[(uint8_t)idx] = enc->velocity_rpm;
  g_wheel_dir[(uint8_t)idx] = enc->direction;
  g_wheel_ts[(uint8_t)idx] = enc->timestamp_ms;
  g_wheel_valid[(uint8_t)idx] = 1U;
  g_enc_rx_ok++;
}

#if (T2_VERBOSE_CAN_LOG != 0)
static void t2_log_logical_cmd(const char *prefix, const BSP_CAN_LogicalCmd_t *cmd)
{
  char line[112];
  int n;

  if (cmd == NULL || cmd->len == 0U)
  {
    return;
  }

  n = snprintf(line, sizeof(line), "[T2] %sTX cmd (%uB):",
               (prefix != NULL) ? prefix : "",
               (unsigned)cmd->len);
  for (uint8_t i = 0U; i < cmd->len && n > 0 && (size_t)n < sizeof(line) - 4U; i++)
  {
    n += snprintf(line + n, sizeof(line) - (size_t)n, " %02X", cmd->bytes[i]);
  }
  if (n > 0)
  {
    (void)snprintf(line + n, sizeof(line) - (size_t)n, "\n");
    RTT_LOG_T2("%s", line);
  }
}

static void t2_log_wire_frame(const char *tag, const BSP_CAN_WireFrame_t *f)
{
  uint8_t dlc;

  if (tag == NULL || f == NULL)
  {
    return;
  }

  dlc = (f->dlc > 8U) ? 8U : f->dlc;
  RTT_LOG_T2("[T2] %s ext=0x%05lX dlc=%u data=%02X %02X %02X %02X %02X %02X %02X %02X\n",
             tag,
             (unsigned long)(f->ext_id & 0x1FFFFFU),
             (unsigned)dlc,
             (unsigned)((dlc > 0U) ? f->data[0] : 0U),
             (unsigned)((dlc > 1U) ? f->data[1] : 0U),
             (unsigned)((dlc > 2U) ? f->data[2] : 0U),
             (unsigned)((dlc > 3U) ? f->data[3] : 0U),
             (unsigned)((dlc > 4U) ? f->data[4] : 0U),
             (unsigned)((dlc > 5U) ? f->data[5] : 0U),
             (unsigned)((dlc > 6U) ? f->data[6] : 0U),
             (unsigned)((dlc > 7U) ? f->data[7] : 0U));
}

static void t2_log_last_tx(const char *prefix)
{
  BSP_CAN_LogicalCmd_t logic;
  BSP_CAN_WireFrame_t tx_wire;

  if (BSP_CAN_GetLastLogicalCmd(&logic))
  {
    t2_log_logical_cmd(prefix, &logic);
  }
  if (BSP_CAN_GetLastTxWire(&tx_wire))
  {
    t2_log_wire_frame("TX wire", &tx_wire);
  }
}
#endif

static bool t2_parse_vel_rx(const BSP_CAN_WireFrame_t *rx, EncoderData_t *enc)
{
  if ((rx == NULL) || (enc == NULL) || (rx->dlc < 4U) || (rx->data[0] != 0x35U))
  {
    return false;
  }

  enc->motor_id = (uint8_t)((rx->ext_id >> 8) & 0xFFU);
  enc->direction = rx->data[1];
  enc->velocity_rpm = (uint16_t)(((uint16_t)rx->data[2] << 8) | rx->data[3]);
  enc->timestamp_ms = HAL_GetTick();
  return (t2_motor_index(enc->motor_id) >= 0);
}

static uint8_t t2_sys_param_func(SysParams_t param)
{
  switch (param)
  {
    case S_VBUS:
      return 0x24U;
    case S_FLAG:
      return 0x3AU;
    case S_OFLAG:
      return 0x3BU;
    case S_VEL:
      return 0x35U;
    case S_CPOS:
      return 0x36U;
    default:
      return 0U;
  }
}

static void t2_drain_encoder_queue(void);

static bool t2_apply_cpos_rx(const BSP_CAN_WireFrame_t *rx)
{
  int8_t idx;
  uint32_t pos_raw;
  float pos_deg;

  if ((rx == NULL) || (rx->data[0] != 0x36U) || (rx->dlc < 6U))
  {
    return false;
  }

  pos_raw = ((uint32_t)rx->data[2] << 24) | ((uint32_t)rx->data[3] << 16) |
            ((uint32_t)rx->data[4] << 8) | (uint32_t)rx->data[5];
  pos_deg = (float)pos_raw * 360.0f / 65536.0f;
  if (rx->data[1] != 0U)
  {
    pos_deg = -pos_deg;
  }

  idx = t2_motor_index((uint8_t)((rx->ext_id >> 8) & 0xFFU));
  if (idx < 0)
  {
    return false;
  }

  g_wheel_pos_deg[(uint8_t)idx] = pos_deg;
  g_wheel_pos_valid[(uint8_t)idx] = 1U;
  return true;
}

/** 消费任意轮 S_VEL/S_CPOS 回包；若命中 want_motor+want_func 则返回 true */
static bool t2_consume_rx_wire(const BSP_CAN_WireFrame_t *rx, uint8_t want_motor, uint8_t want_func,
                               BSP_CAN_WireFrame_t *matched_out)
{
  EncoderData_t enc;
  uint8_t mid;

  if (rx == NULL)
  {
    return false;
  }

  mid = (uint8_t)((rx->ext_id >> 8) & 0xFFU);

  if (rx->data[0] == 0x35U)
  {
    if (!t2_parse_vel_rx(rx, &enc))
    {
      return false;
    }
    t2_apply_encoder_sample(&enc);
    if ((mid == want_motor) && (want_func == 0x35U))
    {
      if (matched_out != NULL)
      {
        *matched_out = *rx;
      }
      return true;
    }
    return false;
  }

  if (rx->data[0] == 0x36U)
  {
    (void)t2_apply_cpos_rx(rx);
    if ((mid == want_motor) && (want_func == 0x36U))
    {
      if (matched_out != NULL)
      {
        *matched_out = *rx;
      }
      return true;
    }
  }

  return false;
}

static bool t2_request_sys_param(uint8_t motor_id, SysParams_t param, BSP_CAN_WireFrame_t *rx_wire)
{
  uint8_t want = t2_sys_param_func(param);
  uint32_t t0;

  if (want == 0U || rx_wire == NULL)
  {
    return false;
  }

  BSP_CAN_ClearRxFlag();
  Emm_V5_Read_Sys_Params(motor_id, param);
#if (T2_VERBOSE_CAN_LOG != 0)
  t2_log_last_tx("");
#endif

  t0 = osKernelGetTickCount();
  for (;;)
  {
    t2_drain_encoder_queue();

    if (BSP_CAN_TakeRxFlag() && BSP_CAN_GetLastRxWire(rx_wire))
    {
      if (t2_consume_rx_wire(rx_wire, motor_id, want, rx_wire))
      {
#if (T2_VERBOSE_CAN_LOG != 0)
        t2_log_wire_frame("RX wire", rx_wire);
#endif
        return true;
      }
    }

    if ((osKernelGetTickCount() - t0) >= pdMS_TO_TICKS(T2_CAN_RX_WAIT_MS))
    {
      g_enc_rx_timeout++;
#if (T2_NUM_MOTORS > 1U)
      {
        int8_t mi = t2_motor_index(motor_id);
        if ((mi >= 0) && (want == 0x35U))
        {
          g_vel_poll_miss[(uint8_t)mi]++;
        }
      }
#endif
      t2_drain_encoder_queue();
      return false;
    }
    osDelay(1);
  }
}

static bool t2_request_velocity(uint8_t motor_id, EncoderData_t *enc_out)
{
  BSP_CAN_WireFrame_t rx_wire;

  if (!t2_request_sys_param(motor_id, S_VEL, &rx_wire))
  {
    return false;
  }
#if (T2_VERBOSE_CAN_LOG != 0)
  t2_log_last_tx("");
#endif

  if (!t2_parse_vel_rx(&rx_wire, enc_out))
  {
    return false;
  }

#if (T2_VERBOSE_CAN_LOG != 0)
  RTT_LOG_T2("[T2] RX vel id=0x%02X dir=%u rpm=%u\n",
             (unsigned)enc_out->motor_id,
             (unsigned)enc_out->direction,
             (unsigned)enc_out->velocity_rpm);
#endif

  return true;
}

static bool t2_request_position(uint8_t motor_id, float *pos_deg_out)
{
  BSP_CAN_WireFrame_t rx_wire;
  int8_t idx;

  if (pos_deg_out == NULL)
  {
    return false;
  }

  if (!t2_request_sys_param(motor_id, S_CPOS, &rx_wire))
  {
    return false;
  }

  if (!t2_apply_cpos_rx(&rx_wire))
  {
    return false;
  }

  idx = t2_motor_index(motor_id);
  if (idx >= 0)
  {
    *pos_deg_out = g_wheel_pos_deg[(uint8_t)idx];
  }

#if (T2_VERBOSE_CAN_LOG != 0)
  RTT_LOG_T2("[T2] RX pos id=0x%02X deg=%.2f\n", (unsigned)motor_id, (double)*pos_deg_out);
#endif
  return true;
}

static void t2_drain_encoder_queue(void)
{
  EncoderData_t enc;

  while (osMessageQueueGet(Queue_EncoderDataHandle, &enc, NULL, 0U) == osOK)
  {
    t2_apply_encoder_sample(&enc);
  }
}

bool T2_SelfTestPassed(void)
{
  return (g_chassis_bench_seq_pass != 0U);
}

bool T2_GetWheelSpeedRaw(uint16_t rpm_out[4], uint8_t dir_out[4])
{
  if ((rpm_out == NULL) || (dir_out == NULL))
  {
    return false;
  }

  taskENTER_CRITICAL();
  for (uint8_t i = 0U; i < 4U; i++)
  {
    rpm_out[i] = g_wheel_rpm[i];
    dir_out[i] = g_wheel_dir[i];
  }
  taskEXIT_CRITICAL();
  return true;
}

bool T2_GetWheelPositionDeg(float pos_deg_out[4])
{
  if (pos_deg_out == NULL)
  {
    return false;
  }

  taskENTER_CRITICAL();
  for (uint8_t i = 0U; i < 4U; i++)
  {
    pos_deg_out[i] = g_wheel_pos_valid[i] ? g_wheel_pos_deg[i] : 0.0f;
  }
  taskEXIT_CRITICAL();
  return true;
}

bool T2_GetWheelSpeedMps(float v_out[4])
{
  const float rpm_to_mps = (2.0f * 3.14159265f / 60.0f) * T2_WHEEL_RADIUS_M;

  if (v_out == NULL)
  {
    return false;
  }

  taskENTER_CRITICAL();
  for (uint8_t i = 0U; i < 4U; i++)
  {
    float mag = (float)g_wheel_rpm[i] * rpm_to_mps;
    if (g_wheel_dir[i] != 0U)
    {
      mag = -mag;
    }
    v_out[i] = g_wheel_valid[i] ? mag : 0.0f;
  }
  taskEXIT_CRITICAL();
  return true;
}

void T2_Encoder_Rx_Task(void *argument)
{
  uint8_t poll_idx = 0U;
  uint32_t status_tick = 0U;

  (void)argument;

  RTT_LOG_T2("[T2] Encoder Rx Emm FW motors=%u bench=%u Terminal 5\n",
             (unsigned)T2_NUM_MOTORS,
             (unsigned)T2_BENCH_SINGLE_MOTOR);

  osDelay(300);

  if (!BSP_CAN_StartBus())
  {
    RTT_LOG_T2("[T2] CAN StartBus FAILED state=%u ESR=0x%08lX\n",
               (unsigned)hcan1.State,
               (unsigned long)hcan1.Instance->ESR);
  }
  else
  {
    RTT_LOG_T2("[T2] CAN bus started\n");
  }

#if (T2_EMM_API_TEST_ON_BOOT != 0)
  if (hcan1.State == HAL_CAN_STATE_LISTENING)
  {
    /* workflow settle 2s 后再留 3s，确保 JLink RTT 已连接 */
    osDelay(3000);
    EmmApiTest_T2_RunReadSuite(s_motor_ids[0]);
  }
#endif

  status_tick = osKernelGetTickCount();

  while (g_chassis_bench_done == 0U)
  {
    osDelay(50);
  }
#if (T4_CHASSIS_BENCH_SYNC_ON_BOOT != 0) || (T4_CHASSIS_BENCH_SEQ_ON_BOOT != 0) || \
    (T4_CHASSIS_BENCH_PROBE_ON_BOOT != 0)
  RTT_LOG_T2("[T2] T4 chassis bench done, start wheel polling\n");
#endif

#if (T2_NUM_MOTORS > 1U)
  {
    EncoderData_t enc;
    RTT_LOG_T2("[T2] priming S_VEL for 4 wheels...\n");
    for (uint8_t pi = 0U; pi < T2_NUM_MOTORS; pi++)
    {
      (void)t2_request_velocity(s_motor_ids[pi], &enc);
      osDelay(5);
    }
    RTT_LOG_T2("[T2] primed valid FL=%u FR=%u RL=%u RR=%u miss=%u/%u/%u/%u\n",
               (unsigned)g_wheel_valid[0],
               (unsigned)g_wheel_valid[1],
               (unsigned)g_wheel_valid[2],
               (unsigned)g_wheel_valid[3],
               (unsigned)g_vel_poll_miss[0],
               (unsigned)g_vel_poll_miss[1],
               (unsigned)g_vel_poll_miss[2],
               (unsigned)g_vel_poll_miss[3]);
  }
#endif

  for (;;)
  {
    EncoderData_t enc;

    if (BSP_CAN_IsBusOff())
    {
      BSP_CAN_RecoverBus();
    }

    t2_drain_encoder_queue();

    if (g_poll_read_cpos != 0U)
    {
      float pos_deg = 0.0f;
      (void)t2_request_position(s_motor_ids[poll_idx], &pos_deg);
    }
    else if (t2_request_velocity(s_motor_ids[poll_idx], &enc))
    {
      t2_apply_encoder_sample(&enc);
      (void)osMessageQueuePut(Queue_EncoderDataHandle, &enc, 0U, 0U);
    }
    g_poll_read_cpos ^= 1U;

    poll_idx = (uint8_t)((poll_idx + 1U) % T2_NUM_MOTORS);

    {
      uint32_t now = osKernelGetTickCount();
      if ((now - status_tick) >= pdMS_TO_TICKS(T2_STATUS_LOG_MS))
      {
        status_tick = now;
        BSP_CAN_Stats_t stats;
        BSP_CAN_GetStats(&stats);
        BSP_CAN_RefreshMonitor();
#if (T2_NUM_MOTORS > 1U)
        for (uint8_t wi = 0U; wi < T2_NUM_MOTORS; wi++)
        {
          RTT_LOG_T2("[T2] wheel%u id=0x%02X rpm=%u pos=%.1f valid=%u pos_v=%u\n",
                     (unsigned)wi,
                     (unsigned)s_motor_ids[wi],
                     (unsigned)g_wheel_rpm[wi],
                     (double)g_wheel_pos_deg[wi],
                     (unsigned)g_wheel_valid[wi],
                     (unsigned)g_wheel_pos_valid[wi]);
        }
        RTT_LOG_T2("[T2] rx_ok=%lu tx=%lu fail=%lu lec=%u vel_miss=%u/%u/%u/%u\n",
                   (unsigned long)g_enc_rx_ok,
                   (unsigned long)stats.tx_ok,
                   (unsigned long)stats.tx_fail,
                   (unsigned)BSP_CAN_GetLastErrorCode(),
#if (T2_NUM_MOTORS > 1U)
                   (unsigned)g_vel_poll_miss[0],
                   (unsigned)g_vel_poll_miss[1],
                   (unsigned)g_vel_poll_miss[2],
                   (unsigned)g_vel_poll_miss[3]
#else
                   0U, 0U, 0U, 0U
#endif
                   );
#else
        RTT_LOG_T2("[T2] wheel0 rpm=%u pos=%.1f valid=%u pos_v=%u rx_ok=%lu tx=%lu fail=%lu lec=%u\n",
                   (unsigned)g_wheel_rpm[0],
                   (double)g_wheel_pos_deg[0],
                   (unsigned)g_wheel_valid[0],
                   (unsigned)g_wheel_pos_valid[0],
                   (unsigned long)g_enc_rx_ok,
                   (unsigned long)stats.tx_ok,
                   (unsigned long)stats.tx_fail,
                   (unsigned)BSP_CAN_GetLastErrorCode());
#endif
      }
    }

    osDelay(pdMS_TO_TICKS(T2_POLL_INTERVAL_MS));
  }
}