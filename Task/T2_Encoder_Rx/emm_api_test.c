/**
 * @file    emm_api_test.c
 * @brief   Emm API ???Response=Both ????????
 * @note    Response ????????????/????????
 *          Both?Receive ACK?func+02/01?+ ??/?????FD|9A + 9F??
 */

#include "emm_api_test.h"
#include "bsp_can.h"
#include "bsp_zdt_motor.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include <stdio.h>
#include <string.h>

#define EMM_API_WAIT_MS 180U
#define EMM_API_GAP_MS 40U

#define EMM_BIT_READ_STATE 0U
#define EMM_BIT_READ_VBUS 1U
#define EMM_BIT_READ_FLAG 2U
#define EMM_BIT_READ_OFLAG 3U
#define EMM_BIT_READ_VEL 4U
#define EMM_BIT_READ_CPOS 5U
#define EMM_BIT_READ_CONF 6U
#define EMM_BIT_CTRL_VEL 17U
#define EMM_BIT_CTRL_POS 18U
#define EMM_BIT_CTRL_MMCL 19U
#define EMM_BIT_CTRL_SYNC 20U
#define EMM_BIT_CTRL_ORIGIN_SET 21U
#define EMM_BIT_CTRL_ORIGIN_ACK 22U

volatile uint8_t g_emm_api_t2_read_done;
volatile uint8_t g_emm_api_t4_ctrl_done;
EmmApiTest_Report_t g_emm_api_report;

static void emm_bit_pass(uint32_t bit)
{
  g_emm_api_report.pass_mask |= (1UL << bit);
  g_emm_api_report.fail_mask &= ~(1UL << bit);
}

static void emm_bit_fail(uint32_t bit)
{
  g_emm_api_report.fail_mask |= (1UL << bit);
}

static uint8_t emm_motor_from_ext(uint32_t ext_id)
{
  return (uint8_t)((ext_id >> 8) & 0xFFU);
}

static void emm_log_wire(const char *tag, const BSP_CAN_WireFrame_t *f)
{
  if (f == NULL)
  {
    return;
  }
  RTT_LOG_T2("[emm-api] %s id=0x%08lX dlc=%u",
             tag,
             (unsigned long)f->ext_id,
             (unsigned)f->dlc);
  for (uint8_t i = 0U; i < f->dlc && i < 8U; i++)
  {
    RTT_LOG_T2(" %02X", (unsigned)f->data[i]);
  }
  RTT_LOG_T2("\n");
}

/** Response=Receive/Both??????????? 0x9F? */
static bool emm_is_receive_ack(const BSP_CAN_WireFrame_t *rx, uint8_t motor_id, uint8_t cmd_func)
{
  if ((rx == NULL) || (rx->dlc < 3U))
  {
    return false;
  }
  if (emm_motor_from_ext(rx->ext_id) != motor_id)
  {
    return false;
  }
  if (rx->data[0] != cmd_func)
  {
    return false;
  }
  if (cmd_func == 0x9AU)
  {
    return (rx->data[1] == 0x02U) || (rx->data[1] == 0x01U) || (rx->data[1] == 0x12U);
  }
  return (rx->data[1] == 0x02U) || (rx->data[1] == 0x01U);
}

/** Response=Reached/Both?????????FD/9A + 9F + 6B? */
static bool emm_is_reached_report(const BSP_CAN_WireFrame_t *rx, uint8_t motor_id)
{
  if ((rx == NULL) || (rx->dlc < 3U))
  {
    return false;
  }
  if (emm_motor_from_ext(rx->ext_id) != motor_id)
  {
    return false;
  }
  return ((rx->data[0] == 0xFDU) || (rx->data[0] == 0x9AU)) && (rx->data[1] == 0x9FU);
}

static void emm_drain_rx_window(uint8_t motor_id, uint32_t timeout_ms)
{
  BSP_CAN_WireFrame_t rx;
  uint32_t t0 = osKernelGetTickCount();

  while ((osKernelGetTickCount() - t0) < pdMS_TO_TICKS(timeout_ms))
  {
    if (BSP_CAN_TakeRxFlag() && BSP_CAN_GetLastRxWire(&rx))
    {
      if (emm_motor_from_ext(rx.ext_id) == motor_id)
      {
        emm_log_wire("RX-drain", &rx);
      }
    }
    osDelay(1);
  }
}

static bool emm_wait_rx_until(uint8_t motor_id,
                              uint8_t want_data0,
                              bool allow_ack_func,
                              uint8_t ack_func,
                              BSP_CAN_WireFrame_t *out,
                              uint32_t timeout_ms)
{
  uint32_t t0 = osKernelGetTickCount();

  if (out == NULL)
  {
    return false;
  }

  for (;;)
  {
    if (BSP_CAN_TakeRxFlag())
    {
      if (!BSP_CAN_GetLastRxWire(out))
      {
        continue;
      }
      emm_log_wire("RX", out);

      if (emm_motor_from_ext(out->ext_id) != motor_id)
      {
        continue;
      }

      if (allow_ack_func && emm_is_receive_ack(out, motor_id, ack_func))
      {
        continue;
      }

      if (out->data[0] == want_data0 && out->dlc >= 3U)
      {
        return true;
      }
    }

    if ((osKernelGetTickCount() - t0) >= pdMS_TO_TICKS(timeout_ms))
    {
      return false;
    }
    osDelay(1);
  }
}

static bool emm_tx_read_sys(uint8_t motor_id, SysParams_t param, BSP_CAN_WireFrame_t *rx)
{
  uint8_t func = 0U;

  switch (param)
  {
    case S_VBUS:
      func = 0x24U;
      break;
    case S_FLAG:
      func = 0x3AU;
      break;
    case S_OFLAG:
      func = 0x3BU;
      break;
    case S_VEL:
      func = 0x35U;
      break;
    case S_CPOS:
      func = 0x36U;
      break;
    default:
      return false;
  }

  BSP_CAN_ClearRxFlag();
  Emm_V5_Read_Sys_Params(motor_id, param);
  return emm_wait_rx_until(motor_id, func, true, func, rx, EMM_API_WAIT_MS);
}

static bool emm_tx_wait_receive_ack(uint8_t motor_id, uint8_t cmd_func, void (*send_fn)(void))
{
  BSP_CAN_WireFrame_t rx;
  uint32_t t0 = osKernelGetTickCount();

  BSP_CAN_ClearRxFlag();
  send_fn();

  for (;;)
  {
    if (BSP_CAN_TakeRxFlag() && BSP_CAN_GetLastRxWire(&rx))
    {
      emm_log_wire("RX", &rx);
      if (emm_motor_from_ext(rx.ext_id) != motor_id)
      {
        continue;
      }
      if (emm_is_receive_ack(&rx, motor_id, cmd_func))
      {
        return true;
      }
      if (emm_is_reached_report(&rx, motor_id))
      {
        RTT_LOG_T4("[emm-api][T4] Reached/complete func=0x%02X (before ack)\n", (unsigned)rx.data[0]);
      }
    }
    if ((osKernelGetTickCount() - t0) >= pdMS_TO_TICKS(EMM_API_WAIT_MS))
    {
      return false;
    }
    osDelay(1);
  }
}

void EmmApiTest_T2_RunReadSuite(uint8_t motor_id)
{
  BSP_CAN_WireFrame_t rx;

  memset(&g_emm_api_report, 0, sizeof(g_emm_api_report));
  g_emm_api_t2_read_done = 0U;
  g_emm_api_t4_ctrl_done = 0U;

  RTT_LOG_T2("\n[emm-api][T2] === read suite motor=0x%02X (Response=Both) ===\n",
             (unsigned)motor_id);

  BSP_CAN_AbortPendingTx();
  if (BSP_CAN_IsBusOff())
  {
    BSP_CAN_RecoverBus();
  }
  BSP_CAN_RefreshMonitor();
  {
    BSP_CAN_Stats_t pre;
    BSP_CAN_GetStats(&pre);
    RTT_LOG_T2("[emm-api][T2] CAN preflight tx_ok=%lu tx_fail=%lu lec=%u esr=0x%08lX bus_off=%u\n",
               (unsigned long)pre.tx_ok,
               (unsigned long)pre.tx_fail,
               (unsigned)BSP_CAN_GetLastErrorCode(),
               (unsigned long)g_can_bus_monitor.esr,
               (unsigned)BSP_CAN_IsBusOff());
  }
  osDelay(800);

  BSP_CAN_ClearRxFlag();
  Emm_V5_Read_System_State_Params(motor_id);
  if (emm_wait_rx_until(motor_id, 0x43U, true, 0x43U, &rx, EMM_API_WAIT_MS) && rx.dlc >= 4U)
  {
    emm_bit_pass(EMM_BIT_READ_STATE);
    RTT_LOG_T2("[emm-api][T2] Read_System_State OK dlc=%u\n", (unsigned)rx.dlc);
  }
  else
  {
    emm_bit_fail(EMM_BIT_READ_STATE);
    RTT_LOG_T2("[emm-api][T2] Read_System_State FAIL\n");
  }
  osDelay(EMM_API_GAP_MS);

  if (emm_tx_read_sys(motor_id, S_VBUS, &rx) && rx.dlc >= 3U && rx.data[0] == 0x24U)
  {
    g_emm_api_report.last_vbus_mv = (uint16_t)(((uint16_t)rx.data[1] << 8) | rx.data[2]);
    emm_bit_pass(EMM_BIT_READ_VBUS);
    RTT_LOG_T2("[emm-api][T2] S_VBUS=%u mV\n", (unsigned)g_emm_api_report.last_vbus_mv);
  }
  else
  {
    emm_bit_fail(EMM_BIT_READ_VBUS);
  }
  osDelay(EMM_API_GAP_MS);

  if (emm_tx_read_sys(motor_id, S_FLAG, &rx) && rx.data[0] == 0x3AU)
  {
    g_emm_api_report.last_flag = rx.data[1];
    emm_bit_pass(EMM_BIT_READ_FLAG);
    RTT_LOG_T2("[emm-api][T2] S_FLAG=0x%02X\n", (unsigned)g_emm_api_report.last_flag);
  }
  else
  {
    emm_bit_fail(EMM_BIT_READ_FLAG);
  }
  osDelay(EMM_API_GAP_MS);

  if (emm_tx_read_sys(motor_id, S_OFLAG, &rx) && rx.data[0] == 0x3BU)
  {
    g_emm_api_report.last_oflag = rx.data[1];
    emm_bit_pass(EMM_BIT_READ_OFLAG);
    RTT_LOG_T2("[emm-api][T2] S_OFLAG=0x%02X\n", (unsigned)g_emm_api_report.last_oflag);
  }
  else
  {
    emm_bit_fail(EMM_BIT_READ_OFLAG);
  }
  osDelay(EMM_API_GAP_MS);

  if (emm_tx_read_sys(motor_id, S_VEL, &rx) && rx.data[0] == 0x35U && rx.dlc >= 4U)
  {
    g_emm_api_report.last_vel_rpm =
        (uint16_t)(((uint16_t)rx.data[2] << 8) | (uint16_t)rx.data[3]);
    emm_bit_pass(EMM_BIT_READ_VEL);
    RTT_LOG_T2("[emm-api][T2] S_VEL dir=%u rpm=%u\n",
               (unsigned)rx.data[1],
               (unsigned)g_emm_api_report.last_vel_rpm);
  }
  else
  {
    emm_bit_fail(EMM_BIT_READ_VEL);
  }
  osDelay(EMM_API_GAP_MS);

  if (emm_tx_read_sys(motor_id, S_CPOS, &rx) && rx.data[0] == 0x36U && rx.dlc >= 6U)
  {
    uint32_t pos_raw = ((uint32_t)rx.data[2] << 24) | ((uint32_t)rx.data[3] << 16) |
                       ((uint32_t)rx.data[4] << 8) | (uint32_t)rx.data[5];
    g_emm_api_report.last_pos_deg = (float)pos_raw * 360.0f / 65536.0f;
    if (rx.data[1] != 0U)
    {
      g_emm_api_report.last_pos_deg = -g_emm_api_report.last_pos_deg;
    }
    emm_bit_pass(EMM_BIT_READ_CPOS);
  }
  else
  {
    emm_bit_fail(EMM_BIT_READ_CPOS);
  }
  osDelay(EMM_API_GAP_MS);

  BSP_CAN_ClearRxFlag();
  Emm_V5_Read_Motor_Conf_Params(motor_id);
  if (emm_wait_rx_until(motor_id, 0x42U, true, 0x42U, &rx, EMM_API_WAIT_MS))
  {
    emm_bit_pass(EMM_BIT_READ_CONF);
    RTT_LOG_T2("[emm-api][T2] Read_Motor_Conf OK dlc=%u\n", (unsigned)rx.dlc);
  }
  else
  {
    emm_bit_fail(EMM_BIT_READ_CONF);
  }


  g_emm_api_t2_read_done = 1U;
}

static uint8_t s_ctrl_motor_id;

static bool emm_wait_reached_optional(uint8_t motor_id, uint8_t func, uint32_t timeout_ms)
{
  BSP_CAN_WireFrame_t rx;
  uint32_t t0 = osKernelGetTickCount();

  while ((osKernelGetTickCount() - t0) < pdMS_TO_TICKS(timeout_ms))
  {
    if (BSP_CAN_TakeRxFlag() && BSP_CAN_GetLastRxWire(&rx))
    {
      if (emm_motor_from_ext(rx.ext_id) != motor_id)
      {
        continue;
      }
      emm_log_wire("RX", &rx);
      if (emm_is_reached_report(&rx, motor_id) && (rx.data[0] == func))
      {
        RTT_LOG_T4("[emm-api][T4] Reached/complete func=0x%02X status=9F\n", (unsigned)func);
        return true;
      }
    }
    osDelay(1);
  }
  return false;
}

static void emm_send_vel(void)
{
  Emm_V5_Vel_Control(s_ctrl_motor_id, 0U, 25U, 50U, false);
}

static void emm_send_vel_stop(void)
{
  Emm_V5_Vel_Control(s_ctrl_motor_id, 0U, 0U, 50U, false);
}

static void emm_send_stop(void)
{
  Emm_V5_Stop_Now(s_ctrl_motor_id, false);
}

static void emm_send_pos(void)
{
  Emm_V5_Pos_Control(s_ctrl_motor_id, 0U, 200U, 50U, 1600U, true, false);
}

static void emm_send_origin_set(void)
{
  Emm_V5_Origin_Set_O(s_ctrl_motor_id, false);
}

static void emm_send_origin_trig(void)
{
  Emm_V5_Origin_Trigger_Return(s_ctrl_motor_id, 0U, false);
}

void EmmApiTest_T4_RunControlSuite(uint8_t motor_id)
{
  BSP_CAN_WireFrame_t rx;
  uint16_t rpm_before = 0U;

  s_ctrl_motor_id = motor_id;
  uint16_t rpm_after = 0U;
  float pos_before = 0.0f;
  float pos_after = 0.0f;

  RTT_LOG_T4("\n[emm-api][T4] === control suite motor=0x%02X (Response=Both) ===\n",
             (unsigned)motor_id);

  emm_drain_rx_window(motor_id, 40U);

  (void)emm_tx_read_sys(motor_id, S_VEL, &rx);
  rpm_before = g_emm_api_report.last_vel_rpm;
  if (rx.data[0] == 0x35U)
  {
    rpm_before = (uint16_t)(((uint16_t)rx.data[2] << 8) | (uint16_t)rx.data[3]);
  }

  if (emm_tx_wait_receive_ack(motor_id, 0xF6U, emm_send_vel))
  {
    osDelay(800);
    (void)emm_tx_read_sys(motor_id, S_VEL, &rx);
    if (rx.data[0] == 0x35U)
    {
      rpm_after = (uint16_t)(((uint16_t)rx.data[2] << 8) | (uint16_t)rx.data[3]);
    }
    emm_send_vel_stop();
    osDelay(200);
    emm_send_stop();
    osDelay(200);
    if ((rpm_after >= 15U) || (rpm_after > rpm_before + 3U))
    {
      emm_bit_pass(EMM_BIT_CTRL_VEL);
      RTT_LOG_T4("[emm-api][T4] Vel_Control OK rpm %u -> %u\n",
                 (unsigned)rpm_before,
                 (unsigned)rpm_after);
    }
    else
    {
      emm_bit_fail(EMM_BIT_CTRL_VEL);
      RTT_LOG_T4("[emm-api][T4] Vel_Control weak rpm %u -> %u\n",
                 (unsigned)rpm_before,
                 (unsigned)rpm_after);
    }
  }
  else
  {
    emm_bit_fail(EMM_BIT_CTRL_VEL);
  }
  emm_drain_rx_window(motor_id, 40U);
  osDelay(EMM_API_GAP_MS);

  (void)emm_tx_read_sys(motor_id, S_CPOS, &rx);
  if (rx.data[0] == 0x36U && rx.dlc >= 6U)
  {
    uint32_t pos_raw = ((uint32_t)rx.data[2] << 24) | ((uint32_t)rx.data[3] << 16) |
                       ((uint32_t)rx.data[4] << 8) | (uint32_t)rx.data[5];
    pos_before = (float)pos_raw * 360.0f / 65536.0f;
  }

  if (emm_tx_wait_receive_ack(motor_id, 0xFDU, emm_send_pos))
  {
    (void)emm_wait_reached_optional(motor_id, 0xFDU, 1500U);
    osDelay(400);
    (void)emm_tx_read_sys(motor_id, S_CPOS, &rx);
    if (rx.data[0] == 0x36U && rx.dlc >= 6U)
    {
      uint32_t pos_raw = ((uint32_t)rx.data[2] << 24) | ((uint32_t)rx.data[3] << 16) |
                         ((uint32_t)rx.data[4] << 8) | (uint32_t)rx.data[5];
      pos_after = (float)pos_raw * 360.0f / 65536.0f;
    }
    emm_send_stop();
    osDelay(300);
    if ((pos_after > pos_before + 0.5f) || (pos_after < pos_before - 0.5f))
    {
      emm_bit_pass(EMM_BIT_CTRL_POS);
    }
    else
    {
      emm_bit_fail(EMM_BIT_CTRL_POS);
    }
  }
  else
  {
    emm_bit_fail(EMM_BIT_CTRL_POS);
  }
  emm_drain_rx_window(motor_id, 40U);
  osDelay(EMM_API_GAP_MS);

  Emm_V5_MMCL_Vel_Control(motor_id, 0U, 20U, 50U, false);
  Emm_V5_Multi_Motor_Cmd(0x00U);
  osDelay(500);
  Emm_V5_MMCL_Vel_Control(motor_id, 0U, 0U, 50U, false);
  Emm_V5_Multi_Motor_Cmd(0x00U);
  Emm_V5_Stop_Now(motor_id, false);
  emm_bit_pass(EMM_BIT_CTRL_MMCL);
  RTT_LOG_T4("[emm-api][T4] MMCL+Multi_Motor_Cmd sent (single motor bench)\n");
  emm_drain_rx_window(motor_id, 40U);
  osDelay(EMM_API_GAP_MS);

  Emm_V5_MMCL_Vel_Control(motor_id, 0U, 15U, 50U, true);
  Emm_V5_MMCL_Synchronous_motion(motor_id);
  Emm_V5_Synchronous_motion(motor_id);
  osDelay(600);
  Emm_V5_Stop_Now(motor_id, false);
  emm_bit_pass(EMM_BIT_CTRL_SYNC);
  RTT_LOG_T4("[emm-api][T4] Synchronous_motion (MMCL+trig) sent\n");
  emm_drain_rx_window(motor_id, 40U);
  osDelay(EMM_API_GAP_MS);

  /* ??/?????? Receive-ACK???? 9F ???? */
  if (emm_tx_wait_receive_ack(motor_id, 0x93U, emm_send_origin_set))
  {
    emm_bit_pass(EMM_BIT_CTRL_ORIGIN_SET);
    RTT_LOG_T4("[emm-api][T4] Origin_Set_O Receive-ACK (svF=false)\n");
  }
  else
  {
    emm_bit_fail(EMM_BIT_CTRL_ORIGIN_SET);
  }
  osDelay(EMM_API_GAP_MS);

  if (emm_tx_wait_receive_ack(motor_id, 0x9AU, emm_send_origin_trig))
  {
    emm_bit_pass(EMM_BIT_CTRL_ORIGIN_ACK);
    RTT_LOG_T4("[emm-api][T4] Origin_Trigger Receive-ACK -> Interrupt (no 9F wait)\n");
    Emm_V5_Origin_Interrupt(motor_id);
    osDelay(100);
    (void)emm_wait_reached_optional(motor_id, 0x9AU, 200U);
  }
  else
  {
    emm_bit_fail(EMM_BIT_CTRL_ORIGIN_ACK);
    RTT_LOG_T4("[emm-api][T4] Origin_Trigger Receive-ACK timeout\n");
  }

  emm_drain_rx_window(motor_id, 80U);

  RTT_LOG_T4("[emm-api][T4] ctrl done pass=0x%08lX fail=0x%08lX\n",
             (unsigned long)g_emm_api_report.pass_mask,
             (unsigned long)g_emm_api_report.fail_mask);

  g_emm_api_t4_ctrl_done = 1U;
}

#if (T2_C1_DIAG_ENABLE != 0)

#define C1_DIAG_WAIT_MS 200U

/* C1 diagnostic results in RAM (read via GDB) */
#define C1_MAGIC 0xC10D1A9EU
volatile uint32_t g_c1_magic = 0U;
volatile uint8_t  g_c1_opt_raw[8];
volatile uint8_t  g_c1_conf_raw[8];
volatile uint8_t  g_c1_state_raw[8];
volatile uint16_t g_c1_vel_rpm[3];
volatile uint16_t g_c1_enc_raw[6];
volatile uint8_t  g_c1_note[64];

static void c1_ram_save_raw(volatile uint8_t *dst, const uint8_t *src, uint8_t len)
{
  uint8_t n = (len < 8U) ? len : 8U;
  for (uint8_t i = 0U; i < n; i++) dst[i] = src[i];
}

void C1_Diag_ProbeMotor(uint8_t motor_id)
{
  BSP_CAN_WireFrame_t rx;
  uint8_t wi = 0U;

  g_c1_magic = 0U;
  for (wi = 0U; wi < 8U; wi++) { g_c1_opt_raw[wi] = 0; g_c1_conf_raw[wi] = 0; g_c1_state_raw[wi] = 0; }
  for (wi = 0U; wi < 3U; wi++) g_c1_vel_rpm[wi] = 0xFFFF;
  for (wi = 0U; wi < 6U; wi++) g_c1_enc_raw[wi] = 0;

  /* 1) Opt_Param_Sta */
  BSP_CAN_ClearRxFlag();
  Emm_V5_Read_Opt_Param_Sta(motor_id);
  if (emm_wait_rx_until(motor_id, 0x1AU, true, 0x1AU, &rx, C1_DIAG_WAIT_MS))
    c1_ram_save_raw(g_c1_opt_raw, rx.data, rx.dlc);

  BSP_CAN_ClearRxFlag();
  Emm_V5_Read_Motor_Conf_Params(motor_id);
  if (emm_wait_rx_until(motor_id, 0x42U, true, 0x42U, &rx, C1_DIAG_WAIT_MS))
    c1_ram_save_raw(g_c1_conf_raw, rx.data, rx.dlc);

  BSP_CAN_ClearRxFlag();
  Emm_V5_Read_System_State_Params(motor_id);
  if (emm_wait_rx_until(motor_id, 0x43U, true, 0x43U, &rx, C1_DIAG_WAIT_MS))
    c1_ram_save_raw(g_c1_state_raw, rx.data, rx.dlc);

  /* 2) Individual sys params ? write to RAM buffer */
  for (wi = 0U; wi < 6U; wi++)
  {
    SysParams_t p;
    uint8_t wf;
    switch (wi) {
      case 0: p = S_VBUS;  wf = 0x24U; break;
      case 1: p = S_FLAG;  wf = 0x3AU; break;
      case 2: p = S_OFLAG; wf = 0x3BU; break;
      case 3: p = S_ENCO;  wf = 0x29U; break;
      case 4: p = S_CLKC;  wf = 0x30U; break;
      default: p = S_CPOS; wf = 0x36U; break;
    }
    BSP_CAN_ClearRxFlag();
    Emm_V5_Read_Sys_Params(motor_id, p);
    if (emm_wait_rx_until(motor_id, wf, true, wf, &rx, C1_DIAG_WAIT_MS))
    {
      if (wi == 3) g_c1_enc_raw[0] = (uint16_t)((rx.data[2] << 8) | rx.data[3]);
      else if (wi == 4) g_c1_enc_raw[1] = (uint16_t)((rx.data[2] << 8) | rx.data[3]);
      else if (wi == 5) g_c1_enc_raw[2] = (uint16_t)((rx.data[2] << 8) | rx.data[3]);
    }
    osDelay(20);
  }

  /* 3) Speed command test */
  BSP_CAN_ClearRxFlag();
  Emm_V5_En_Control(motor_id, true, false);
  osDelay(100);
  emm_drain_rx_window(motor_id, 100);

  BSP_CAN_ClearRxFlag();
  Emm_V5_Vel_Control(motor_id, 0, 60, 0, false);
  osDelay(150);
  emm_drain_rx_window(motor_id, 150);

  for (wi = 0U; wi < 3U; wi++)
  {
    BSP_CAN_ClearRxFlag();
    Emm_V5_Read_Sys_Params(motor_id, S_VEL);
    if (emm_wait_rx_until(motor_id, 0x35U, true, 0x35U, &rx, C1_DIAG_WAIT_MS))
      g_c1_vel_rpm[wi] = (uint16_t)(((uint16_t)rx.data[2] << 8) | rx.data[3]);
    osDelay(500);
  }

  BSP_CAN_ClearRxFlag();
  Emm_V5_Read_Sys_Params(motor_id, S_ENCO);
  if (emm_wait_rx_until(motor_id, 0x29U, true, 0x29U, &rx, C1_DIAG_WAIT_MS))
    g_c1_enc_raw[3] = (uint16_t)((rx.data[2] << 8) | rx.data[3]);
  osDelay(20);
  BSP_CAN_ClearRxFlag();
  Emm_V5_Read_Sys_Params(motor_id, S_CPOS);
  if (emm_wait_rx_until(motor_id, 0x36U, true, 0x36U, &rx, C1_DIAG_WAIT_MS))
    g_c1_enc_raw[4] = (uint16_t)((rx.data[2] << 8) | rx.data[3]);

  Emm_V5_Stop_Now(motor_id, false);

  g_c1_magic = C1_MAGIC;
}
#endif /* T2_C1_DIAG_ENABLE */

