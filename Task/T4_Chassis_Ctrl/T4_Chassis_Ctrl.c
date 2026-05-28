/**
 * @file    T4_Chassis_Ctrl.c
 * @brief   T4_Chassis_Ctrl 任务实现（Emm 固件 + MMCL）
 */

#include "T4_Chassis_Ctrl.h"
#include "emm_api_test.h"
#include "bsp_zdt_motor.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

#define MOTOR_FL 0x01U
#define MOTOR_FR 0x02U
#define MOTOR_RL 0x03U
#define MOTOR_RR 0x04U

#define MOTOR_ACC 50U /* Emm: uint8_t 加速度 0~255 */

static uint16_t t4_abs_rpm(float v)
{
  float a = (v >= 0.0f) ? v : -v;
  uint32_t r = (uint32_t)(a + 0.5f);
  if (r > 5000U)
  {
    r = 5000U;
  }
  return (uint16_t)r;
}

void Chassis_SetVelocity(float vx, float vy, float wz)
{
  float v_fl = vx - vy - wz;
  float v_fr = vx + vy + wz;
  float v_rl = vx + vy - wz;
  float v_rr = vx - vy + wz;

  Emm_V5_MMCL_Vel_Control(MOTOR_FL, (v_fl >= 0.0f) ? 0U : 1U, t4_abs_rpm(v_fl), MOTOR_ACC, false);
  Emm_V5_MMCL_Vel_Control(MOTOR_FR, (v_fr >= 0.0f) ? 0U : 1U, t4_abs_rpm(v_fr), MOTOR_ACC, false);
  Emm_V5_MMCL_Vel_Control(MOTOR_RL, (v_rl >= 0.0f) ? 0U : 1U, t4_abs_rpm(v_rl), MOTOR_ACC, false);
  Emm_V5_MMCL_Vel_Control(MOTOR_RR, (v_rr >= 0.0f) ? 0U : 1U, t4_abs_rpm(v_rr), MOTOR_ACC, false);
  Emm_V5_Multi_Motor_Cmd(0x00U);
}

void Chassis_EStop(void)
{
  Emm_V5_Stop_Now(MOTOR_FL, false);
  Emm_V5_Stop_Now(MOTOR_FR, false);
  Emm_V5_Stop_Now(MOTOR_RL, false);
  Emm_V5_Stop_Now(MOTOR_RR, false);
}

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
  RTT_LOG_T4("[emm-api][T2] read done (waited) vbus=%u vel=%u pos=%.2f flag=0x%02X\n",
             (unsigned)g_emm_api_report.last_vbus_mv,
             (unsigned)g_emm_api_report.last_vel_rpm,
             (double)g_emm_api_report.last_pos_deg,
             (unsigned)g_emm_api_report.last_flag);
  RTT_LOG_T4("[emm-api][T2] S_VEL rpm=%u\n", (unsigned)g_emm_api_report.last_vel_rpm);
  RTT_LOG_T4("[emm-api][T2] S_CPOS deg=%.2f\n", (double)g_emm_api_report.last_pos_deg);
  EmmApiTest_T4_RunControlSuite(EMM_API_TEST_MOTOR_ID);
  RTT_LOG_T4("[emm-api] SUMMARY pass=0x%08lX fail=0x%08lX t2=%u t4=%u\n",
             (unsigned long)g_emm_api_report.pass_mask,
             (unsigned long)g_emm_api_report.fail_mask,
             (unsigned)g_emm_api_t2_read_done,
             (unsigned)g_emm_api_t4_ctrl_done);
#endif

  for (;;)
  {
    osDelay(10);
  }
}
