# T2_Encoder_Rx

四轮编码器 CAN（**Emm 固件**）：轮询 `S_VEL(0x35)` / `S_CPOS(0x36)`、ISR 队列、`T2_GetWheelSpeedMps` / `T2_GetWheelPositionDeg` 供 T3 / 视觉。

## 配置（`T2_Encoder_Rx.c`）

| 宏 | 默认 | 说明 |
|----|------|------|
| `T2_BENCH_SINGLE_MOTOR` | 0（`GC_FOUR_WHEEL=ON` 默认） | 1=台架仅 0x01；日常四轮由 CMake 控制 |
| `T2_AUTO_SELFTEST_ON_BOOT` | 0 | 1=上电 Emm `En`→30RPM×3s→`Stop` |
| `T2_VERBOSE_CAN_LOG` | 0 | 1=打印每帧 TX/RX 十六进制 |
| `T2_EMM_API_TEST_ON_BOOT` | 0 | 1=上电跑 API 矩阵（**阶段已结案**，仅回归时 `-DGC_EMM_API_TEST=ON`） |

## 日常固件（默认）

```powershell
cmake --preset Debug          # GC_FOUR_WHEEL=ON，四轮 S_VEL/S_CPOS 轮询
cmake --build build/Debug
```

台架单电机：`-DGC_FOUR_WHEEL=OFF`

## 自动化验证

```powershell
# 读速/位置冒烟
.\workflow\scripts\validate.ps1 -Profile can-smoke -Probe JLink

# 驱动自测：T2_AUTO_SELFTEST_ON_BOOT=1 后编译
.\workflow\scripts\validate.ps1 -Profile can-motor-drive -Probe JLink

# Emm API 回归（阶段已结案 2026-05-30；日常勿开 GC_EMM_API_TEST）
.\workflow\scripts\validate.ps1 -Profile can-emm-api -Probe JLink
```

RTT：**Terminal 5**。

## 联调文档

- [`QA/EMM_API_TEST.md`](QA/EMM_API_TEST.md)（含 **En 菜单 vs 0xF3**）
- [`../BSP/ZDT_Lib/ZDT_X42S_通讯命令参考手册.md`](../BSP/ZDT_Lib/ZDT_X42S_通讯命令参考手册.md)（手册第 5 章对照）
- [`QA/CAN-HARDWARE-AND-SMOKE.md`](QA/CAN-HARDWARE-AND-SMOKE.md)
