#ifndef T2_ENCODER_RX_H
#define T2_ENCODER_RX_H

#include <stdbool.h>
#include <stdint.h>

void T2_Encoder_Rx_Task(void *argument);

/** 轮索引 0..3 对应电机 0x01..0x04；返回线速度 m/s（含方向） */
bool T2_GetWheelSpeedMps(float v_out[4]);

/** 最近一次有效 RPM（Emm 固件为整型 RPM） */
bool T2_GetWheelSpeedRaw(uint16_t rpm_out[4], uint8_t dir_out[4]);

/** 实时位置角（度，S_CPOS/0x36，供视觉定位） */
bool T2_GetWheelPositionDeg(float pos_deg_out[4]);

/** 自测是否通过（上电 En→Vel→读速→停） */
bool T2_SelfTestPassed(void);

/** J-Link / workflow 可读：1=自测通过 */
extern volatile uint8_t g_t2_selftest_pass_flag;
extern volatile uint16_t g_t2_selftest_peak_rpm;

#endif
