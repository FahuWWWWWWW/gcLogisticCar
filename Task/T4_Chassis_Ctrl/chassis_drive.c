/**
 * @file    chassis_drive.c
 * @brief   Emm 底盘驱动：使能、四轮同步 F6+FF、麦轮 IK 速度下发
 *
 * Emm F6 dir（ZDT_X42S / bsp_Emm_Lib）：0=CW 顺时针，1=CCW 逆时针（电机轴端视角）。
 * 轮速正负由 IK 决定；dir 仅把“正轮速”映射到 CW/CCW。FR/RR 安装相反时翻转 dir 位。
 */

#include "chassis_drive.h"
#include "bsp_zdt_motor.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

#ifndef GC_CHASSIS_IK_RTT_LOG
#define GC_CHASSIS_IK_RTT_LOG 0
#endif

#ifndef CHASSIS_MOTOR_DIR_INVERT_FL
#define CHASSIS_MOTOR_DIR_INVERT_FL 0U
#endif
#ifndef CHASSIS_MOTOR_DIR_INVERT_FR
#define CHASSIS_MOTOR_DIR_INVERT_FR 1U
#endif
#ifndef CHASSIS_MOTOR_DIR_INVERT_RL
#define CHASSIS_MOTOR_DIR_INVERT_RL 0U
#endif
#ifndef CHASSIS_MOTOR_DIR_INVERT_RR
#define CHASSIS_MOTOR_DIR_INVERT_RR 1U
#endif

static const uint8_t k_chassis_motor_ids[CHASSIS_MOTOR_COUNT] = {
    CHASSIS_MOTOR_FL,
    CHASSIS_MOTOR_FR,
    CHASSIS_MOTOR_RL,
    CHASSIS_MOTOR_RR,
};

static const uint8_t k_chassis_dir_invert[CHASSIS_MOTOR_COUNT] = {
    CHASSIS_MOTOR_DIR_INVERT_FL,
    CHASSIS_MOTOR_DIR_INVERT_FR,
    CHASSIS_MOTOR_DIR_INVERT_RL,
    CHASSIS_MOTOR_DIR_INVERT_RR,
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

/** Emm F6：v>=0 -> dir 0(CW)，v<0 -> dir 1(CCW)；invert 与现场 FR/RR 极性对齐 */
static uint8_t Chassis_MotorDir(float v, uint8_t motor_idx)
{
  uint8_t dir = (v >= 0.0f) ? 0U : 1U;

  if ((motor_idx < CHASSIS_MOTOR_COUNT) && (k_chassis_dir_invert[motor_idx] != 0U))
  {
    dir ^= 1U;
  }
  return dir;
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
    uint8_t dir = dir_cw;

    if (k_chassis_dir_invert[i] != 0U)
    {
      dir ^= 1U;
    }
    Emm_V5_Vel_Control(k_chassis_motor_ids[i], dir, rpm, CHASSIS_DEFAULT_ACC, true);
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
  /* 标准 X 麦轮 IK（01-kinematics 式 1.1）；勿对 FL/RR 取反——否则 vx 会合成成 vy 横移 */
  float v_fl = vx - vy - wz;
  float v_fr = vx + vy + wz;
  float v_rl = vx + vy - wz;
  float v_rr = vx - vy + wz;

  uint16_t rpm_fl = Chassis_AbsRpm(v_fl);
  uint16_t rpm_fr = Chassis_AbsRpm(v_fr);
  uint16_t rpm_rl = Chassis_AbsRpm(v_rl);
  uint16_t rpm_rr = Chassis_AbsRpm(v_rr);

  uint8_t dir_fl = Chassis_MotorDir(v_fl, 0U);
  uint8_t dir_fr = Chassis_MotorDir(v_fr, 1U);
  uint8_t dir_rl = Chassis_MotorDir(v_rl, 2U);
  uint8_t dir_rr = Chassis_MotorDir(v_rr, 3U);

  Emm_V5_Vel_Control(CHASSIS_MOTOR_FL, dir_fl, rpm_fl, CHASSIS_DEFAULT_ACC, true);
  Emm_V5_Vel_Control(CHASSIS_MOTOR_FR, dir_fr, rpm_fr, CHASSIS_DEFAULT_ACC, true);
  Emm_V5_Vel_Control(CHASSIS_MOTOR_RL, dir_rl, rpm_rl, CHASSIS_DEFAULT_ACC, true);
  Emm_V5_Vel_Control(CHASSIS_MOTOR_RR, dir_rr, rpm_rr, CHASSIS_DEFAULT_ACC, true);
  Emm_V5_Synchronous_motion(0x00U);
  osDelay(10);

#if (GC_CHASSIS_IK_RTT_LOG != 0)
  {
    static uint32_t s_ik_log_div;
    if ((++s_ik_log_div % 10U) == 0U)
    {
      RTT_LOG_T4("[T4] IK vx=%.1f vy=%.1f wz=%.1f rpm FL=%u FR=%u RL=%u RR=%u dir FL=%u FR=%u RL=%u RR=%u\n",
                 (double)vx, (double)vy, (double)wz,
                 (unsigned)rpm_fl, (unsigned)rpm_fr, (unsigned)rpm_rl, (unsigned)rpm_rr,
                 (unsigned)dir_fl, (unsigned)dir_fr, (unsigned)dir_rl, (unsigned)dir_rr);
    }
  }
#endif
}

void Chassis_EStop(void)
{
  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    Chassis_StopOne(k_chassis_motor_ids[i]);
  }
  Chassis_SetEnableAll(false);
}
