# 观测与现场调试 — 下一步指南

> 当前进度：**M1** ✓ · **M2** ✓ · **小场地方形路径** ✓ · **标定 C1–C5** ✓ · **T8 HMI 串口屏驱动** ✓ · **GM65 二维码+T8 显示闭环** ✓ · **15航点巡航跑通（底盘关键里程碑）** ✓  
> **下一步**：**Phase 2** — 多传感器融合提升精度 / T6 机械臂（PWM 舵机 + CAN 伺服）  
> （见 [Goal/PROJECT_PROGRESS.md](../../Goal/PROJECT_PROGRESS.md) §5.3）

---

## 你现在可以做什么

### 日常固件（比赛/联调默认）

```powershell
cd <工程根目录>
.\workflow\scripts\build.ps1 -Preset Debug
# GC_FOUR_WHEEL=ON，ODOM_TRACK_SCALE=4.094；勿开 GC_CHASSIS_SQUARE_PATH / CALIB_C5
```

### 复测 C5 闭合（可选）

```powershell
.\workflow\scripts\calib-run.ps1 -Stage C5 -CaptureSeconds 90
.\workflow\scripts\analyze-calib.ps1 -Stage C5 -ExportJson
```

尺量请继续用 **相对 1 m 的偏差 cm** 记录（run4 已确认）。

---

## 推荐执行顺序（按优先级）

### 阶段 A — 跟车前必做（1～2 天）

| # | 任务 | 验收标准 |
|---|------|----------|
| A1 | **3 m 跟车距离** 重复 `openocd-dap-attach-test` ×10 | 失败率 &lt; 10% |
| A2 | 同距离跑 `can-smoke-field` 全流程 **3 次** | 3/3 PASS |
| A3 | 跟车时 **串口 + RTT 双通道** 各录 45s 对比 | 内容大致一致 |
| A4 | 结论写入 `Task/T2_Encoder_Rx/QA/` 或 `T4` QA | 索引表更新 |

### 阶段 A′ — 小场地方形（已完成）

参考 `Logkeeper/field-observe-20260531-084336.log`。日常构建 **不要** `-ChassisSquarePath`。

---

### 阶段 B — 标定 ✅ 已完成（2026-05-26）

| # | 任务 | 状态 |
|---|------|------|
| B0 | 几何 R/L/W | ✅ C1 |
| B1 | 静止漂移 | ✅ C2 |
| B2 | `eps_v_mps=0.044` | ✅ C4 |
| B3 | 尺量 1×1 m 闭合 | ✅ C5（偏差 +1.3～+5.1 cm；闭合 2.0/0.4 cm） |
| B4 | IMU 复标 | ⏭ 跳过 |
| B5 | DAP 融合复现 | 🟡 可选 `odom-fusion-field`（待建） |

---

### 阶段 C — 业务闭环（当前主战场）

| # | 任务 | 说明 |
|---|------|------|
| C1 | **T6 Arm Ctrl PWM 舵机初化**（合爪/旋转/俯仰） | `bsp_servo.c` TIM12/13/14，角度可调 |
| C2 | **T6 CAN 伺服 0x05/0x06 位置模式** | 云台旋转 + 升降，CAN 探测 rx 应答 |
| C3 | **T9 Watchdog IWDG** | 死循环测试自动复位 |
| C4 | **MOV_VEL → T4** 回归 + `EVT_POSE` 50Hz | Pi 指令测速 + 位姿事件 |
| C5 | ~~T7 简化航点 / `MOV_CRUISE_TO`~~ | ✅ 15航点寻迹跑图已通 |
| C6 | **多传感器融合**（VL53L0X/其它） | 利用多向 VL53L0X 等修正单里程计累积误差 |

### 阶段 D — M3 / M4（A2 稳定后再做）

| 阶段 | 内容 | 验收 |
|------|------|------|
| **M3** | 固件 `GC_LOG_USART1=0` | `can-smoke-field` 仍 PASS |
| **M4** | RTT Viewer attach OpenOCD | 现场单窗口多 Terminal |

---

## Profile / 脚本速查

| 档案 | 探针 | 场景 |
|------|------|------|
| `can-smoke` / `can-smoke-field` | JLink / DAPLink | CAN 台架/现场 |
| `odom-fusion` | JLink | 静止漂移（C2 已 PASS） |
| `chassis-square-field` | DAPLink | 方形航向演示 |
| `calib-run.ps1 -Stage C5` | DAPLink | C5 闭合复测 |

| 脚本 | 用途 |
|------|------|
| `build.ps1 -Preset Debug` | 日常固件 |
| `calib-run.ps1` | C4/C5 编译/烧录/RTT/分析（`-Stage C4` 或 `C5`） |
| `field-dap-rtt-observe.ps1` | 现场 RTT 采集 |

---

## 文档索引

| 文件 | 内容 |
|------|------|
| [Goal/PROJECT_PROGRESS.md](../../Goal/PROJECT_PROGRESS.md) | Plan 对比与阶段判定 |
| [Task/T3_Odometry/CALIBRATION_LOG.md](../../Task/T3_Odometry/CALIBRATION_LOG.md) | C1–C5 标定数据 |
| [Task/T3_Odometry/CALIBRATION_GUIDE.md](../../Task/T3_Odometry/CALIBRATION_GUIDE.md) | 标定操作指南 |
| [workflow/README.md](../README.md) | 自动化框架总览 |
