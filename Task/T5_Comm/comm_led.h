/**
 * @file    comm_led.h
 * @brief   LED_USR：PC↔STM32 USB 主机会话指示
 *
 * - 主机会话有效（DTR 打开串口 / 有通讯）→ 常亮
 * - PC 关串口或长时间无 USB 活动 → 熄灭（约 1.5s 超时）
 * - 每收到一帧合法协议 → 短时闪烁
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
