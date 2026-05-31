/**
 * @file    chassis_calib_c4.c
 * @brief   C4 eps_v 标定：分档 RPM 直行 + 横移（Chassis_SetVelocity 单位为 RPM）
 */

#include "chassis_calib_c4.h"
#include "chassis_drive.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

#ifndef T4_CALIB_C4_LEG_MS
#define T4_CALIB_C4_LEG_MS 5000U
#endif
#ifndef T4_CALIB_C4_PAUSE_MS
#define T4_CALIB_C4_PAUSE_MS 800U
#endif

static const float k_calib_rpm[] = { 28.0f, 50.0f, 80.0f, 100.0f };
#define CALIB_RPM_COUNT ((uint8_t)(sizeof(k_calib_rpm) / sizeof(k_calib_rpm[0])))

static void calib_delay_ms(uint32_t ms)
{
  osDelay(ms);
}

static void calib_run_axis(const char *name, float vx, float vy, float rpm_mag)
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
             (unsigned)CALIB_RPM_COUNT, (unsigned)T4_CALIB_C4_LEG_MS);

  Chassis_SetEnableAll(true);
  calib_delay_ms(300);

  for (uint8_t i = 0U; i < CALIB_RPM_COUNT; i++)
  {
    float rpm = k_calib_rpm[i];
    calib_run_axis("fwd", rpm, 0.0f, rpm);
    calib_run_axis("left", 0.0f, rpm, rpm);
  }

  Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
  RTT_LOG_T4("[T4] calib C4 done — grep [T3] max |vx|/|vy| for eps_v\n");
}
