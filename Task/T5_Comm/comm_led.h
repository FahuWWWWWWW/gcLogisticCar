/**
 * @file    comm_led.h
 * @brief   LED_USR：PC↔STM32 USB 主机会话指示
 *
 * - 打开串口（DTR=1 / Line Coding / 收帧）→ 亮；DTR=1 时无数据也保持亮
 * - 关串口（DTR=0）或拔 USB → 灭；上电 2.5s 内枚举 Line Coding 不亮
 * - 详见 Task/T5_Comm/QA/USB-CDC-LED-SESSION-LESSONS.md
 */

#ifndef COMM_LED_H
#define COMM_LED_H

#include <stdint.h>

void CommLed_Init(void);
void CommLed_Poll(void);

void CommLed_OnPingOk(void);
void CommLed_OnFrameReceived(void);
void CommLed_OnUsbLink(uint8_t connected);

#endif /* COMM_LED_H */
