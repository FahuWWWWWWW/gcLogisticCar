#ifndef CHASSIS_BENCH_H
#define CHASSIS_BENCH_H

#include <stdbool.h>
#include <stdint.h>

/** workflow settle(3s)+RTT 连接后再跑台架，避免日志落在采集窗口外 */
#ifndef T4_CHASSIS_BENCH_BOOT_DELAY_MS
#define T4_CHASSIS_BENCH_BOOT_DELAY_MS 6000U
#endif

/** 台架占用 CAN 期间为 0；结束后置 1，T2 再开始轮询 */
extern volatile uint8_t g_chassis_bench_done;

/** workflow can-motor-drive：顺序试转是否通过 */
extern volatile uint8_t g_chassis_bench_seq_pass;

extern volatile uint16_t g_chassis_bench_seq_peak_rpm;

/** 按 CMake 上电标志执行台架（同步/顺序/读参），阻塞至完成 */
void Chassis_Bench_RunBoot(void);

bool Chassis_Bench_RunSyncDriveTest(void);
bool Chassis_Bench_RunSequentialDriveTest(void);
void Chassis_Bench_RunReadProbe(void);

#endif
