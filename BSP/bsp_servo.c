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
#define SERVO_PWM_MIN 500   // 0.5ms 对应 0 度
#define SERVO_PWM_MAX 2500  // 2.5ms 对应最大角度
#define SERVO_PWM_RANGE (SERVO_PWM_MAX - SERVO_PWM_MIN)
#define SERVO_MAX_ANGLE 270 // 支持最大角度

/**
 * @brief  控制舵机角度
 * @param  channel: 舵机通道 (1-3)
 *                  1 = TIM12_CH1 (PB14) - 偏摆臂舵机
 *                  2 = TIM13_CH1 (PA6)  - 物料盘底座舵机
 *                  3 = TIM14_CH1 (PA7)  - 手爪舵机
 * @param  angle: 舵机角度 (0-270 度)
 * @retval None
 * @note   PWM 周期 20ms (50Hz)，脉宽 0.5ms~2.5ms 对应 0~270 度
 */
void Servo_SetAngle(uint8_t channel, uint16_t angle)
{
  // 限制角度范围
  if (angle > SERVO_MAX_ANGLE)
  {
    angle = SERVO_MAX_ANGLE;
  }

  // 计算 PWM 占空比：0.5ms~2.5ms 对应 0~270 度
  uint16_t pwm_value = SERVO_PWM_MIN + (uint32_t)angle * SERVO_PWM_RANGE / SERVO_MAX_ANGLE;

  // 根据通道设置 PWM
  switch (channel)
  {
  case 1: // TIM12_CH1 (PB14) - 偏摆臂舵机
    __HAL_TIM_SET_COMPARE(&htim12, TIM_CHANNEL_1, pwm_value);
    break;

  case 2: // TIM13_CH1 (PA6) - 物料盘底座舵机
    __HAL_TIM_SET_COMPARE(&htim13, TIM_CHANNEL_1, pwm_value);
    break;

  case 3: // TIM14_CH1 (PA7) - 手爪舵机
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
  // 直接寄存器写启动 PWM（HAL_TIM_PWM_Start 未生效，使用直接操作）
  TIM12->CCER |= TIM_CCER_CC1E;  // 使能通道 1 比较输出
  TIM12->CR1  |= TIM_CR1_CEN;    // 使能计数器

  TIM13->CCER |= TIM_CCER_CC1E;
  TIM13->CR1  |= TIM_CR1_CEN;

  TIM14->CCER |= TIM_CCER_CC1E;
  TIM14->CR1  |= TIM_CR1_CEN;

  // 初始化到中间位置（90 度）
  Servo_SetAngle(SERVO_ARM, 90);
  Servo_SetAngle(SERVO_BASE, 90);
  Servo_SetAngle(SERVO_GRIPPER, 90);
}