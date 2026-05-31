/**
 * @file    T4_Chassis_Ctrl.c
 * @brief   T4 底盘任务：台架上电模式 + 航向 PID（日常 IK 见 chassis_drive）
 */

#include "T4_Chassis_Ctrl.h"
#include "chassis_drive.h"
#include "chassis_bench.h"
#include "chassis_square_path.h"
#include "chassis_calib_c4.h"
#include "chassis_calib_c5.h"
#include "pid_controller.h"
#include "emm_api_test.h"
#include "bsp_imu.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"
#include <math.h>

#ifndef T4_CHASSIS_YAW_ON_BOOT
#define T4_CHASSIS_YAW_ON_BOOT 0
#endif
#ifndef T4_CHASSIS_SQUARE_ON_BOOT
#define T4_CHASSIS_SQUARE_ON_BOOT 0
#endif
#ifndef T4_CHASSIS_CALIB_C4_ON_BOOT
#define T4_CHASSIS_CALIB_C4_ON_BOOT 0
#endif
#ifndef T4_CHASSIS_CALIB_C5_ON_BOOT
#define T4_CHASSIS_CALIB_C5_ON_BOOT 0
#endif
#ifndef T4_CHASSIS_BENCH_SPIN_ON_BOOT
#define T4_CHASSIS_BENCH_SPIN_ON_BOOT 0
#endif
#ifndef T4_CHASSIS_YAW_FORWARD_RPM
#define T4_CHASSIS_YAW_FORWARD_RPM 100.0f
#endif

#define YAW_CONTROL_FREQ_HZ 100U
#define YAW_CONTROL_DT_S (1.0f / (float)YAW_CONTROL_FREQ_HZ)

#define YAW_PID_KP 4.0f
#define YAW_PID_KI 0.02f
#define YAW_PID_KD 0.3f
#define YAW_PID_INTEGRAL_MAX 40.0f
#define YAW_PID_OUTPUT_MAX 80.0f
#ifndef T4_CHASSIS_WZ_SIGN
#define T4_CHASSIS_WZ_SIGN 1.0f
#endif

static volatile bool g_yaw_control_active = false;
static float g_target_forward_speed = 0.0f;
static float g_target_yaw = 0.0f;
static PID_Controller_t g_yaw_pid;

static float normalize_angle(float angle)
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

void Chassis_StartForwardWithYawControl(float target_speed, float target_yaw)
{
  Chassis_SetEnableAll(true);
  osDelay(300);

  RTT_LOG_T4("[T4] Starting yaw control (F3 En x4)\n");

  g_target_forward_speed = target_speed;
  g_target_yaw = normalize_angle(target_yaw);

  PID_Init(&g_yaw_pid, YAW_PID_KP, YAW_PID_KI, YAW_PID_KD,
           YAW_PID_INTEGRAL_MAX, YAW_PID_OUTPUT_MAX);
  PID_SetTarget(&g_yaw_pid, g_target_yaw);

  g_yaw_control_active = true;

  RTT_LOG_T4("[T4] Yaw control started: speed=%.1f target_yaw=%.1f\n",
             (double)target_speed, (double)target_yaw);
}

void Chassis_StopYawControl(void)
{
  g_yaw_control_active = false;
  Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
  RTT_LOG_T4("[T4] Yaw control stopped\n");
}

bool Chassis_IsYawControlActive(void)
{
  return g_yaw_control_active;
}

void T4_Chassis_Ctrl_Task(void *argument)
{
  (void)argument;
  RTT_LOG_T4("[T4] Chassis task start\n");

#if (T2_EMM_API_TEST_ON_BOOT != 0)
  osDelay(1500);
  while (g_emm_api_t2_read_done == 0U)
  {
    osDelay(20);
  }
  RTT_LOG_T4("[emm-api][T2] read done (waited) vbus=%u vel=%u pos=%.2f flag=0x%02X\n",
             (unsigned)g_emm_api_report.last_vbus_mv,
             (unsigned)g_emm_api_report.last_vel_rpm,
             (double)g_emm_api_report.last_pos_deg,
             (unsigned)g_emm_api_report.last_flag);
  EmmApiTest_T4_RunControlSuite(EMM_API_TEST_MOTOR_ID);
  RTT_LOG_T4("[emm-api] SUMMARY pass=0x%08lX fail=0x%08lX t2=%u t4=%u\n",
             (unsigned long)g_emm_api_report.pass_mask,
             (unsigned long)g_emm_api_report.fail_mask,
             (unsigned)g_emm_api_t2_read_done,
             (unsigned)g_emm_api_t4_ctrl_done);
#endif

#if (T4_CHASSIS_BENCH_PROBE_ON_BOOT != 0) || (T4_CHASSIS_BENCH_SEQ_ON_BOOT != 0) || \
    (T4_CHASSIS_BENCH_SYNC_ON_BOOT != 0) || (T4_CHASSIS_BENCH_SPIN_ON_BOOT != 0)
  RTT_LOG_T4("[T4] bench wait %ums (RTT settle)\n", (unsigned)T4_CHASSIS_BENCH_BOOT_DELAY_MS);
  osDelay(T4_CHASSIS_BENCH_BOOT_DELAY_MS);
  Chassis_Bench_RunBoot();
#endif

#if (T4_CHASSIS_SQUARE_ON_BOOT != 0) || (T4_CHASSIS_YAW_ON_BOOT != 0) || \
    (T4_CHASSIS_CALIB_C4_ON_BOOT != 0) || (T4_CHASSIS_CALIB_C5_ON_BOOT != 0)
  RTT_LOG_T4("[T4] Waiting for IMU ready...\n");
  while (!BSP_IMU_IsLinkOk())
  {
    osDelay(100);
  }
  RTT_LOG_T4("[T4] IMU ready\n");
#endif

#if (T4_CHASSIS_CALIB_C5_ON_BOOT != 0)
#ifndef T4_CALIB_C5_BOOT_DELAY_MS
#define T4_CALIB_C5_BOOT_DELAY_MS 2800U
#endif
  RTT_LOG_T4("[T4] calib C5 boot delay %ums (keep still at START corner, T1 sw-zero)\n",
             (unsigned)T4_CALIB_C5_BOOT_DELAY_MS);
  osDelay(T4_CALIB_C5_BOOT_DELAY_MS);
  Chassis_CalibC5_Run();
  for (;;)
  {
    osDelay(1000);
  }
#elif (T4_CHASSIS_CALIB_C4_ON_BOOT != 0)
#ifndef T4_CALIB_C4_BOOT_DELAY_MS
#define T4_CALIB_C4_BOOT_DELAY_MS 2800U
#endif
  RTT_LOG_T4("[T4] calib C4 boot delay %ums (keep still, T1 sw-zero)\n",
             (unsigned)T4_CALIB_C4_BOOT_DELAY_MS);
  osDelay(T4_CALIB_C4_BOOT_DELAY_MS);
  Chassis_CalibC4_Run();
  for (;;)
  {
    osDelay(1000);
  }
#elif (T4_CHASSIS_SQUARE_ON_BOOT != 0)
#ifndef T4_SQUARE_BOOT_DELAY_MS
#define T4_SQUARE_BOOT_DELAY_MS 3500U
#endif
  RTT_LOG_T4("[T4] square boot delay %ums (keep still, T1 sw-zero)\n",
             (unsigned)T4_SQUARE_BOOT_DELAY_MS);
  osDelay(T4_SQUARE_BOOT_DELAY_MS);
  Chassis_SquarePath_Run();
  for (;;)
  {
    osDelay(1000);
  }
#elif (T4_CHASSIS_YAW_ON_BOOT != 0)
  RTT_LOG_T4("[T4] forward rpm (vx)=%.0f (T4_CHASSIS_YAW_FORWARD_RPM)\n",
             (double)T4_CHASSIS_YAW_FORWARD_RPM);
  Chassis_StartForwardWithYawControl(T4_CHASSIS_YAW_FORWARD_RPM, 0.0f);

  TickType_t last_wake_time = xTaskGetTickCount();
  const TickType_t period_ticks = pdMS_TO_TICKS(1000U / YAW_CONTROL_FREQ_HZ);
  IMU_Data_t imu_data;
  uint32_t loop_count = 0;

  for (;;)
  {
    vTaskDelayUntil(&last_wake_time, period_ticks);

    if (!g_yaw_control_active)
    {
      continue;
    }

    if (!BSP_IMU_GetData(&imu_data) || !imu_data.valid)
    {
      continue;
    }

    float current_yaw = normalize_angle(imu_data.yaw_deg_cont);
    float yaw_error = normalize_angle(g_target_yaw - current_yaw);
    float wz_correction = PID_CalculateError(&g_yaw_pid, yaw_error, YAW_CONTROL_DT_S)
                          * T4_CHASSIS_WZ_SIGN;

    Chassis_SetVelocity(g_target_forward_speed, 0.0f, wz_correction);

    loop_count++;
    if (loop_count >= YAW_CONTROL_FREQ_HZ)
    {
      loop_count = 0;
      RTT_LOG_T4("[T4] yaw=%.2f target=%.2f err=%.2f wz=%.1f\n",
                 (double)current_yaw, (double)g_target_yaw,
                 (double)yaw_error, (double)wz_correction);
    }
  }
#else
  for (;;)
  {
    osDelay(1000);
  }
#endif
}
