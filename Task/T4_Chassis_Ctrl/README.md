# T4_Chassis_Ctrl

底盘控制任务：麦轮 IK、Emm 驱动、上电台架、航向 PID。

**API 说明与代码示例**：见 [`API.md`](API.md)（`chassis_drive`、`航向 PID`、`方形路径`、`台架`、`pid_controller`）。

## 模块

| 文件 | 职责 |
|------|------|
| `chassis_drive.c/h` | F3 使能、单轮/四轮 F6+FF 同步、`Chassis_SetVelocity`、`Chassis_EStop` |
| `chassis_bench.c/h` | 上电台架：读参探测、顺序试转、MMCL+F6 回退同步试转 |
| `chassis_calib.c/h` | 标定：C4 分档测速、C5 尺量 1 m 闭合 |
| `chassis_square_path.c/h` | 小场地方形路径（陀螺仪航向） |
| `T4_Chassis_Ctrl.c` | FreeRTOS 任务：台架/标定/方形路径上电调度 |
| `pid_controller.c/h` | 航向 PID |

## CMake 与 workflow

| CMake 选项 | 宏 | Profile |
|------------|-----|---------|
| `GC_FOUR_WHEEL=ON`（默认） | 仅 T2 轮询 | 日常固件 |
| `GC_FOUR_MOTOR_PROBE` | `T4_CHASSIS_BENCH_PROBE_ON_BOOT` | `can-four-motor-probe` |
| `GC_MOTOR_DRIVE_TEST` | `T4_CHASSIS_BENCH_SEQ_ON_BOOT` | `can-motor-drive` |
| `GC_FOUR_MOTOR_MMCL_TEST` | `T4_CHASSIS_BENCH_SYNC_ON_BOOT` | `can-four-motor-mmcl` |
| `GC_CHASSIS_YAW_CONTROL` | `T4_CHASSIS_YAW_ON_BOOT` | `chassis-yaw-control` |
| `GC_CHASSIS_SQUARE_PATH` | `T4_CHASSIS_SQUARE_ON_BOOT` | `chassis-square-field` |
| `GC_CHASSIS_CALIB_C4` | `T4_CHASSIS_CALIB_C4_ON_BOOT` | `calib-run.ps1 -Stage C4` |
| `GC_CHASSIS_CALIB_C5` | `T4_CHASSIS_CALIB_C5_ON_BOOT` | `calib-run.ps1 -Stage C5` |

台架在 T4 内执行；`T4_CHASSIS_BENCH_BOOT_DELAY_MS`（默认 6000）对齐 workflow RTT 采集窗口。T2 在 `g_chassis_bench_done==1` 后再轮询 CAN。

## 运动策略（整车）

- **IK + dir**：使用标准 IK 式 (1.1)；**禁止**对 FL/RR 轮速取反（会把 `vx` 合成成 `vy` 横移）。Emm F6：`dir 0=CW, 1=CCW`；现场 FR/RR 与 FL/RL 相反时设 `CHASSIS_MOTOR_DIR_INVERT_FR/RR=1`。
- **下发**：逐台 `Vel_Control` snF=1 + 广播 `Synchronous_motion(0x00)`（比单独依赖 MMCL `0xAA` 更可靠）
- **反馈**：T2 轮询 `S_VEL` / `S_CPOS`

## RTT

- 底盘日志：**Terminal 7**（`RTT_LOG_T4`）
- 台架摘要同时镜像 **Terminal 5**（`RTT_LOG_T2`），便于 J-Link RTT Logger 门禁

## 验证（2026-05-31，J-Link）

```powershell
.\workflow\scripts\validate.ps1 -Profile can-four-motor-probe -Probe JLink
.\workflow\scripts\validate.ps1 -Profile can-motor-drive -Probe JLink
.\workflow\scripts\validate.ps1 -Profile can-four-motor-mmcl -Probe JLink
```

| Profile | 结果 | 备注 |
|---------|------|------|
| `can-four-motor-probe` | PASS | 四轮 VBUS/FLAG/VEL/CPOS |
| `can-motor-drive` | PASS | 顺序 30RPM×3s，`pass_mask=0x0F` |
| `can-four-motor-mmcl` | PASS | MMCL 失败后 F6+FF 回退 `pass_mask=0x0F` |
