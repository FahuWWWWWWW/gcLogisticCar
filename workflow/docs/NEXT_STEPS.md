# 观测与现场调试 — 下一步指南

> 当前进度：**M1** ✓ · **M2** ✓ · **小场地方形路径**（`chassis-square-field` / `5333121`）RTT 验收 ✓  
> **下一步**：**标定**（几何 + 融合 + 尺量 1×1m 闭合）→ 见 [Goal/PROJECT_PROGRESS.md](../../Goal/PROJECT_PROGRESS.md) §5.1  
> 相关文档：[观测通道选型](OBSERVABILITY_JLINK_RTT_VS_DAP_SERIAL.md) · [T3 标定指南](../../Task/T3_Odometry/CALIBRATION_GUIDE.md)

---

## 你现在可以做什么

### 台架（近 PC、J-Link 或 DAP 均可）

```powershell
cd <工程根目录>

# 台架 CAN 冒烟 — J-Link RTT（CI / 日常推荐）
.\workflow\scripts\validate.ps1 -Profile can-smoke -Probe JLink

# 台架 CAN 冒烟 — 无线 DAP + OpenOCD RTT（与上同门禁）
.\workflow\scripts\validate.ps1 -Profile can-smoke-field -Probe DAPLink
```

**注意：** `can-smoke-field` 必须带 **编译**（`can_smoke_spin`）和 **烧录**；仅 `-SkipFlash` 会错过上电 F6 试转日志。

### 现场手工冒烟（不跑完整 validate）

```powershell
.\workflow\scripts\openocd-dap-attach-test.ps1 -Attempts 10 -SpeedKHz 1000
.\workflow\scripts\openocd-flash.ps1 -Interface CMSISDAP -AdapterSpeedKHz 1000
.\workflow\scripts\openocd-dap-rtt-capture.ps1 -Seconds 45 -SettleSeconds 8
```

串口对照：COM26 @ 115200（或模块支持的更高波特率），日志仍在 `Logkeeper/`。

---

## 推荐执行顺序（按优先级）

### 阶段 A — 跟车前必做（1～2 天）

| # | 任务 | 验收标准 | 负责人建议 |
|---|------|----------|------------|
| A1 | **3 m 跟车距离** 重复 `openocd-dap-attach-test` ×10 | 失败率 &lt; 10%；记录是否出现 `transfer count mismatch` | 现场 |
| A2 | 同距离跑 `can-smoke-field` 全流程 **3 次** | 3/3 PASS；报告在 `Logkeeper/verify-can-smoke-field-*.txt` | 现场 |
| A3 | 跟车时 **串口 + RTT 双通道** 各录 45s 对比 | 内容大致一致；RTT 允许偶发缺行 | 现场 |
| A4 | 把 A1～A3 结论写入 `Task/T2_Encoder_Rx/QA/` 或 `T4` QA | 索引表更新 | 集成 |

未通过 A2 前：**field 仍以 USART1 串口为主日志**，不要关 `GC_LOG_USART1`。

### 阶段 A′ — 小场地方形（已完成运动层验收）

```powershell
.\workflow\scripts\build.ps1 -Preset Debug -ChassisSquarePath
.\workflow\scripts\field-dap-rtt-observe.ps1 -Flash -Seconds 50 -ConnectDelaySec 3
# 或门禁：.\workflow\scripts\validate.ps1 -Profile chassis-square-field -Probe DAPLink -Build
```

RTT 期望：`square path complete`，四轮 `turn settled=1`，转角残差约 **&lt;1°**。参考 `Logkeeper/field-observe-20260531-084336.log`。

**注意**：此为 **陀螺仪定时方形**，不等于 Plan 的 **尺量 1×1m 里程计闭合**。

---

### 阶段 B — 标定（当前主战场，1～2 周）

| # | 任务 | 命令/文档 | 验收 |
|---|------|-----------|------|
| B0 | 几何 **R / L / W** | 卷尺 → `T3_Odometry.c` 中 `ODOM_*` 宏 | 记录表归档 |
| B1 | 静止漂移 | `validate.ps1 -Profile odom-fusion -Probe JLink` | 5 min 漂移 ≤0.5° |
| B2 | `eps_v_mps` | [CALIBRATION_GUIDE.md](../../Task/T3_Odometry/CALIBRATION_GUIDE.md) §2 | 写入 `chassis_odom.c` |
| B3 | **尺量 1×1m 闭合**（4 圈） | Plan 00 §1.7 | 起终点 ≤5 cm |
| B4 | IMU 复标（可选） | `imu-gyro-calibrate` profile | T1 静止 `gz≈0` |
| B5 | DAP 融合复现 | 新建 `odom-fusion-field`（待建） | 跟车跑通 B1/B2 |

台架 IK/航向演示（非方形）：`chassis-ik-field` / `chassis-yaw-control` profile。

---

### 阶段 C — 业务闭环（标定并行或紧随其后）

| # | 任务 | 说明 |
|---|------|------|
| C1 | **MOV_VEL → T4** 在 `pi_protocol_dispatch` 落地 | 标定 B2 后可改 Pi 指令测速 |
| C2 | **`EVT_POSE` 50Hz** T3→T5 | Pi 战术前提 |
| C3 | T7 简化航点 / `MOV_CRUISE_TO` | Phase1 入口 |

### 阶段 D — M3 / M4（A2 稳定后再做）

| 阶段 | 内容 | 验收 |
|------|------|------|
| **M3** | 固件 `GC_LOG_USART1=0`（默认仅 RTT）；USART1 给外设/Pi 规划 | `can-smoke-field` 仍 PASS；串口备份可选编译开关 |
| **M4** | RTT Viewer attach OpenOCD 会话，或 workflow 可选 `observability.serial` 门禁 | 现场一个窗口看多 Terminal |

---

## Profile / 脚本速查

| 档案 | 探针 | RTT 后端 | 场景 |
|------|------|---------|------|
| `can-smoke` | JLink | `jlink`（默认） | 台架 / CI |
| `can-smoke-field` | DAPLink | `openocd-rtt` | 无线 DAP 现场 |
| `odom-fusion` | JLink | `jlink` | 静止漂移 / 融合 |
| `chassis-square-field` | DAPLink | `openocd-rtt` | 小场地方形（烧录即采 RTT） |
| `odom-fusion-field` | DAPLink | `openocd-rtt`（**待建**） | 跟车融合标定 |

| 脚本 | 用途 |
|------|------|
| `validate.ps1` | 主编排入口 |
| `openocd-flash.ps1 -Interface CMSISDAP -AdapterSpeedKHz 1000` | DAP 烧录 |
| `openocd-dap-attach-test.ps1` | SWD attach 稳定性 |
| `openocd-dap-rtt-capture.ps1` | 单次 RTT 采集 |

`observability.rtt` 字段说明见 [workflow/profiles/README.md](../profiles/README.md)。

---

## 常见问题

| 现象 | 原因 | 处理 |
|------|------|------|
| RTT 无数据 / `Up-channel 0 is not active` | 板上固件旧或未初始化 RTT | **先烧录** 当前 `build/Debug/gcLogisticCar.elf` |
| `can-smoke-field` 缺 spin 关键字 | `-SkipBuild` 且 ELF 无 `GC_CAN_SMOKE_SPIN`，或 `-SkipFlash` 未触发试转 | 完整跑 validate，勿跳过烧录 |
| 烧录报失败 `exit=-1` | OpenOCD stderr 中断（已修复） | 拉最新 `openocd-flash.ps1`；烧录前勿留残留 `openocd` |
| 门禁缺 `=== four-wheel spin` | TCP 连上太晚，试转已结束 | 降低 `connect_delay_sec`（档案默认 4）；必须 **flash 后** 立刻采 RTT |
| 串口有 `[T2]`、RTT 没有 | 正常：旧固件仅 USART 镜像 | 烧录 + OpenOCD RTT |

---

## 文档索引

| 文件 | 内容 |
|------|------|
| [workflow/README.md](../README.md) | 自动化框架总览 |
| [OBSERVABILITY_JLINK_RTT_VS_DAP_SERIAL.md](OBSERVABILITY_JLINK_RTT_VS_DAP_SERIAL.md) | J-Link vs DAP vs 串口选型 |
| [DAP_M1_VERIFY_REPORT.md](DAP_M1_VERIFY_REPORT.md) | M1 台架实测记录 |
| [TEAM_DEVELOPMENT_GUIDE.md](../../TEAM_DEVELOPMENT_GUIDE.md) | 团队 Git / MR / QA |
