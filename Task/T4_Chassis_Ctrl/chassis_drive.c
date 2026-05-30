/**
 * @file    chassis_drive.c
 * @brief   Emm 底盘驱动：使能、四轮同步 F6+FF、麦轮 IK 速度下发
 */

#include "chassis_drive.h"
#include "bsp_zdt_motor.h"
#include "cmsis_os.h"

static const uint8_t k_chassis_motor_ids[CHASSIS_MOTOR_COUNT] = {
    CHASSIS_MOTOR_FL,
    CHASSIS_MOTOR_FR,
    CHASSIS_MOTOR_RL,
    CHASSIS_MOTOR_RR,
};

const uint8_t *Chassis_GetMotorIds(void)
{
  return k_chassis_motor_ids;
}

uint16_t Chassis_AbsRpm(float v)
{
  float a = (v >= 0.0f) ? v : -v;
  uint32_t r = (uint32_t)(a + 0.5f);

  if (r > 5000U)
  {
    r = 5000U;
  }
  return (uint16_t)r;
}

void Chassis_SetEnableAll(bool enable)
{
  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    Emm_V5_En_Control(k_chassis_motor_ids[i], enable, false);
    osDelay(40);
  }
}

void Chassis_DriveSyncSameRpm(uint16_t rpm, uint8_t dir_cw)
{
  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    Emm_V5_Vel_Control(k_chassis_motor_ids[i], dir_cw, rpm, CHASSIS_DEFAULT_ACC, true);
  }
  Emm_V5_Synchronous_motion(0x00U);
}

void Chassis_DriveOne(uint8_t motor_id, uint8_t dir, uint16_t rpm, uint8_t acc)
{
  Emm_V5_Vel_Control(motor_id, dir, rpm, acc, false);
}

void Chassis_StopOne(uint8_t motor_id)
{
  Emm_V5_Vel_Control(motor_id, 0U, 0U, CHASSIS_DEFAULT_ACC, false);
  Emm_V5_Stop_Now(motor_id, false);
}

void Chassis_SetVelocity(float vx, float vy, float wz)
{
  float v_fl = vx - vy - wz;
  float v_fr = vx + vy + wz;
  float v_rl = vx + vy - wz;
  float v_rr = vx - vy + wz;

  Emm_V5_Vel_Control(CHASSIS_MOTOR_FL, (v_fl >= 0.0f) ? 0U : 1U, Chassis_AbsRpm(v_fl), CHASSIS_DEFAULT_ACC, true);
  Emm_V5_Vel_Control(CHASSIS_MOTOR_FR, (v_fr >= 0.0f) ? 0U : 1U, Chassis_AbsRpm(v_fr), CHASSIS_DEFAULT_ACC, true);
  Emm_V5_Vel_Control(CHASSIS_MOTOR_RL, (v_rl >= 0.0f) ? 0U : 1U, Chassis_AbsRpm(v_rl), CHASSIS_DEFAULT_ACC, true);
  Emm_V5_Vel_Control(CHASSIS_MOTOR_RR, (v_rr >= 0.0f) ? 0U : 1U, Chassis_AbsRpm(v_rr), CHASSIS_DEFAULT_ACC, true);
  Emm_V5_Synchronous_motion(0x00U);
  osDelay(10);
}

void Chassis_EStop(void)
{
  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    Chassis_StopOne(k_chassis_motor_ids[i]);
  }
  Chassis_SetEnableAll(false);
}
