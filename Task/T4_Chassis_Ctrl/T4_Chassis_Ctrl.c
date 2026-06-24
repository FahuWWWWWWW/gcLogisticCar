/**
 * @file    T4_Chassis_Ctrl.c
 * @brief   T4_Chassis_Ctrl ?????Emm ?? + MMCL?
 */

#include "T4_Chassis_Ctrl.h"
#include "emm_api_test.h"
#include "bsp_zdt_motor.h"
#include "bsp_imu.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include "chassis_drive.h"
#include "chassis_calib.h"

/* ==========================================
 * 1. ?? CAN ID ???? (Emm_V5 ????????)
 * ==========================================
 * FL (Front Left)  : ??? -> 0x01
 * FR (Front Right) : ??? -> 0x02
 * RL (Rear Left)   : ??? -> 0x03
 * RR (Rear Right)  : ??? -> 0x04
 */
#define MOTOR_FL 0x01U
#define MOTOR_FR 0x02U
#define MOTOR_RL 0x03U
#define MOTOR_RR 0x04U

/* ==========================================
 * 2. ????????
 * ==========================================
 * MOTOR_ACC: ????????? (0~255??????????0 ??????)
 */
#define MOTOR_ACC 50U

#include "chassis_config.h"

/* ==========================================
 * 6. ????????????
 * ==========================================
 * ?? 1 ??????????????????????????
 * ???????????????????????????? 0?
 */
#define ENABLE_CHASSIS_CALIBRATION 1

#if ENABLE_CHASSIS_CALIBRATION && !defined(T4_CHASSIS_CALIB_C5_ON_BOOT) && !defined(T4_CHASSIS_CALIB_C4_ON_BOOT)
/**
 * @brief  ?????????????
 * @note   ??????????????????
 *         ?? 1??? (Vx > 0)???????????
 *         ?? 2??? (Vy > 0?????)???/???????/?????
 *         ?? 3??? (Wz > 0????)???????????
 */
static void Chassis_Calibration_Routine(void)
{
  RTT_LOG_T4("\n========== CHASSIS CALIBRATION ==========\n");
  RTT_LOG_T4("[CALIB] Starting in 3s. Please SUSPEND the car!\n");
  osDelay(3000);

  // 1. ????
  RTT_LOG_T4("[CALIB] 1. Forward (Vx=0.15 m/s). Expect: ALL wheels forward.\n");
  Chassis_SetVelocity(0.15f, 0.0f, 0.0f);
  osDelay(3000);
  Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
  osDelay(1500);

  // 2. ????
  RTT_LOG_T4("[CALIB] 2. Left Shift (Vy=0.15 m/s). Expect: FR & RL forward, FL & RR backward.\n");
  Chassis_SetVelocity(0.0f, 0.15f, 0.0f);
  osDelay(3000);
  Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
  osDelay(1500);

  // 3. ?????????
  RTT_LOG_T4("[CALIB] 3. CCW Rotate (Wz=0.5 rad/s). Expect: Right side forward, Left side backward.\n");
  Chassis_SetVelocity(0.0f, 0.0f, 0.5f);
  osDelay(3000);
  Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
  osDelay(1500);

  RTT_LOG_T4("[CALIB] Calibration sequence finished.\n");
  RTT_LOG_T4("=========================================\n");
}
#endif

void T4_Chassis_Ctrl_Task(void *argument)
{
  (void)argument;
  RTT_LOG_T4("[T4] Chassis idle (Emm MMCL)\n");

#if (T2_EMM_API_TEST_ON_BOOT != 0)
  osDelay(1500);
  while (g_emm_api_t2_read_done == 0U)
  {
    osDelay(20);
  }
  RTT_LOG_T4("[emm-api][T2] S_VEL rpm=%u\n", (unsigned)g_emm_api_report.last_vel_rpm);
  EmmApiTest_T4_RunControlSuite(EMM_API_TEST_MOTOR_ID);
  RTT_LOG_T4("[emm-api] SUMMARY pass=0x%08lX fail=0x%08lX t2=%u t4=%u\n",
             (unsigned long)g_emm_api_report.pass_mask,
             (unsigned long)g_emm_api_report.fail_mask,
             (unsigned)g_emm_api_t2_read_done,
             (unsigned)g_emm_api_t4_ctrl_done);
#endif

#if defined(T4_CHASSIS_CALIB_C5_ON_BOOT)
  #if defined(T4_CALIB_C5_BOOT_DELAY_MS)
    osDelay(T4_CALIB_C5_BOOT_DELAY_MS);
  #else
    osDelay(2000);
  #endif
  Chassis_CalibC5_Run();
#elif defined(T4_CHASSIS_CALIB_C4_ON_BOOT)
  #if defined(T4_CALIB_C4_BOOT_DELAY_MS)
    osDelay(T4_CALIB_C4_BOOT_DELAY_MS);
  #else
    osDelay(2000);
  #endif
  Chassis_CalibC4_Run();
#elif defined(T4_CHASSIS_YAW_ON_BOOT)
  /* Yaw ???? PID ???????? RPM ????? Yaw??????? */
  {
    const uint32_t period_ms = 10U;  /* 100Hz ???? */
    float init_yaw = 0.0f;

    /* ?? IMU ????? */
    osDelay(2000);

    /* ???? Yaw ??????? */
    {
      IMU_Data_t imu;
      for (uint8_t i = 0U; i < 20U; i++)
      {
        if (BSP_IMU_GetData(&imu) && imu.valid)
        {
          init_yaw = imu.yaw_deg_cont;
          break;
        }
        osDelay(50);
      }
    }


    Chassis_SetEnableAll(true);
    osDelay(300);
    Chassis_YawLock_Enable(init_yaw);

    for (;;)
    {
      /* ??????? wz ? Yaw PID ?????? */
      Chassis_SetVelocityRpm((float)T4_CHASSIS_YAW_FORWARD_RPM, 0.0f, 0.0f);

      osDelay(period_ms);
    }
  }
#elif defined(T7_PATH_FOLLOW_TEST_ON_BOOT)
  /*
   * ???????? ?? T7_Path_Exec_Task ?????????T4 ?????
   * ??????? + ??????? fallthrough ? idle loop?
   * ??? Calibration_Routine???????
   */
  RTT_LOG_T4("[T4] Path follow test mode active. T7 handles chassis control.\n");
  Chassis_SetEnableAll(true);
  osDelay(300);
  RTT_LOG_T4("[T4] Chassis enabled, T7 is now in control.\n");
#elif ENABLE_CHASSIS_CALIBRATION && !defined(T4_CHASSIS_CALIB_C5_ON_BOOT) && !defined(T4_CHASSIS_CALIB_C4_ON_BOOT)
  Chassis_Calibration_Routine();
#endif

  for (;;)
  {
    osDelay(10);
  }
}

