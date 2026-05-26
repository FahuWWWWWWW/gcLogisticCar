/**
 * @file    bsp_led.c
 * @brief   LED 指示灯驱动（FreeRTOS 版本）
 * @note    使用 FreeRTOS 软件定时器实现 LED 闪烁
 * @warning [已优化未验证] 已从 RT-Thread 迁移到 FreeRTOS，尚未硬件测试
 */

#include "bsp_led.h"
#include "main.h"
#include "FreeRTOS.h"
#include "timers.h"
