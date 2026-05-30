# T2_Encoder_Rx

四轮编码器 CAN（**Emm 固件**）：轮询 `S_VEL(0x35)` / `S_CPOS(0x36)`、ISR 队列、`T2_GetWheelSpeedMps` / `T2_GetWheelPositionDeg` 供 T3 / 视觉。

**驱动/台架逻辑已迁至 T4**（`chassis_drive` / `chassis_bench`）；本任务只负责反馈与队列。

## 配置（CMake）

| 选项 | 说明 |
|------|------|
| `GC_FOUR_WHEEL=ON`（默认） | `T2_BENCH_SINGLE_MOTOR=0`，四轮轮询 |
| `GC_FOUR_WHEEL=OFF` | 台架仅 0x01 |
| `GC_EMM_API_TEST` | 上电 API 矩阵（已结案，仅回归） |

`T2_VERBOSE_CAN_LOG` 可在 `T2_Encoder_Rx.c` 中改为 `1` 做十六进制联调。

四轮模式下 T2 会 **上电预读 S_VEL**（`primed valid FL=...`），周期日志带 `vel_miss=`。若 FR/RR 曾出现 `valid=0` 而 `pos_v=1`，多为 CAN 回包被覆盖——已由 `bsp_can` FIFO 排空 + T2 交叉消费回包修复。

## 日常固件

```powershell
cmake --preset Debug
cmake --build build/Debug
```

## 自动化验证

`can-smoke` 固件含 **上电四轮同步试转**（25RPM×2.5s），RTT 可见 `spin sample rpm FL=...`；手拨无 rpm 属正常（S_VEL 为驱动器反馈，非自由转动编码器）。

```powershell
.\workflow\scripts\validate.ps1 -Profile can-smoke -Probe JLink
.\workflow\scripts\validate.ps1 -Profile can-four-motor-probe -Probe JLink
.\workflow\scripts\validate.ps1 -Profile can-motor-drive -Probe JLink
.\workflow\scripts\validate.ps1 -Profile can-four-motor-mmcl -Probe JLink
.\workflow\scripts\validate.ps1 -Profile can-emm-api -Probe JLink   # 回归
```

RTT：编码器 **Terminal 5**；台架由 T4 打日志（部分镜像到 T5）。

## 联调文档

- [`QA/EMM_API_TEST.md`](QA/EMM_API_TEST.md)
- [`../BSP/ZDT_Lib/ZDT_X42S_通讯命令参考手册.md`](../BSP/ZDT_Lib/ZDT_X42S_通讯命令参考手册.md)
- [`QA/CAN-HARDWARE-AND-SMOKE.md`](QA/CAN-HARDWARE-AND-SMOKE.md)
