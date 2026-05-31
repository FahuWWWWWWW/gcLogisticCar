# 里程计标定记录（C1–C3）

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

## 待办（C4+）

- [ ] **C4** `eps_v_mps`（全速测 `vx/vy` → 写入 `chassis_odom.c`）
- [ ] **C5** 尺量 1×1 m 闭合 ≤ 5 cm
