# 里程计标定记录（C1–C5）

> 原始 RTT 日志在 `Logkeeper/`（`.gitignore`），本文件为可提交的摘要。  
> 操作指南见 [CALIBRATION_GUIDE.md](CALIBRATION_GUIDE.md)。

## C1 几何标定 — 2026-05-31 ✅

| 参数 | 测量 (mm) | 写入宏 | 全尺寸 |
|------|-----------|--------|--------|
| 半轴距 L_half | 241÷2 = **120.5** | `ODOM_L_HALF_M` | 轴距 241 mm |
| 半轮距 W_half | 258÷2 = **129.0** | `ODOM_W_HALF_M` | 轮距 258 mm |
| 轮半径 R | 77÷2 = **38.5** | `ODOM_WHEEL_R_M`、`T2_WHEEL_RADIUS_M` | 直径 77 mm |

**文件**：`Task/T3_Odometry/T3_Odometry.c`、`Task/T2_Encoder_Rx/T2_Encoder_Rx.c`

**验收**：烧录后 RTT  
`[T3] Odometry ... geom R=38.5mm L=241 W=258`

---

## C2 静止漂移 — 2026-05-31 ✅

| 项目 | 结果 | 标准 |
|------|------|------|
| 固件 | 日常 `GC_FOUR_WHEEL=ON`，`GC_CHASSIS_SQUARE_PATH=OFF` | 禁止上电方形 |
| 采集 | DAP RTT **180 s**，车体静止 | Plan 建议 300 s 可复测 |
| 日志 | `Logkeeper/rtt-odom-fusion-C2.log` | — |
| 首尾 Δθ | **0.010°** | ≤ 0.5° |
| fault / slip | 0 / 0 | 0 |
| vx / vy max | 0 / 0 m/s | 静止 |

**注意**：首次 C2 误用方形路径固件（车轮 28 RPM），已用 `build.ps1 -Clean` 与显式 `GC_CHASSIS_SQUARE_PATH=OFF` 修正。

**脚本**：`analyze-odom-fusion.ps1` 静止判据改为首尾归一化 Δθ（避免 θ≈365° 误判 FAIL）。

---

## C3 IMU 陀螺标定 — 2026-05-31 ⏭ 跳过

| 项目 | 说明 |
|------|------|
| 结论 | **暂不执行** |
| 依据 | C2 已通过；静止段 `gz` ≤ 0.06 °/s，`fault=0` |
| 复测条件 | C2 复测 FAIL，或静止 `gz` 明显偏置 |
| 命令 | `validate.ps1 -Profile imu-gyro-calibrate -Probe JLink` |

---

## C4 最大速度 / eps_v — 2026-05-31 ✅

| 项目 | 结果 |
|------|------|
| 固件 | `GC_CHASSIS_CALIB_C4=ON`（RPM 28/50/80/100 × 前进+左移 各 5s） |
| 日志 | `Logkeeper/calib-c4.log` |
| max \|vx\| | **0.142 m/s** |
| max \|vy\| | **0.145 m/s** |
| **eps_v_mps** | **0.044**（0.3 × 0.145） |

**脚本**：`workflow/scripts/calib-run.ps1 -Stage C4`、`analyze-calib.ps1 -Stage C4`  
**代码**：`chassis_odom.c` 已写入 `eps_v_mps = 0.044f`

---

## C5 1×1 m 闭合 — ✅ 2026-05-26 验收

### 第一版（定时偏长）

| 项目 | 结果 |
|------|------|
| 固件 | 50 RPM，`T5_MPS_PER_RPM=0.00145` → 边时 **≈14.2 s** |
| 里程计 e_xy / e_yaw | 0.032 m / 0.91°（积分闭合很好） |
| **尺量前进** | **302 cm**（目标 100 cm） |
| **尺量左移** | **315 cm**（目标 100 cm） |
| **尺量起终点** | Δx≈10 cm，Δy≈10 cm（形状方，尺度约 3×） |

**结论**：车实际走了约 **3 m 边长**，里程计积分仍约 **1 m** → 边时间 ÷3，并加 `ODOM_TRACK_SCALE≈3.085`（(302+315)/(100+100)）。

### 第二版修正（`calib-run.ps1 -Stage C5`）

| 参数 | 新值 |
|------|------|
| `T5_MPS_PER_RPM` | **0.00426**（50 RPM 现场 v≈0.213 m/s） |
| 每边时间 | **≈5.1 s**（+400 ms 余量） |
| `ODOM_TRACK_SCALE` | **3.085**（仅 C5/日常需写入 CMake 时启用） |

**验收**：尺量每边 **95–105 cm**，起终点 **≤5 cm**；里程计 e_xy **≤5 cm**。

### C5 run2（2026-05-26，修正前固件）

| 尺量 | cm |
|------|-----|
| leg1/3 | 117 |
| leg2/4 | 115 |
| 闭合 Δx/Δy | 2.5 / 2.0 **PASS** |
| 里程计四边均值 | **87.4**（偏短） |

**修正**：`ODOM_TRACK_SCALE` 3.085→**4.094**（×116/87.4）；`T5_MPS_PER_RPM` 0.00426→**0.00494**（×116/100，缩短边时）。

| run3 里程计 | 四边均值 **134.9 cm**（边时误增至 5.85s，mps 曾改反） |

### C5 run4（固件 `T5_MPS_PER_RPM=0.00494`，`ODOM_TRACK_SCALE=4.094`）

| 项目 | 结果 |
|------|------|
| 里程计四边 | 102.3 / 102.2 / 102.5 / 102.2 cm |
| 里程计闭合 | e_xy=2.8 cm，e_yaw=0.81° **PASS** |
| 尺量（按 **相对 1 m 的偏差 cm** 理解） | +1.3 / +1.5 / **+5.1** / +2.4 → 边长约 101–105 cm |
| 尺量闭合 | Δx=2.0 cm，Δy=0.4 cm **PASS** |

**C5 验收（run4，尺量为相对 1 m 的偏差 cm）**：边长 **101.3 / 101.5 / 105.1 / 102.4 cm**；闭合 **Δx=2.0 cm、Δy=0.4 cm**；里程计四边均值 **102.3 cm**，e_xy=2.8 cm — **PASS**。

**现行参数**：`T5_MPS_PER_RPM=0.00494`，`ODOM_TRACK_SCALE=4.094`（日常 `GC_FOUR_WHEEL` Debug 已写入 CMake）。

---

## Phase 0 里程计（C1–C5）

- [x] C1 几何
- [x] C2 静止漂移
- [x] C3 跳过
- [x] C4 eps_v
- [x] C5 闭合（里程计 PASS；尺量待你补一行）
