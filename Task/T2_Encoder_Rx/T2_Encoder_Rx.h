#ifndef T2_ENCODER_RX_H
#define T2_ENCODER_RX_H

#include "chassis_bench.h"
#include <stdbool.h>
#include <stdint.h>

void T2_Encoder_Rx_Task(void *argument);

bool T2_GetWheelSpeedMps(float v_out[4]);
bool T2_GetWheelSpeedRaw(uint16_t rpm_out[4], uint8_t dir_out[4]);
bool T2_GetWheelPositionDeg(float pos_deg_out[4]);

/** 顺序驱动台架是否通过（由 T4 chassis_bench 执行） */
bool T2_SelfTestPassed(void);

/** 兼容 workflow / J-Link 变量名 */
#define g_t2_selftest_pass_flag g_chassis_bench_seq_pass
#define g_t2_selftest_peak_rpm g_chassis_bench_seq_peak_rpm

#endif
