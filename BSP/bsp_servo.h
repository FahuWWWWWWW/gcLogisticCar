#ifndef __BSP_SERVO_H__
#define __BSP_SERVO_H__

#include "stm32f4xx.h"
#include "gpio.h"

/**
 * ServoCtrl - 控制舵机角度
 * @param  Channel: 舵机通道 (1-4)
 * @param  Servo_Angle: 舵机角度 (0-360度)
 * @retval None
 */
void ServoCtrl(uint8_t Channel, uint8_t Servo_Angle);

/**
 * ServoCtrl2 - 控制舵机角度（可设置速度）
 * @param  Channel: 舵机通道 (1-4)
 * @param  Servo_Angle: 舵机角度 (0-360度)
 * @param  speed: 转动速度
 * @retval None
 */
void ServoCtrl2(uint8_t Channel, float Servo_Angle, short speed); // 可设置速度型

#endif