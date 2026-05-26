#include "main.h"
#include "bsp_servo.h"
#include "tim.h"
#include "gpio.h"
#include "rtthread.h"
#include <math.h>

/**
 * ServoCtrl - 控制舵机角度
 * @param  Channel: 舵机通道 (1-4)
 * @param  Servo_Angle: 舵机角度 (0-360度)
 * @retval None
 */
void ServoCtrl(uint8_t Channel, uint8_t Servo_Angle)
{
    short angle_pwm;
    angle_pwm = 200 + (float)Servo_Angle / 360 * 2000; // 舵机角度PWM转换公式
    switch (Channel) {
        case 1:                                                      // 电机1正转
            __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_1, angle_pwm); // 相当于一个周期内（20ms）有0.5ms高脉冲
            break;
        case 2:
            __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, angle_pwm); // 相当于一个周期内（20ms）有0.5ms高脉冲
            break;
        case 3:
            __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_3, angle_pwm); // 相当于一个周期内（20ms）有0.5ms高脉冲
            break;
        case 4:
            __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_4, angle_pwm); // 相当于一个周期内（20ms）有0.5ms高脉冲
            break;
    }
}

/**
 * ServoCtrl2 - 控制舵机角度（可设置速度）
 * @param  Channel: 舵机通道 (1-4)
 * @param  Servo_Angle: 舵机角度 (0-360度)
 * @param  speed: 转动速度
 * @retval None
 */
void ServoCtrl2(uint8_t Channel, float Servo_Angle, short speed) // 可设置速度型
{
    // float angle_pwm = 0;

    // angle_pwm = 200 + (Servo_Angle * 2000 / 360);
    // for (short i = 0; i < angle_pwm; i += speed) {
    //     if (Channel == 1)
    //         __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, i); // 相当于一个周期内（20ms）有0.5ms高脉冲
    //     else if (Channel == 2)
    //         __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_2, i); // 相当于一个周期内（20ms）有0.5ms高脉冲
    //     else if (Channel == 3)
    //         __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_3, i); // 相当于一个周期内（20ms）有0.5ms高脉冲
    //     else if (Channel == 4)
    //         __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_4, i); // 相当于一个周期内（20ms）有0.5ms高脉冲
    //     rt_thread_mdelay(15);
    // }
}