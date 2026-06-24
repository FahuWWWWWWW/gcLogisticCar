/**
 * @file    chassis_bench.c
 * @brief   T4 ?????????????MMCL/F6 ?????workflow ???
 */

#include "chassis_bench.h"
#include "chassis_drive.h"
#include "bsp_can.h"
#include "bsp_zdt_motor.h"
#include "bsp_imu.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include <string.h>
#include <math.h>

#ifndef T4_CHASSIS_BENCH_SYNC_ON_BOOT
#define T4_CHASSIS_BENCH_SYNC_ON_BOOT 0
#endif
#ifndef T4_CHASSIS_BENCH_SEQ_ON_BOOT
#define T4_CHASSIS_BENCH_SEQ_ON_BOOT 0
#endif
#ifndef T4_CHASSIS_BENCH_PROBE_ON_BOOT
#define T4_CHASSIS_BENCH_PROBE_ON_BOOT 0
#endif
#ifndef T4_CHASSIS_BENCH_SPIN_ON_BOOT
#define T4_CHASSIS_BENCH_SPIN_ON_BOOT 0
#endif
#ifndef T4_CHASSIS_BENCH_IK_ON_BOOT
#define T4_CHASSIS_BENCH_IK_ON_BOOT 0
#endif

#if (T4_CHASSIS_BENCH_SYNC_ON_BOOT != 0) || (T4_CHASSIS_BENCH_SEQ_ON_BOOT != 0) || \
    (T4_CHASSIS_BENCH_PROBE_ON_BOOT != 0) || (T4_CHASSIS_BENCH_SPIN_ON_BOOT != 0) || \
    (T4_CHASSIS_BENCH_IK_ON_BOOT != 0)
volatile uint8_t g_chassis_bench_done = 0U;
#else
volatile uint8_t g_chassis_bench_done = 1U;
#endif

volatile uint8_t g_chassis_bench_seq_pass;
volatile uint16_t g_chassis_bench_seq_peak_rpm;

#define BENCH_RX_WAIT_MS 150U
#define BENCH_CAN_RX_WAIT_MS 120U

#define BENCH_SYNC_RPM 30U
#define BENCH_SYNC_RUN_MS 3500U
#define BENCH_SYNC_READ_MS 400U
#define BENCH_SYNC_RPM_MIN 5U

#define BENCH_SEQ_RPM 30U
#define BENCH_SEQ_DIR 0U
#define BENCH_SEQ_RUN_MS 3000U
#define BENCH_SEQ_READ_MS 500U
#define BENCH_SEQ_RPM_MIN 5U

#define BENCH_SPIN_RPM 25U
#define BENCH_SPIN_RUN_MS 2500U
#define BENCH_SPIN_SAMPLE_MS 350U
#define BENCH_SPIN_RPM_MIN 5U

static uint8_t bench_sys_param_func(SysParams_t param)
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

static bool bench_request_sys_param(uint8_t motor_id, SysParams_t param, BSP_CAN_WireFrame_t *rx_wire)
{
  uint8_t want = bench_sys_param_func(param);
  uint32_t t0;

  if (want == 0U || rx_wire == NULL)
  {
    return false;
  }

  BSP_CAN_ClearRxFlag();
  Emm_V5_Read_Sys_Params(motor_id, param);
  t0 = osKernelGetTickCount();
  for (;;)
  {
    if (BSP_CAN_TakeRxFlag() && BSP_CAN_GetLastRxWire(rx_wire))
    {
      uint8_t mid = (uint8_t)((rx_wire->ext_id >> 8) & 0xFFU);

      if (mid == motor_id && rx_wire->data[0] == want && rx_wire->dlc >= 3U)
      {
        return true;
      }
    }
    if ((osKernelGetTickCount() - t0) >= pdMS_TO_TICKS(BENCH_CAN_RX_WAIT_MS))
    {
      return false;
    }
    osDelay(1);
  }
}

static bool bench_wait_vel_rx(uint8_t motor_id, uint16_t *rpm_out, uint8_t *dir_out)
{
  BSP_CAN_WireFrame_t rx;
  uint32_t t0 = osKernelGetTickCount();

  if (rpm_out == NULL || dir_out == NULL)
  {
    return false;
  }

  for (;;)
  {
    if (BSP_CAN_TakeRxFlag() && BSP_CAN_GetLastRxWire(&rx))
    {
      uint8_t mid = (uint8_t)((rx.ext_id >> 8) & 0xFFU);

      if (rx.data[0] == 0x35U && rx.dlc >= 4U)
      {
        if (mid == motor_id)
        {
          *dir_out = rx.data[1];
          *rpm_out = (uint16_t)(((uint16_t)rx.data[2] << 8) | rx.data[3]);
          return true;
        }
      }
    }
    if ((osKernelGetTickCount() - t0) >= pdMS_TO_TICKS(BENCH_RX_WAIT_MS))
    {
      return false;
    }
    osDelay(1);
  }
}

static bool bench_read_vel(uint8_t motor_id, uint16_t *rpm_out)
{
  uint8_t dir = 0U;

  BSP_CAN_ClearRxFlag();
  Emm_V5_Read_Sys_Params(motor_id, S_VEL);
  return bench_wait_vel_rx(motor_id, rpm_out, &dir);
}

void Chassis_Bench_RunReadProbe(void)
{
  const uint8_t *ids = Chassis_GetMotorIds();
  uint8_t ok_mask = 0U;

  RTT_LOG_T4("\n[T4] === four-motor probe (0x01-0x04) ===\n");
  RTT_LOG_T2("\n[T2] (T4) === four-motor probe (0x01-0x04) ===\n");
  BSP_CAN_AbortPendingTx();
  BSP_CAN_RefreshMonitor();
  RTT_LOG_T4("[T4] probe preflight lec=%u esr=0x%08lX bus_off=%u\n",
             (unsigned)BSP_CAN_GetLastErrorCode(),
             (unsigned long)g_can_bus_monitor.esr,
             (unsigned)BSP_CAN_IsBusOff());
  osDelay(800);

  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    uint8_t mid = ids[i];
    BSP_CAN_WireFrame_t rx;
    uint16_t vbus_mv = 0U;
    uint8_t flag = 0U;
    uint8_t oflag = 0U;
    uint16_t rpm = 0U;
    uint8_t dir = 0U;
    float pos_deg = 0.0f;
    uint8_t hit = 0U;
    uint32_t pos_raw;

    RTT_LOG_T4("[T4] --- motor 0x%02X ---\n", (unsigned)mid);

    if (bench_request_sys_param(mid, S_VBUS, &rx) && rx.dlc >= 3U && rx.data[0] == 0x24U)
    {
      vbus_mv = (uint16_t)(((uint16_t)rx.data[1] << 8) | rx.data[2]);
      hit |= 0x01U;
      RTT_LOG_T4("[T4]   VBUS=%u mV\n", (unsigned)vbus_mv);
    }
    else
    {
      RTT_LOG_T4("[T4]   VBUS FAIL\n");
    }
    osDelay(40);

    if (bench_request_sys_param(mid, S_FLAG, &rx) && rx.data[0] == 0x3AU)
    {
      flag = rx.data[1];
      hit |= 0x02U;
      RTT_LOG_T4("[T4]   FLAG=0x%02X ens=%u stall=%u\n",
                 (unsigned)flag,
                 (unsigned)(flag & 0x01U),
                 (unsigned)((flag >> 3) & 0x01U));
    }
    else
    {
      RTT_LOG_T4("[T4]   FLAG FAIL\n");
    }
    osDelay(40);

    if (bench_request_sys_param(mid, S_OFLAG, &rx) && rx.data[0] == 0x3BU)
    {
      oflag = rx.data[1];
      hit |= 0x04U;
      RTT_LOG_T4("[T4]   OFLAG=0x%02X\n", (unsigned)oflag);
    }
    else
    {
      RTT_LOG_T4("[T4]   OFLAG FAIL\n");
    }
    osDelay(40);

    if (bench_request_sys_param(mid, S_VEL, &rx) && rx.dlc >= 4U && rx.data[0] == 0x35U)
    {
      dir = rx.data[1];
      rpm = (uint16_t)(((uint16_t)rx.data[2] << 8) | rx.data[3]);
      hit |= 0x08U;
      RTT_LOG_T4("[T4]   VEL dir=%u rpm=%u\n", (unsigned)dir, (unsigned)rpm);
    }
    else
    {
      RTT_LOG_T4("[T4]   VEL FAIL\n");
    }
    osDelay(40);

    if (bench_request_sys_param(mid, S_CPOS, &rx) && rx.data[0] == 0x36U && rx.dlc >= 6U)
    {
      pos_raw = ((uint32_t)rx.data[2] << 24) | ((uint32_t)rx.data[3] << 16) |
                ((uint32_t)rx.data[4] << 8) | (uint32_t)rx.data[5];
      pos_deg = (float)pos_raw * 360.0f / 65536.0f;
      if (rx.data[1] != 0U)
      {
        pos_deg = -pos_deg;
      }
      hit |= 0x10U;
    }
    else
    {
      RTT_LOG_T4("[T4]   CPOS FAIL\n");
    }
    osDelay(40);

    if (hit == 0x1FU)
    {
      ok_mask |= (uint8_t)(1U << i);
    }

    RTT_LOG_T4("[T4] motor 0x%02X hit=0x%02X (%s)\n",
               (unsigned)mid,
               (unsigned)hit,
               (hit == 0x1FU) ? "OK" : "PARTIAL");
  }

  {
    BSP_CAN_Stats_t stats;
    BSP_CAN_GetStats(&stats);
    RTT_LOG_T4("[T4] === probe SUMMARY ok_mask=0x%02X tx=%lu fail=%lu lec=%u ===\n",
               (unsigned)ok_mask,
               (unsigned long)stats.tx_ok,
               (unsigned long)stats.tx_fail,
               (unsigned)BSP_CAN_GetLastErrorCode());
    RTT_LOG_T2("[T2] probe SUMMARY ok_mask=0x%02X lec=%u\n",
               (unsigned)ok_mask,
               (unsigned)BSP_CAN_GetLastErrorCode());
  }
}

static bool bench_run_one_sequential(uint8_t motor_id)
{
  uint32_t run_start;
  uint32_t next_read;
  uint16_t peak_rpm = 0U;
  bool saw_motion = false;
  float pos_deg = 0.0f;

  RTT_LOG_T4("[T4] bench seq: En + Vel %u RPM %us motor=0x%02X\n",
             (unsigned)BENCH_SEQ_RPM,
             (unsigned)(BENCH_SEQ_RUN_MS / 1000U),
             (unsigned)motor_id);

  Emm_V5_En_Control(motor_id, true, false);
  osDelay(300);
  Chassis_DriveOne(motor_id, BENCH_SEQ_DIR, BENCH_SEQ_RPM, CHASSIS_DEFAULT_ACC);

  run_start = osKernelGetTickCount();
  next_read = run_start;
  while ((osKernelGetTickCount() - run_start) < pdMS_TO_TICKS(BENCH_SEQ_RUN_MS))
  {
    uint32_t now = osKernelGetTickCount();
    uint16_t rpm = 0U;

    if ((now - next_read) >= pdMS_TO_TICKS(BENCH_SEQ_READ_MS))
    {
      next_read = now;
      if (bench_read_vel(motor_id, &rpm))
      {
        if (rpm > peak_rpm)
        {
          peak_rpm = rpm;
        }
        if (rpm >= BENCH_SEQ_RPM_MIN)
        {
          saw_motion = true;
        }
      }
    }
    osDelay(10);
  }

  Chassis_StopOne(motor_id);
  Emm_V5_En_Control(motor_id, false, false);
  osDelay(100);

  {
    BSP_CAN_WireFrame_t rx;
    if (bench_request_sys_param(motor_id, S_CPOS, &rx) && rx.dlc >= 6U)
    {
      uint32_t pos_raw = ((uint32_t)rx.data[2] << 24) | ((uint32_t)rx.data[3] << 16) |
                         ((uint32_t)rx.data[4] << 8) | (uint32_t)rx.data[5];
      pos_deg = (float)pos_raw * 360.0f / 65536.0f;
      if (rx.data[1] != 0U)
      {
        pos_deg = -pos_deg;
      }
    }
  }

  g_chassis_bench_seq_peak_rpm = peak_rpm;
  return saw_motion;
}

#if (T4_CHASSIS_BENCH_SPIN_ON_BOOT != 0)
bool Chassis_Bench_RunSpinSmoke(void)
{
  const uint8_t *ids = Chassis_GetMotorIds();
  uint16_t peak_rpm[CHASSIS_MOTOR_COUNT];
  uint16_t sample_rpm[CHASSIS_MOTOR_COUNT];
  uint8_t pass_mask = 0U;
  uint8_t saw_rpm = 0U;
  uint32_t run_start;
  uint32_t next_sample;

  memset(peak_rpm, 0, sizeof(peak_rpm));

  RTT_LOG_T4("[T4] === four-wheel spin (F6 sync) ===\n");
  RTT_LOG_T2("[T2] === four-wheel spin (F6 sync) ===\n");
  BSP_CAN_AbortPendingTx();
  osDelay(300);

  Chassis_SetEnableAll(true);
  osDelay(300);
  Chassis_DriveSyncSameRpm(BENCH_SPIN_RPM, 0U);
  RTT_LOG_T4("[T4] spin F6 Vel %u RPM x4 + SyncTrig\n", (unsigned)BENCH_SPIN_RPM);
  RTT_LOG_T2("[T2] spin start target_rpm=%u\n", (unsigned)BENCH_SPIN_RPM);

  run_start = osKernelGetTickCount();
  next_sample = run_start;
  while ((osKernelGetTickCount() - run_start) < pdMS_TO_TICKS(BENCH_SPIN_RUN_MS))
  {
    uint32_t now = osKernelGetTickCount();

    if ((now - next_sample) >= pdMS_TO_TICKS(BENCH_SPIN_SAMPLE_MS))
    {
      next_sample = now;
      for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
      {
        uint16_t rpm = 0U;

        sample_rpm[i] = 0U;
        if (bench_read_vel(ids[i], &rpm))
        {
          sample_rpm[i] = rpm;
          if (rpm > 0U)
          {
            saw_rpm = 1U;
          }
          if (rpm > peak_rpm[i])
          {
            peak_rpm[i] = rpm;
          }
        }
      }
      RTT_LOG_T2("[T2] spin sample rpm FL=%u FR=%u RL=%u RR=%u\n",
                 (unsigned)sample_rpm[0],
                 (unsigned)sample_rpm[1],
                 (unsigned)sample_rpm[2],
                 (unsigned)sample_rpm[3]);
      RTT_LOG_T4("[T4] spin sample rpm 0x%02X=%u 0x%02X=%u 0x%02X=%u 0x%02X=%u\n",
                 (unsigned)ids[0], (unsigned)sample_rpm[0],
                 (unsigned)ids[1], (unsigned)sample_rpm[1],
                 (unsigned)ids[2], (unsigned)sample_rpm[2],
                 (unsigned)ids[3], (unsigned)sample_rpm[3]);
    }
    osDelay(5);
  }

  Chassis_EStop();
  osDelay(200);

  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    if (peak_rpm[i] >= BENCH_SPIN_RPM_MIN)
    {
      pass_mask |= (uint8_t)(1U << i);
    }
  }

  g_chassis_bench_seq_pass = (pass_mask == 0x0FU) ? 1U : 0U;
  g_chassis_bench_seq_peak_rpm = peak_rpm[0];

  RTT_LOG_T2("[T2] spin saw_rpm>0=%u\n", (unsigned)saw_rpm);
  RTT_LOG_T2("[T2] spin SUMMARY pass_mask=0x%02X peak FL=%u FR=%u RL=%u RR=%u %s\n",
             (unsigned)pass_mask,
             (unsigned)peak_rpm[0],
             (unsigned)peak_rpm[1],
             (unsigned)peak_rpm[2],
             (unsigned)peak_rpm[3],
             (pass_mask == 0x0FU) ? "PASS" : "FAIL");
  RTT_LOG_T4("[T4] spin SUMMARY pass_mask=0x%02X %s\n",
             (unsigned)pass_mask,
             (pass_mask == 0x0FU) ? "PASS" : "FAIL");

  return (pass_mask == 0x0FU);
}
#endif

bool Chassis_Bench_RunSequentialDriveTest(void)
{
  const uint8_t *ids = Chassis_GetMotorIds();
  uint8_t pass_mask = 0U;

  RTT_LOG_T4("[T4] === four-motor drive selftest (sequential) ===\n");
  RTT_LOG_T2("[T2] === four-motor drive selftest (sequential) ===\n");
  osDelay(500);

  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    if (bench_run_one_sequential(ids[i]))
    {
      pass_mask |= (uint8_t)(1U << i);
    }
    osDelay(800);
  }

  g_chassis_bench_seq_pass = (pass_mask == 0x0FU) ? 1U : 0U;
  RTT_LOG_T4("[T4] bench seq summary pass_mask=0x%02X\n", (unsigned)pass_mask);
  RTT_LOG_T4("[T4] bench seq %s\n", g_chassis_bench_seq_pass ? "PASS" : "FAIL");
  RTT_LOG_T2("[T2] bench seq %s pass_mask=0x%02X\n",
             g_chassis_bench_seq_pass ? "PASS" : "FAIL",
             (unsigned)pass_mask);
  return (g_chassis_bench_seq_pass != 0U);
}

bool Chassis_Bench_RunSyncDriveTest(void)
{
  const uint8_t *ids = Chassis_GetMotorIds();
  uint8_t pass_mask = 0U;
  uint16_t peak_rpm[CHASSIS_MOTOR_COUNT];
  uint32_t run_start;
  uint32_t next_read;

  memset(peak_rpm, 0, sizeof(peak_rpm));

  RTT_LOG_T4("\n[T4] === four-motor MMCL sync drive test ===\n");
  RTT_LOG_T2("\n[T2] === four-motor MMCL sync drive test ===\n");
  BSP_CAN_AbortPendingTx();
  BSP_CAN_RefreshMonitor();
  RTT_LOG_T4("[T4] preflight lec=%u tx_fail=%lu\n",
             (unsigned)BSP_CAN_GetLastErrorCode(),
             (unsigned long)g_can_bus_monitor.tx_fail);
  osDelay(500);

  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    Emm_V5_MMCL_En_Control(ids[i], true, false);
  }
  Emm_V5_Multi_Motor_Cmd(0x00U);
  osDelay(400);

  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    Emm_V5_MMCL_Vel_Control(ids[i], 0U, BENCH_SYNC_RPM, CHASSIS_DEFAULT_ACC, true);
  }
  Emm_V5_MMCL_Synchronous_motion(0x00U);
  Emm_V5_Multi_Motor_Cmd(0x00U);
  RTT_LOG_T4("[T4] MMCL Vel %u RPM x4 + SyncTrig (0xAA)\n", (unsigned)BENCH_SYNC_RPM);

  run_start = osKernelGetTickCount();
  next_read = run_start;
  while ((osKernelGetTickCount() - run_start) < pdMS_TO_TICKS(BENCH_SYNC_RUN_MS))
  {
    uint32_t now = osKernelGetTickCount();

    if ((now - next_read) >= pdMS_TO_TICKS(BENCH_SYNC_READ_MS))
    {
      next_read = now;
      for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
      {
        uint16_t rpm = 0U;

        if (bench_read_vel(ids[i], &rpm) && rpm > peak_rpm[i])
        {
          peak_rpm[i] = rpm;
        }
      }
    }
    osDelay(5);
  }

  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    Emm_V5_MMCL_Vel_Control(ids[i], 0U, 0U, CHASSIS_DEFAULT_ACC, false);
  }
  Emm_V5_Multi_Motor_Cmd(0x00U);
  osDelay(200);
  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    Emm_V5_MMCL_Stop_Now(ids[i], false);
  }
  Emm_V5_Multi_Motor_Cmd(0x00U);
  osDelay(300);
  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    Emm_V5_MMCL_En_Control(ids[i], false, false);
  }
  Emm_V5_Multi_Motor_Cmd(0x00U);
  osDelay(200);

  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    bool ok = (peak_rpm[i] >= BENCH_SYNC_RPM_MIN);
    if (ok)
    {
      pass_mask |= (uint8_t)(1U << i);
    }
    RTT_LOG_T4("[T4] motor 0x%02X peak_rpm=%u %s\n",
               (unsigned)ids[i],
               (unsigned)peak_rpm[i],
               ok ? "OK" : "FAIL");
  }

  {
    BSP_CAN_Stats_t st;
    BSP_CAN_GetStats(&st);
    RTT_LOG_T4("[T4] MMCL test SUMMARY pass_mask=0x%02X tx=%lu fail=%lu lec=%u %s\n",
               (unsigned)pass_mask,
               (unsigned long)st.tx_ok,
               (unsigned long)st.tx_fail,
               (unsigned)BSP_CAN_GetLastErrorCode(),
               (pass_mask == 0x0FU) ? "PASS" : "FAIL");
  }

  if (pass_mask != 0x0FU)
  {
    RTT_LOG_T4("[T4] MMCL fail, retry F6 cache + Synchronous_motion(0x00)\n");
    memset(peak_rpm, 0, sizeof(peak_rpm));
    Chassis_SetEnableAll(true);
    osDelay(300);
    Chassis_DriveSyncSameRpm(BENCH_SYNC_RPM, 0U);
    osDelay(100);

    run_start = osKernelGetTickCount();
    next_read = run_start;
    while ((osKernelGetTickCount() - run_start) < pdMS_TO_TICKS(BENCH_SYNC_RUN_MS))
    {
      uint32_t now = osKernelGetTickCount();
      if ((now - next_read) >= pdMS_TO_TICKS(BENCH_SYNC_READ_MS))
      {
        next_read = now;
        for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
        {
          uint16_t rpm = 0U;
          if (bench_read_vel(ids[i], &rpm) && rpm > peak_rpm[i])
          {
            peak_rpm[i] = rpm;
          }
        }
      }
      osDelay(5);
    }

    Chassis_EStop();

    pass_mask = 0U;
    for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
    {
      if (peak_rpm[i] >= BENCH_SYNC_RPM_MIN)
      {
        pass_mask |= (uint8_t)(1U << i);
      }
      RTT_LOG_T4("[T4] fallback motor 0x%02X peak_rpm=%u\n",
                 (unsigned)ids[i],
                 (unsigned)peak_rpm[i]);
    }
    RTT_LOG_T4("[T4] fallback SUMMARY pass_mask=0x%02X %s\n",
               (unsigned)pass_mask,
               (pass_mask == 0x0FU) ? "PASS" : "FAIL");
    RTT_LOG_T2("[T2] fallback SUMMARY pass_mask=0x%02X %s\n",
               (unsigned)pass_mask,
               (pass_mask == 0x0FU) ? "PASS" : "FAIL");
  }

  return (pass_mask == 0x0FU);
}

static double bench_get_yaw(void)
{
  IMU_Data_t imu;
  if (BSP_IMU_GetData(&imu) && imu.valid)
  {
    return (double)imu.yaw_deg_cont;
  }
  return -999.0;
}

/* ??? yaw ?????RPM/deg */
#ifndef IK_YAW_KP
#define IK_YAW_KP 4.0f
#endif
#ifndef IK_YAW_WMAX
#define IK_YAW_WMAX 30.0f
#endif

/* ??? yaw ???deg/s per RPM ??????? P ??????? */
#ifndef IK_ROT_SCALE
#define IK_ROT_SCALE 0.70f
#endif
#ifndef IK_ROT_KP
#define IK_ROT_KP 3.0f
#endif
#ifndef IK_ROT_WMAX
#define IK_ROT_WMAX 90.0f
#endif
#ifndef IK_ROT_BRAKE_MS
#define IK_ROT_BRAKE_MS 400U
#endif
#ifndef IK_ROT_RAMP_DEG
#define IK_ROT_RAMP_DEG 140.0f
#endif
#ifndef IK_ROT_ACC
#define IK_ROT_ACC 120U
#endif

static float bench_yaw_error(double target, double current)
{
  double err = target - current;
  while (err > 180.0)
  {
    err -= 360.0;
  }
  while (err < -180.0)
  {
    err += 360.0;
  }
  return (float)err;
}

static void bench_run_ik_step(const char *label, float vx, float vy, float wz, uint32_t duration_ms)
{
  double yaw_before = bench_get_yaw();

  /* ???????????????? yaw ?? */
  if (fabs(wz) < 0.1f && fabs(vx) + fabs(vy) > 0.1f)
  {
    double target_yaw = yaw_before;
    uint32_t step_tick = osKernelGetTickCount();
    uint32_t elapsed;
    uint32_t log_div = 0U;
    for (;;)
    {
      double yaw_now = bench_get_yaw();
      float err = bench_yaw_error(target_yaw, yaw_now);
      /* ?? wz>0 ? IMU yaw ???CCW????????? */
      float wz_corr = -IK_YAW_KP * err;
      if (wz_corr > IK_YAW_WMAX)
      {
        wz_corr = IK_YAW_WMAX;
      }
      else if (wz_corr < -IK_YAW_WMAX)
      {
        wz_corr = -IK_YAW_WMAX;
      }
      Chassis_SetVelocityRpm(vx, vy, wz_corr);

      osDelay(20);
      elapsed = osKernelGetTickCount() - step_tick;
      if (elapsed >= duration_ms)
      {
        break;
      }
    }
  }
  else
  {
    if (fabs(wz) > 0.1f)
    {
      /* ???????? yaw ??????????? */
      double sign = (wz > 0.0f) ? 1.0 : -1.0;
      double target_final = yaw_before + sign * fabs((double)wz) * ((double)duration_ms / 1000.0) * (double)IK_ROT_SCALE;
      uint32_t step_tick = osKernelGetTickCount();
      uint32_t elapsed;
      uint32_t log_div = 0U;
      for (;;)
      {
        elapsed = osKernelGetTickCount() - step_tick;
        if (elapsed >= duration_ms)
        {
          break;
        }

        double yaw_now = bench_get_yaw();
        float wz_cmd;

        if (elapsed + IK_ROT_BRAKE_MS >= duration_ms)
        {
          /* ???????????????? */
          float brake_rpm = fabs(wz) * 0.5f;
          if (brake_rpm > 60.0f)
          {
            brake_rpm = 60.0f;
          }
          wz_cmd = -(float)sign * brake_rpm;
        }
        else
        {
          /* ???????????????????????
             wz>0 ??? yaw ???????????
             ??????????????? ?180? ?????? */
          float remaining = (float)(target_final - yaw_now);
          float ramp = fabsf(remaining) / IK_ROT_RAMP_DEG;
          if (ramp > 1.0f)
          {
            ramp = 1.0f;
          }
          wz_cmd = -IK_ROT_WMAX * ramp * ((remaining >= 0.0f) ? 1.0f : -1.0f);
        }

        Chassis_SetVelocityExRpm(vx, vy, wz_cmd, IK_ROT_ACC);

        osDelay(20);
      }

      /* ????????????????????????????? */
      for (uint32_t i = 0U; i < 100U; i++)
      {
        float gz = BSP_IMU_GetGyroZ();
        if (fabsf(gz) < 5.0f)
        {
          break;
        }
        float brake_wz = gz * 1.5f;
        if (brake_wz > 60.0f)
        {
          brake_wz = 60.0f;
        }
        else if (brake_wz < -60.0f)
        {
          brake_wz = -60.0f;
        }
        Chassis_SetVelocityExRpm(0.0f, 0.0f, brake_wz, IK_ROT_ACC);
        osDelay(20);
      }
      Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
    }
    else
    {
      Chassis_SetVelocityRpm(vx, vy, wz);
      osDelay(duration_ms);
    }
  }

  double yaw_after = bench_get_yaw();
}

static bool Chassis_Bench_RunIkSequence(void)
{
  RTT_LOG_T4("[T4] ======== IK Sequence Start ========\n");

  RTT_LOG_T4("[T4] Wait IMU...\n");
  if (!BSP_IMU_IsLinkOk())
  {
    uint32_t imu_wait = osKernelGetTickCount();
    while (!BSP_IMU_IsLinkOk() && (osKernelGetTickCount() - imu_wait) < pdMS_TO_TICKS(5000U))
    {
      osDelay(100);
    }
  }

  RTT_LOG_T4("[T4] Setup: enable all motors\n");
  Chassis_SetEnableAll(true);
  osDelay(500);

  const uint32_t STEP_MS = 3000U;
  const uint32_t ROT_STEP_MS = 4000U;
  const uint32_t PAUSE_MS = 1000U;
  const float IK_RPM = 120.0f;
  const float ROT_RPM = 90.0f;

  /* Forward / Backward */
  bench_run_ik_step("FWD",  IK_RPM,      0.0f, 0.0f, STEP_MS);
  bench_run_ik_step("STOP", 0.0f,        0.0f, 0.0f, PAUSE_MS);
  bench_run_ik_step("BWD", -IK_RPM,      0.0f, 0.0f, STEP_MS);
  bench_run_ik_step("STOP", 0.0f,        0.0f, 0.0f, PAUSE_MS);

  /* Strafe Left / Right */
  bench_run_ik_step("STF_L", 0.0f,       IK_RPM, 0.0f, STEP_MS);
  bench_run_ik_step("STOP",  0.0f,        0.0f, 0.0f, PAUSE_MS);
  bench_run_ik_step("STF_R", 0.0f,      -IK_RPM, 0.0f, STEP_MS);
  bench_run_ik_step("STOP",  0.0f,        0.0f, 0.0f, PAUSE_MS);

  /* Rotate CW / CCW */
  bench_run_ik_step("ROT_CW",  0.0f,      0.0f,  ROT_RPM, ROT_STEP_MS);
  bench_run_ik_step("STOP",    0.0f,      0.0f,  0.0f,    PAUSE_MS);
  bench_run_ik_step("ROT_CCW", 0.0f,      0.0f, -ROT_RPM, ROT_STEP_MS);
  bench_run_ik_step("STOP",    0.0f,      0.0f,  0.0f,    PAUSE_MS);

  RTT_LOG_T4("[T4] ======== IK Sequence Complete ========\n");
  return true;
}

void Chassis_Bench_RunBoot(void)
{
#if (T4_CHASSIS_BENCH_PROBE_ON_BOOT != 0) || (T4_CHASSIS_BENCH_SEQ_ON_BOOT != 0) || \
    (T4_CHASSIS_BENCH_SYNC_ON_BOOT != 0) || (T4_CHASSIS_BENCH_SPIN_ON_BOOT != 0) || \
    (T4_CHASSIS_BENCH_IK_ON_BOOT != 0)
  g_chassis_bench_done = 0U;
#endif

#if (T4_CHASSIS_BENCH_PROBE_ON_BOOT != 0)
  Chassis_Bench_RunReadProbe();
#elif (T4_CHASSIS_BENCH_SEQ_ON_BOOT != 0)
  (void)Chassis_Bench_RunSequentialDriveTest();
#elif (T4_CHASSIS_BENCH_SYNC_ON_BOOT != 0)
  (void)Chassis_Bench_RunSyncDriveTest();
#elif (T4_CHASSIS_BENCH_SPIN_ON_BOOT != 0)
  (void)Chassis_Bench_RunSpinSmoke();
#elif (T4_CHASSIS_BENCH_IK_ON_BOOT != 0)
  (void)Chassis_Bench_RunIkSequence();
#endif

  g_chassis_bench_done = 1U;
  RTT_LOG_T4("[T4] chassis bench done\n");
}

