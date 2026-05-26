/**
 * @file    bsp_led.h
 * @brief   LED 指示灯驱动头文件
 * @note    使用 FreeRTOS 软件定时器实现 LED 闪烁
 */

#ifndef _BSP_LED_H_
#define _BSP_LED_H_

#include <stdint.h>

/**
 * @brief  初始化 LED 指示灯
 * @note   创建一个周期性定时器，每 1000ms 切换一次 LED 状态
 * @retval None
 */
void LED_Init(void);

#endif /* _BSP_LED_H_ */
