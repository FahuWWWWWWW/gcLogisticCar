/**
 * @file    chassis_calib.c
 * @brief   T4 标定：C4 eps_v 分档测速、C5 尺量 1 m 方形闭合
 */

#include "chassis_calib.h"
#include "chassis_drive.h"
#include "odom_state.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include <math.h>

static void calib_delay_ms(uint32_t ms)
{
  osDelay(ms);
}

/* ---------- C4 ---------- */

#ifndef T4_CALIB_C4_LEG_MS
#define T4_CALIB_C4_LEG_MS 5000U
#endif
#ifndef T4_CALIB_C4_PAUSE_MS
#define T4_CALIB_C4_PAUSE_MS 800U
#endif

static const float k_calib_c4_rpm[] = { 28.0f, 50.0f, 80.0f, 100.0f };
#define CALIB_C4_RPM_COUNT ((uint8_t)(sizeof(k_calib_c4_rpm) / sizeof(k_calib_c4_rpm[0])))

static void calib_c4_run_axis(const char *name, float vx, float vy, float rpm_mag)
{
  uint32_t elapsed = 0U;
  const uint32_t period_ms = 100U;

  RTT_LOG_T4("[T4] calib C4 %s rpm=%.0f vx=%.0f vy=%.0f ms=%u\n",
             name, (double)rpm_mag, (double)vx, (double)vy,
             (unsigned)T4_CALIB_C4_LEG_MS);

  while (elapsed < T4_CALIB_C4_LEG_MS)
  {
    Chassis_SetVelocity(vx, vy, 0.0f);
    calib_delay_ms(period_ms);
    elapsed += period_ms;
  }

  Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
  calib_delay_ms(T4_CALIB_C4_PAUSE_MS);
}

void Chassis_CalibC4_Run(void)
{
  RTT_LOG_T4("[T4] calib C4 start (rpm sweep x%u, leg_ms=%u)\n",
             (unsigned)CALIB_C4_RPM_COUNT, (unsigned)T4_CALIB_C4_LEG_MS);

  Chassis_SetEnableAll(true);
  calib_delay_ms(300);

  for (uint8_t i = 0U; i < CALIB_C4_RPM_COUNT; i++)
  {
    float rpm = k_calib_c4_rpm[i];
    calib_c4_run_axis("fwd", rpm, 0.0f, rpm);
    calib_c4_run_axis("left", 0.0f, rpm, rpm);
  }

  Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
  RTT_LOG_T4("[T4] calib C4 done — grep [T3] max |vx|/|vy| for eps_v\n");
}

/* ---------- C5 ---------- */

#ifndef T5_EDGE_M
#define T5_EDGE_M 1.0f
#endif
#ifndef T5_LEG_RPM
#define T5_LEG_RPM 50.0f
#endif
#ifndef T5_MPS_PER_RPM
#define T5_MPS_PER_RPM 0.00494f
#endif
#ifndef T5_EDGE_MARGIN_MS
#define T5_EDGE_MARGIN_MS 400U
#endif
#ifndef T5_PAUSE_MS
#define T5_PAUSE_MS 600U
#endif

static uint32_t calib_c5_edge_ms(float rpm)
{
  float v = T5_MPS_PER_RPM * rpm;
  if (v < 0.02f)
  {
    v = 0.02f;
  }
  return (uint32_t)((T5_EDGE_M / v) * 1000.0f) + T5_EDGE_MARGIN_MS;
}

static void calib_c5_run_edge(const char *name, float vx, float vy, uint32_t duration_ms)
{
  uint32_t elapsed = 0U;
  const uint32_t period_ms = 100U;

  RTT_LOG_T4("[T4] calib C5 %s vx=%.0f vy=%.0f ms=%u\n",
             name, (double)vx, (double)vy, (unsigned)duration_ms);

  while (elapsed < duration_ms)
  {
    Chassis_SetVelocity(vx, vy, 0.0f);
    calib_delay_ms(period_ms);
    elapsed += period_ms;
  }

  Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
  calib_delay_ms(T5_PAUSE_MS);
}

static float calib_c5_norm_deg(float deg)
{
  while (deg > 180.0f)
  {
    deg -= 360.0f;
  }
  while (deg < -180.0f)
  {
    deg += 360.0f;
  }
  return deg;
}

static bool calib_c5_read_pose(OdomState_t *st)
{
  for (uint8_t i = 0U; i < 20U; i++)
  {
    if (OdomState_Get(st) && st->valid)
    {
      return true;
    }
    calib_delay_ms(50);
  }
  return false;
}

void Chassis_CalibC5_Run(void)
{
  OdomState_t start = {0};
  OdomState_t end = {0};
  const uint32_t leg_ms = calib_c5_edge_ms(T5_LEG_RPM);
  const float rpm = T5_LEG_RPM;

  RTT_LOG_T4("[T4] calib C5 start edge=%.2fm rpm=%.0f leg_ms=%u (align car to 1st edge)\n",
             (double)T5_EDGE_M, (double)rpm, (unsigned)leg_ms);

  Chassis_SetEnableAll(true);
  calib_delay_ms(300);

  OdomState_RequestReset();
  calib_delay_ms(150);

  if (!calib_c5_read_pose(&start))
  {
    RTT_LOG_T4("[T4] calib C5 WARN: no valid odom at start\n");
  }
  RTT_LOG_T4("[T4] calib C5 pose START x=%.3f y=%.3f yaw=%.2f\n",
             (double)start.x_m, (double)start.y_m, (double)start.yaw_deg);

  {
    OdomState_t leg = {0};
    const struct
    {
      const char *name;
      float vx;
      float vy;
    } plan[4] = {
        {"leg1 +x", rpm, 0.0f},
        {"leg2 +y", 0.0f, rpm},
        {"leg3 -x", -rpm, 0.0f},
        {"leg4 -y", 0.0f, -rpm},
    };
    float px = start.x_m;
    float py = start.y_m;

    for (uint8_t li = 0U; li < 4U; li++)
    {
      calib_c5_run_edge(plan[li].name, plan[li].vx, plan[li].vy, leg_ms);
      if (calib_c5_read_pose(&leg))
      {
        float dx = leg.x_m - px;
        float dy = leg.y_m - py;
        float len = sqrtf(dx * dx + dy * dy);
        RTT_LOG_T4("[T4] calib C5 %s odom_len=%.3fm x=%.3f y=%.3f yaw=%.2f\n",
                   plan[li].name, (double)len, (double)leg.x_m, (double)leg.y_m, (double)leg.yaw_deg);
        px = leg.x_m;
        py = leg.y_m;
      }
      else
      {
        RTT_LOG_T4("[T4] calib C5 %s odom_len=NA\n", plan[li].name);
      }
    }
  }

  Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
  calib_delay_ms(200);

  if (!calib_c5_read_pose(&end))
  {
    RTT_LOG_T4("[T4] calib C5 WARN: no valid odom at end\n");
  }

  {
    float dx = end.x_m - start.x_m;
    float dy = end.y_m - start.y_m;
    float e_xy = sqrtf(dx * dx + dy * dy);
    float d_yaw = calib_c5_norm_deg(end.yaw_deg - start.yaw_deg);

    RTT_LOG_T4("[T4] calib C5 pose END   x=%.3f y=%.3f yaw=%.2f\n",
               (double)end.x_m, (double)end.y_m, (double)end.yaw_deg);
    RTT_LOG_T4("[T4] calib C5 closure e_xy=%.3fm (5cm=%s) e_yaw=%.2f deg (2deg=%s)\n",
               (double)e_xy, (e_xy <= 0.05f) ? "PASS" : "FAIL",
               (double)d_yaw, (fabsf(d_yaw) <= 2.0f) ? "PASS" : "FAIL");
    RTT_LOG_T4("[T4] calib C5 done — measure tape vs start mark for physical closure\n");
  }
}
