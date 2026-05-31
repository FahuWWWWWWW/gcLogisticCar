/**
 * @file    pid_controller.c
 * @brief   简单PID控制器实现
 */

#include "pid_controller.h"
#include <string.h>

void PID_Init(PID_Controller_t *pid, float kp, float ki, float kd, 
              float integral_max, float output_max)
{
  if (pid == NULL) return;
  
  memset(pid, 0, sizeof(PID_Controller_t));
  pid->kp = kp;
  pid->ki = ki;
  pid->kd = kd;
  pid->integral_max = integral_max;
  pid->output_max = output_max;
  pid->initialized = 1;
}

void PID_SetTarget(PID_Controller_t *pid, float target)
{
  if (pid == NULL || !pid->initialized) return;
  pid->target = target;
}

float PID_Calculate(PID_Controller_t *pid, float current, float dt)
{
  if (pid == NULL || !pid->initialized || dt <= 0.0f) return 0.0f;
  
  /* 计算误差 */
  float error = pid->target - current;
  
  /* 积分项 */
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
  pid->prev_error = error;
  
  /* PID输出 */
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

float PID_CalculateError(PID_Controller_t *pid, float error, float dt)
{
  if (pid == NULL || !pid->initialized || dt <= 0.0f)
  {
    return 0.0f;
  }

  pid->integral += error * dt;

  if (pid->integral > pid->integral_max)
  {
    pid->integral = pid->integral_max;
  }
  else if (pid->integral < -pid->integral_max)
  {
    pid->integral = -pid->integral_max;
  }

  float derivative = (error - pid->prev_error) / dt;
  pid->prev_error = error;

  float output = pid->kp * error + pid->ki * pid->integral + pid->kd * derivative;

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

void PID_Reset(PID_Controller_t *pid)
{
  if (pid == NULL || !pid->initialized) return;
  
  pid->integral = 0.0f;
  pid->prev_error = 0.0f;
}
