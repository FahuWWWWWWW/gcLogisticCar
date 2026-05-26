/**
 * @file    bsp_servo.c
 * @brief   舵机控制驱动（PWM 方式）
 * @note    支持 0-180 度角度控制，PWM 频率 50Hz
 * @warning [已优化未验证] 已修正定时器和角度范围，尚未硬件测试
 */

#include "bsp_servo.h"
#include "main.h"
#include "tim.h"

/* 舵机 PWM 参数定义 */
#define SERVO_PWM_MIN 500  // 0.5ms 对应 0 度
#define SERVO_PWM_MAX 2500 // 2.5ms 对应 180 度
#define SERVO_PWM_RANGE (SERVO_PWM_MAX - SERVO_PWM_MIN)

/**
 * @brief  控制舵机角度
 * @param  channel: 舵机通道 (1-3)
 *                  1 = TIM12_CH1 (PB14) - 手爪舵机
 *                  2 = TIM13_CH1 (PA6)  - 旋转底座舵机
 *                  3 = TIM14_CH1 (PA7)  - 偏摆臂舵机
 * @param  angle: 舵机角度 (0-180 度)
 * @retval None
 * @note   PWM 周期 20ms (50Hz)，脉宽 0.5ms~2.5ms 对应 0~180 度
 */
void Servo_SetAngle(uint8_t channel, uint8_t angle)
{
  // 限制角度范围
  if (angle > 180)
  {
    angle = 180;
  }

  // 计算 PWM 占空比：0.5ms~2.5ms 对应 0~180 度
  uint16_t pwm_value = SERVO_PWM_MIN + (uint32_t)angle * SERVO_PWM_RANGE / 180;

  // 根据通道设置 PWM
  switch (channel)
  {
  case 1: // TIM12_CH1 (PB14) - 手爪舵机
    __HAL_TIM_SET_COMPARE(&htim12, TIM_CHANNEL_1, pwm_value);
    break;

  case 2: // TIM13_CH1 (PA6) - 旋转底座舵机
    __HAL_TIM_SET_COMPARE(&htim13, TIM_CHANNEL_1, pwm_value);
    break;

  case 3: // TIM14_CH1 (PA7) - 偏摆臂舵机
    __HAL_TIM_SET_COMPARE(&htim14, TIM_CHANNEL_1, pwm_value);
    break;

  default:
    break;
  }
}

/**
 * @brief  初始化舵机（启动 PWM 输出）
 * @retval None
 */
void Servo_Init(void)
{
  // 启动 PWM 输出
  HAL_TIM_PWM_Start(&htim12, TIM_CHANNEL_1); // 手爪舵机
  HAL_TIM_PWM_Start(&htim13, TIM_CHANNEL_1); // 旋转底座舵机
  HAL_TIM_PWM_Start(&htim14, TIM_CHANNEL_1); // 偏摆臂舵机

  // 初始化到中间位置（90 度）
  Servo_SetAngle(1, 90);
  Servo_SetAngle(2, 90);
  Servo_SetAngle(3, 90);
}