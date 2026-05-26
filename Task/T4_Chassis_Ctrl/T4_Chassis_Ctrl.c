/**
 * @file    T4_Chassis_Ctrl.c
 * @brief   T4_Chassis_Ctrl 任务实现
 * @note    使用 X_V2 协议控制 4 轮麦克纳姆底盘
 * @warning [已集成未验证] 已添加 X_V2 底盘控制示例，尚未硬件测试
 */

#include "T4_Chassis_Ctrl.h"
#include "X_V2.h" // X_V2 步进电机驱动协议
#include "rtt_channel.h"
#include "cmsis_os.h"

/* 电机地址定义（根据实际硬件配置） */
#define MOTOR_FL 0x01 // 左前轮
#define MOTOR_FR 0x02 // 右前轮
#define MOTOR_RL 0x03 // 左后轮
#define MOTOR_RR 0x04 // 右后轮

/* 运动参数 */
#define MOTOR_ACC 2000 // 加速度 (RPM/s)
#define MOTOR_DEC 2000 // 减速度 (RPM/s)

/**
 * @brief  底盘速度控制（使用 X_V2 协议）
 * @param  vx: X 方向速度 (RPM)
 * @param  vy: Y 方向速度 (RPM)
 * @param  wz: 旋转角速度 (RPM)
 * @note   使用 MMCL 批量命令实现 4 轮同步
 */
void Chassis_SetVelocity(float vx, float vy, float wz)
{
  // 麦克纳姆轮逆运动学（简化版，实际需要根据轮距调整）
  float v_fl = vx - vy - wz;
  float v_fr = vx + vy + wz;
  float v_rl = vx + vy - wz;
  float v_rr = vx - vy + wz;

  // 使用 MMCL 批量命令（一次性发送所有电机指令）
  X_V2_MMCL_Vel_Control(MOTOR_FL, (v_fl >= 0) ? 0 : 1, MOTOR_ACC, ABS(v_fl), false);
  X_V2_MMCL_Vel_Control(MOTOR_FR, (v_fr >= 0) ? 0 : 1, MOTOR_ACC, ABS(v_fr), false);
  X_V2_MMCL_Vel_Control(MOTOR_RL, (v_rl >= 0) ? 0 : 1, MOTOR_ACC, ABS(v_rl), false);
  X_V2_MMCL_Vel_Control(MOTOR_RR, (v_rr >= 0) ? 0 : 1, MOTOR_ACC, ABS(v_rr), false);
  X_V2_Multi_Motor_Cmd(0x00); // 触发批量发送
}

/**
 * @brief  底盘急停
 */
void Chassis_EStop(void)
{
  X_V2_Stop_Now(MOTOR_FL, false);
  X_V2_Stop_Now(MOTOR_FR, false);
  X_V2_Stop_Now(MOTOR_RL, false);
  X_V2_Stop_Now(MOTOR_RR, false);
}

void T4_Chassis_Ctrl_Task(void *argument)
{
  (void)argument;
  RTT_LogPrintf(RTT_TERM_TASK, "[T4] Chassis Ctrl task started (X_V2 protocol)\n");

  // 初始化：使能所有电机
  X_V2_En_Control(MOTOR_FL, true, false);
  X_V2_En_Control(MOTOR_FR, true, false);
  X_V2_En_Control(MOTOR_RL, true, false);
  X_V2_En_Control(MOTOR_RR, true, false);
  osDelay(100);

  // 测试：前进 2 秒
  RTT_LogPrintf(RTT_TERM_TASK, "[T4] Test: Moving forward at 50 RPM\n");
  Chassis_SetVelocity(50.0f, 0.0f, 0.0f);
  osDelay(2000);

  // 停止
  RTT_LogPrintf(RTT_TERM_TASK, "[T4] Test: Stop\n");
  Chassis_EStop();

  for (;;)
  {
    osDelay(10);
  }
}
