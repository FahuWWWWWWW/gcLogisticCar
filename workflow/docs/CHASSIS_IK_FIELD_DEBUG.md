# 现场用 DAP-RTT 观察底盘逆解

## 当前固件行为

| 能力 | 状态 |
|------|------|
| 麦轮 IK `Chassis_SetVelocity(vx,vy,wz)` | 已实现（`chassis_drive.c`） |
| IK 分轮 rpm RTT 日志 `[T4] IK ...` | `GC_CHASSIS_YAW_CONTROL` 构建时开启 |
| Pi `MOV_VEL` (0x21) 驱动 T4 | **仅 ACK，未调用 IK** |
| 上电自动演示 | `chassis-ik-field` / `chassis-yaw-control` 档案 |

逆解公式（与 Plan 文档一致，单位 **RPM**）：

```
v_fl = vx - vy - wz
v_fr = vx + vy + wz
v_rl = vx + vy - wz
v_rr = vx - vy + wz
```

现场演示：`vx=500`，`vy=0`，`wz` 由航向 PID 每秒更新 → 四轮 rpm 在 `[T4] IK` 行可见。

## 推荐流程（阶段 A 之后）

### 1. 一键验证（带门禁）

```powershell
cd <工程根目录>
.\workflow\scripts\validate.ps1 -Profile chassis-ik-field -Probe DAPLink
```

流水线：编译（`chassis_yaw_control`）→ DAP 烧录 @ 1MHz → OpenOCD RTT 90s → 检查 `[T4] IK` / `yaw=`。

### 2. 长时间肉眼看日志（无门禁）

```powershell
.\workflow\scripts\field-dap-rtt-observe.ps1 -Flash -Seconds 120
```

结束后终端会打印最近若干行 `[T4] IK` / `[T3]`；全文在 `Logkeeper/field-observe-*.log`。

### 3. 已烧录、只采 RTT

```powershell
.\workflow\scripts\openocd-dap-rtt-capture.ps1 -ImagePath build/Debug/gcLogisticCar.elf `
  -Seconds 90 -SettleSeconds 2 -SpeedKHz 1000
```

## 日志怎么读

示例：

```text
[T4] IK vx=500.0 vy=0.0 wz=12.3 -> rpm FL=488 FR=512 RL=488 RR=512
[T4] yaw=-1.20 target=0.00 err=1.20 wz=12.3
```

- **IK 行**：当前送入逆解的 `(vx,vy,wz)` 及四轮目标 rpm（已含方向位换算后的数值）。  
- **yaw 行**：航向误差与 PID 输出的 `wz`（与 IK 行里的 `wz` 一致）。  
- **T3 行**：里程计位姿，可对照车是否按预期走直线。

## 安全与限制

- 上电后约 2s + IMU 就绪后会 **四轮使能并前进**，请在台架或空旷场地操作。  
- 不要用 `can-smoke-field` 与 `chassis-ik-field` 混用同一次烧录（CMake 选项互斥）。  
- 若只要看日志、不想动车：需改固件关闭 `T4_CHASSIS_YAW_ON_BOOT`（仅加 IK 日志、不自动启动）— 当前未提供该 profile。

## 台架对照

```powershell
.\workflow\scripts\validate.ps1 -Profile chassis-yaw-control -Probe JLink
```

J-Link 下 RTT Viewer 可选 **Terminal 7** 单独看 T4；DAP OpenOCD 为单路混排，用 `field-dap-rtt-observe` 过滤即可。

## 下一步（逆解联调）

1. `pi_protocol_dispatch` 解析 `MOV_VEL` 并调用 `Chassis_SetVelocity`。  
2. 用 `pi-usb-protocol` + USB CDC 在现场发速度，DAP-RTT 同时抓 `[PI]` 与 `[T4] IK`。  
3. 标定 L/W/R 与电机极性后，再做横移/旋转分解测试（改 `vx`/`vy`/`wz` 或 Pi 指令）。
