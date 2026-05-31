/**
 * @file    chassis_square_path.c
 * @brief   小场地方形路径：定时直行 + HWT101 航向闭环转弯（总时长约 10s）
 */

#include "chassis_square_path.h"
#include "chassis_drive.h"
#include "pid_controller.h"
#include "bsp_imu.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include <math.h>

#ifndef T4_SQUARE_LEG_RPM
#define T4_SQUARE_LEG_RPM 28.0f
#endif
#ifndef T4_SQUARE_TURN_WZ_RPM
#define T4_SQUARE_TURN_WZ_RPM 42.0f
#endif
#ifndef T4_SQUARE_LEG_MS
#define T4_SQUARE_LEG_MS 1800U
#endif
#ifndef T4_SQUARE_TURN_MAX_MS
#define T4_SQUARE_TURN_MAX_MS 1600U
#endif
#ifndef T4_SQUARE_YAW_TOL_DEG
#define T4_SQUARE_YAW_TOL_DEG 2.0f
#endif
#ifndef T4_SQUARE_TURN_FINE_DEG
#define T4_SQUARE_TURN_FINE_DEG 10.0f
#endif
#ifndef T4_SQUARE_TURN_FINE_WZ_MIN
#define T4_SQUARE_TURN_FINE_WZ_MIN 14.0f
#endif
#ifndef T4_SQUARE_PAUSE_MS
#define T4_SQUARE_PAUSE_MS 120U
#endif
#ifndef T4_CHASSIS_WZ_SIGN
#define T4_CHASSIS_WZ_SIGN 1.0f
#endif

#define SQUARE_CTRL_HZ 100U
#define SQUARE_CTRL_DT_S (1.0f / (float)SQUARE_CTRL_HZ)

#define SQUARE_YAW_KP 3.5f
#define SQUARE_YAW_KI 0.015f
#define SQUARE_YAW_KD 0.08f
#define SQUARE_YAW_I_MAX 20.0f
#define SQUARE_YAW_OUT_MAX 35.0f
#define SQUARE_LEG_WZ_DEADBAND_DEG 0.8f

static float square_normalize_angle(float angle)
{
  while (angle > 180.0f)
  {
    angle -= 360.0f;
  }
  while (angle < -180.0f)
  {
    angle += 360.0f;
  }
  return angle;
}

static bool square_get_yaw(float *yaw_out)
{
  IMU_Data_t imu;

  if (!BSP_IMU_GetData(&imu) || !imu.valid)
  {
    return false;
  }
  *yaw_out = square_normalize_angle(imu.yaw_deg_cont);
  return true;
}

static void square_delay_ms(uint32_t ms)
{
  osDelay(ms);
}

static void square_pid_seed(PID_Controller_t *pid, float target_yaw, float yaw_now)
{
  float err = square_normalize_angle(target_yaw - yaw_now);
  pid->prev_error = err;
  pid->integral = 0.0f;
}

static float square_turn_wz_rpm(float err_deg)
{
  float aerr = fabsf(err_deg);

  if (aerr <= T4_SQUARE_YAW_TOL_DEG)
  {
    return 0.0f;
  }
  if (aerr > T4_SQUARE_TURN_FINE_DEG)
  {
    return (err_deg > 0.0f) ? T4_SQUARE_TURN_WZ_RPM : -T4_SQUARE_TURN_WZ_RPM;
  }

  {
    float wz = T4_SQUARE_TURN_WZ_RPM * (aerr / T4_SQUARE_TURN_FINE_DEG);
    if (wz < T4_SQUARE_TURN_FINE_WZ_MIN)
    {
      wz = T4_SQUARE_TURN_FINE_WZ_MIN;
    }
    return (err_deg > 0.0f) ? wz : -wz;
  }
}

static void square_run_leg(uint8_t leg_idx, float target_yaw, uint32_t duration_ms)
{
  PID_Controller_t pid;
  float yaw_start = 0.0f;
  float yaw_end = 0.0f;
  uint32_t elapsed_ms = 0U;
  const uint32_t period_ms = 1000U / SQUARE_CTRL_HZ;

  (void)square_get_yaw(&yaw_start);
  PID_Init(&pid, SQUARE_YAW_KP, SQUARE_YAW_KI, SQUARE_YAW_KD,
           SQUARE_YAW_I_MAX, SQUARE_YAW_OUT_MAX);
  PID_SetTarget(&pid, target_yaw);
  square_pid_seed(&pid, target_yaw, yaw_start);

  RTT_LOG_T4("[T4] square leg%u target_yaw=%.1f rpm=%.0f ms=%u yaw_start=%.2f\n",
             (unsigned)leg_idx, (double)target_yaw, (double)T4_SQUARE_LEG_RPM,
             (unsigned)duration_ms, (double)yaw_start);

  while (elapsed_ms < duration_ms)
  {
    float yaw = 0.0f;
    if (square_get_yaw(&yaw))
    {
      float err = square_normalize_angle(target_yaw - yaw);
      float wz = 0.0f;
      if (fabsf(err) > SQUARE_LEG_WZ_DEADBAND_DEG)
      {
        wz = PID_CalculateError(&pid, err, SQUARE_CTRL_DT_S) * T4_CHASSIS_WZ_SIGN;
      }
      Chassis_SetVelocity(T4_SQUARE_LEG_RPM, 0.0f, wz);
    }
    osDelay(period_ms);
    elapsed_ms += period_ms;
  }

  Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
  (void)square_get_yaw(&yaw_end);
  RTT_LOG_T4("[T4] square leg%u done yaw_end=%.2f err=%.2f\n",
             (unsigned)leg_idx, (double)yaw_end,
             (double)square_normalize_angle(target_yaw - yaw_end));
  square_delay_ms(T4_SQUARE_PAUSE_MS);
}

static void square_run_turn(uint8_t turn_idx, float target_yaw, uint32_t max_ms)
{
  uint32_t elapsed_ms = 0U;
  const uint32_t period_ms = 1000U / SQUARE_CTRL_HZ;
  float yaw_start = 0.0f;
  float yaw_end = 0.0f;
  bool settled = false;

  (void)square_get_yaw(&yaw_start);
  RTT_LOG_T4("[T4] square turn%u -> target_yaw=%.1f wz_rpm=%.0f max_ms=%u yaw_start=%.2f\n",
             (unsigned)turn_idx, (double)target_yaw, (double)T4_SQUARE_TURN_WZ_RPM,
             (unsigned)max_ms, (double)yaw_start);

  while (elapsed_ms < max_ms)
  {
    float yaw = 0.0f;
    if (!square_get_yaw(&yaw))
    {
      osDelay(period_ms);
      elapsed_ms += period_ms;
      continue;
    }

    float err = square_normalize_angle(target_yaw - yaw);
    if (fabsf(err) <= T4_SQUARE_YAW_TOL_DEG)
    {
      settled = true;
      Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
      osDelay(period_ms);
      break;
    }

    {
      float wz = square_turn_wz_rpm(err) * T4_CHASSIS_WZ_SIGN;
      Chassis_SetVelocity(0.0f, 0.0f, wz);
    }

    osDelay(period_ms);
    elapsed_ms += period_ms;
  }

  Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
  (void)square_get_yaw(&yaw_end);
  RTT_LOG_T4("[T4] square turn%u done settled=%u yaw_end=%.2f err=%.2f\n",
             (unsigned)turn_idx, settled ? 1U : 0U, (double)yaw_end,
             (double)square_normalize_angle(target_yaw - yaw_end));
  square_delay_ms(T4_SQUARE_PAUSE_MS);
}

void Chassis_SquarePath_Run(void)
{
  static const float k_corner_yaw[4] = { 0.0f, 90.0f, 180.0f, -90.0f };
  const uint32_t total_ms = 4U * (T4_SQUARE_LEG_MS + T4_SQUARE_TURN_MAX_MS);

  RTT_LOG_T4("[T4] square enter (leg=%.0f wz=%.0f)\n",
             (double)T4_SQUARE_LEG_RPM, (double)T4_SQUARE_TURN_WZ_RPM);
  Chassis_SetEnableAll(true);
  osDelay(300);

  RTT_LOG_T4("[T4] square path start leg_rpm=%.0f turn_wz=%.0f leg_ms=%u turn_ms=%u total=%ums\n",
             (double)T4_SQUARE_LEG_RPM, (double)T4_SQUARE_TURN_WZ_RPM,
             (unsigned)T4_SQUARE_LEG_MS, (unsigned)T4_SQUARE_TURN_MAX_MS,
             (unsigned)total_ms);

  for (uint8_t i = 0U; i < 4U; i++)
  {
    square_run_leg(i + 1U, k_corner_yaw[i], T4_SQUARE_LEG_MS);
    square_run_turn(i + 1U, k_corner_yaw[(i + 1U) % 4U], T4_SQUARE_TURN_MAX_MS);
  }

  Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
  RTT_LOG_T4("[T4] square path complete (4 legs + 4 turns)\n");
}
