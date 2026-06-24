/**
 * @file    pid_controller.c
 * @brief   通用 PID 控制器实现（位置型，含积分限幅与输出限幅）
 *
 * @details
 *   本模块提供一个轻量级的离散 PID 控制器，主要用于：
 *   - Yaw 轴闭环锁定（chassis_drive.c 中的 YawLock 功能）
 *   - 可扩展至其他轴向的闭环控制
 *
 *   提供两种计算接口：
 *   - PID_Calculate()      : 传入当前值与目标值，内部自动计算误差（通用场景）
 *   - PID_CalculateError() : 外部传入预处理后的误差值（适用于角度归一化等特殊场景）
 *
 * @note
 *   所有参数单位由调用方决定，本模块不假设任何物理量纲。
 *   调用方需保证 dt > 0，否则返回 0。
 */

#include "pid_controller.h"
#include <string.h>

/* ============================================================
 * 公共接口实现
 * ============================================================ */

/**
 * @brief  初始化 PID 控制器，设置增益参数与限幅边界。
 *
 * @param  pid          指向 PID 控制器结构体的指针
 * @param  kp           比例增益 Kp
 * @param  ki           积分增益 Ki
 * @param  kd           微分增益 Kd
 * @param  integral_max 积分项绝对值上限（防止积分饱和/wind-up）
 * @param  output_max   输出绝对值上限（限幅保护，防止超调爆量）
 *
 * @retval 无
 */
void PID_Init(PID_Controller_t *pid, float kp, float ki, float kd,
              float integral_max, float output_max)
{
  if (pid == NULL) return;

  memset(pid, 0, sizeof(PID_Controller_t));
  pid->kp           = kp;
  pid->ki           = ki;
  pid->kd           = kd;
  pid->integral_max = integral_max;
  pid->output_max   = output_max;
  pid->initialized  = 1;
}

/**
 * @brief  更新 PID 目标值（不重置积分状态）。
 *
 * @details
 *   当目标值需要动态切换时调用本接口，不会清除历史积分，
 *   适用于目标值平滑过渡的场景（如 Yaw 角度插值旋转中持续下发新目标）。
 *   若需要完全重启 PID，请先调用 PID_Reset 再调用本接口。
 *
 * @param  pid    控制器指针
 * @param  target 新目标值（与 PID_Calculate 的 current 参数单位一致）
 *
 * @retval 无
 */
void PID_SetTarget(PID_Controller_t *pid, float target)
{
  if (pid == NULL || !pid->initialized) return;
  pid->target = target;
}

/**
 * @brief  执行一次 PID 计算（内部计算误差 = target - current）。
 *
 * @param  pid     控制器指针（必须已通过 PID_Init 初始化）
 * @param  current 当前过程量（如实际航向角度、实际速度等）
 * @param  dt      本帧时间步长（秒），必须 > 0
 *
 * @retval PID 输出量，绝对值已由 output_max 限幅
 */
float PID_Calculate(PID_Controller_t *pid, float current, float dt)
{
  if (pid == NULL || !pid->initialized || dt <= 0.0f) return 0.0f;

  /* 计算本帧误差 */
  float error = pid->target - current;

  /* 积分累加（前向欧拉法） */
  pid->integral += error * dt;

  /* 积分限幅：防止积分项因长时间偏差累积到超大值（anti-windup） */
  if (pid->integral > pid->integral_max)
  {
    pid->integral = pid->integral_max;
  }
  else if (pid->integral < -pid->integral_max)
  {
    pid->integral = -pid->integral_max;
  }

  /* 微分项：当前误差与上一帧误差之差除以时间步长（近似导数） */
  float derivative = (error - pid->prev_error) / dt;
  pid->prev_error  = error;

  /* PID 输出合成：u(t) = Kp·e + Ki·∫e·dt + Kd·(de/dt) */
  float output = pid->kp * error + pid->ki * pid->integral + pid->kd * derivative;

  /* 输出限幅 */
  if (output > pid->output_max)
  {
    output = pid->output_max;
  }
  else if (output < -pid->output_max)
  {
    output = -pid->output_max;
  }

  return output;
}

/**
 * @brief  执行一次 PID 计算（外部传入预处理后的误差值）。
 *
 * @details
 *   与 PID_Calculate() 的区别在于，本接口由调用方负责计算误差值并传入，
 *   适用于误差需要特殊处理的场景，例如：
 *   - 航向角误差（需要 yaw_normalize 将误差归一化到 ±180° 范围内）
 *   - 位置误差（需要坐标变换后才有意义的场景）
 *
 * @param  pid   控制器指针（必须已通过 PID_Init 初始化）
 * @param  error 本帧预处理后的误差值（正值为正偏差，负值为负偏差）
 * @param  dt    本帧时间步长（秒），必须 > 0
 *
 * @retval PID 输出量，绝对值已由 output_max 限幅
 */
float PID_CalculateError(PID_Controller_t *pid, float error, float dt)
{
  if (pid == NULL || !pid->initialized || dt <= 0.0f)
  {
    return 0.0f;
  }

  /* 积分累加 */
  pid->integral += error * dt;

  /* 积分限幅 */
  if (pid->integral > pid->integral_max)
  {
    pid->integral = pid->integral_max;
  }
  else if (pid->integral < -pid->integral_max)
  {
    pid->integral = -pid->integral_max;
  }

  /* 微分项 */
  float derivative = (error - pid->prev_error) / dt;
  pid->prev_error  = error;

  /* 输出合成 */
  float output = pid->kp * error + pid->ki * pid->integral + pid->kd * derivative;

  /* 输出限幅 */
  if (output > pid->output_max)
  {
    output = pid->output_max;
  }
  else if (output < -pid->output_max)
  {
    output = -pid->output_max;
  }

  return output;
}

/**
 * @brief  重置 PID 控制器内部状态（清零积分项与微分项历史值）。
 *
 * @details
 *   在以下情况下应调用本接口，以防止历史积分导致控制突变：
 *   - YawLock 从一个目标跳变到新目标（目标差异 > 30° 时建议重置）
 *   - 进入新的运动阶段（如从 WP_CRUISE 切换到 WP_FINAL_ALIGN）
 *   - 开机初始化后，首次启动 PID 之前
 *
 * @param  pid 控制器指针
 *
 * @retval 无
 */
void PID_Reset(PID_Controller_t *pid)
{
  if (pid == NULL || !pid->initialized) return;

  pid->integral   = 0.0f;
  pid->prev_error = 0.0f;
}
