/**
 * @file    T3_Odometry.c
 * @brief   100Hz 里程计：BSP IMU 航向 + 轮速 FK（轮速待 T2 接入）
 */

#include "T3_Odometry.h"
#include "T2_Encoder_Rx.h"
#include "bsp_imu.h"
#include "chassis_odom.h"
#include "odom_state.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"

/* 实测几何 C1（2026-05-31）：R=77/2，轴距 241 mm，轮距 258 mm */
#ifndef ODOM_WHEEL_R_M
#define ODOM_WHEEL_R_M (38.5f / 1000.0f)
#endif
#ifndef ODOM_L_HALF_M
#define ODOM_L_HALF_M (120.5f / 1000.0f)
#endif
#ifndef ODOM_W_HALF_M
#define ODOM_W_HALF_M (129.0f / 1000.0f)
#endif
/* C5 尺量：前进 302cm/左移 315cm（目标 100cm），里程计约 1m → 轮速积分×此系数 */
#ifndef ODOM_TRACK_SCALE
#define ODOM_TRACK_SCALE 1.0f
#endif

#define T3_ODOM_HZ 100U
#define T3_LOG_INTERVAL_MS 500U

void T3_Odometry_Task(void *argument)
{
  (void)argument;

  ChassisOdom_t odom;
  TickType_t last_wake = xTaskGetTickCount();
  uint32_t log_tick = (uint32_t)last_wake;
  uint32_t imu_ok = 0U;
  uint32_t imu_miss = 0U;

  OdomState_Init();
  ChassisOdom_Init(&odom, ODOM_L_HALF_M, ODOM_W_HALF_M, ODOM_WHEEL_R_M);
  ChassisOdom_SetDt(&odom, 1.0f / (float)T3_ODOM_HZ);

  RTT_LOG_T3("[T3] Odometry %.0f Hz (IMU + T2 wheels) geom R=%.1fmm L=%.0f W=%.0f track_scale=%.3f\n",
             (double)T3_ODOM_HZ,
             (double)(ODOM_WHEEL_R_M * 1000.0f),
             (double)(ODOM_L_HALF_M * 2000.0f),
             (double)(ODOM_W_HALF_M * 2000.0f),
             (double)ODOM_TRACK_SCALE);

  osDelay(300);

  for (;;)
  {
    IMU_Data_t imu;
    OdomState_t snap;
    float v_wheel[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    if (T2_GetWheelSpeedMps(v_wheel))
    {
      for (uint8_t wi = 0U; wi < 4U; wi++)
      {
        v_wheel[wi] *= ODOM_TRACK_SCALE;
      }
    }

    if (OdomState_ConsumeResetPending() != 0U)
    {
      ChassisOdom_ResetPose(&odom, 0.0f, 0.0f, 0.0f);
      RTT_LOG_T3("[T3] odom pose reset to (0,0,0)\n");
    }

    if (BSP_IMU_GetPose(&imu))
    {
      imu_ok++;
      ChassisOdom_UpdateImu(&odom, imu.yaw_deg_cont, imu.gyro_z_dps);
      ChassisOdom_UpdateWheels(&odom, v_wheel);
      ChassisOdom_Step(&odom);

      snap.x_m = odom.x_m;
      snap.y_m = odom.y_m;
      snap.theta_rad = odom.theta_rad;
      snap.yaw_deg = imu.yaw_deg;
      snap.gyro_z_dps = imu.gyro_z_dps;
      snap.timestamp_ms = imu.timestamp_ms;
      snap.valid = true;
      OdomState_Update(&snap);
    }
    else
    {
      imu_miss++;
    }

    {
      uint32_t now = osKernelGetTickCount();
      if ((now - log_tick) >= pdMS_TO_TICKS(T3_LOG_INTERVAL_MS))
      {
        log_tick = now;
        RTT_LOG_T3("[T3] x=%.3f y=%.3f θ=%.2f° | vx=%.3f vy=%.3f gz=%.3f | slip=%lu fault=%u | ok=%lu miss=%lu\n",
                   (double)odom.x_m,
                   (double)odom.y_m,
                   (double)(odom.theta_rad * 180.0f / 3.14159265f),
                   (double)odom.vx_b,
                   (double)odom.vy_b,
                   (double)imu.gyro_z_dps,
                   (unsigned long)odom.slip_counter,
                   (unsigned)odom.fault_flag,
                   (unsigned long)imu_ok,
                   (unsigned long)imu_miss);
      }
    }

    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(1000U / T3_ODOM_HZ));
  }
}
