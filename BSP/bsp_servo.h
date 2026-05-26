/**
 * @file    bsp_servo.h
 * @brief   舵机控制驱动头文件
 * @note    支持 0-180 度角度控制，PWM 频率 50Hz
 */

#ifndef __BSP_SERVO_H__
#define __BSP_SERVO_H__

#include <stdint.h>

/**
 * @brief  控制舵机角度
 * @param  channel: 舵机通道 (1-3)
 *                  1 = TIM12_CH1 (PB14) - 手爪舵机
 *                  2 = TIM13_CH1 (PA6)  - 旋转底座舵机
 *                  3 = TIM14_CH1 (PA7)  - 偏摆臂舵机
 * @param  angle: 舵机角度 (0-180 度)
 * @retval None
 */
void Servo_SetAngle(uint8_t channel, uint8_t angle);

/**
 * @brief  初始化舵机（启动 PWM 输出）
 * @retval None
 */
void Servo_Init(void);

#endif /* __BSP_SERVO_H__ */