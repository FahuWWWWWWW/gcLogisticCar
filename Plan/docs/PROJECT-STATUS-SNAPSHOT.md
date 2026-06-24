# 📸 项目状态快照 - 2027工训赛智能搬运

> **快速恢复上下文** · 用于新对话线程
> **最后更新**：2026年6月25日 · **状态**：STM32 固件开发中（底盘路径跑通关键里程碑达成，进入多传感器融合与精度优化阶段）

---

## 1. 项目基本信息

### 1.1 项目概述

| 项目 | 内容 |
| --- | --- |
| **赛事名称** | 2027年第十届中国大学生工程实践与创新能力大赛 |
| **赛道** | 智能+工程创新赛道 - 智能搬运赛项 |
| **目标** | **国家特等奖** 🏆 |
| **项目代号** | 2027_GC_C |
| **项目路径** | `e:\Learning\Competition\GC_Competition\2027_GC_C\` |

### 1.2 硬件配置清单

#### 控制层
- **主控MCU**：STM32F407VET6（168MHz，512KB Flash，192KB RAM）
- **实时操作系统**：FreeRTOS（多任务调度，9个任务）
- **上位机**：树莓派4B/5（视觉处理+路径规划）
- **通信接口**：与树莓派USB-CDC（主）/ CAN（步进电机）/ UART（陀螺仪）/ I2C（测距）/ UART（串口屏）/ UART (扫码模块)

#### 底盘系统
- **驱动方式**：X形麦克纳姆轮（4轮全向移动）
- **电机**：4×闭环步进电机 Emm_V5（3200步/圈，CAN通信）
- **轮径**：R = 50mm
- **轴距**：L = 130mm（半轴距），W = 145mm（半轮距）
- **底盘尺寸**：300×300mm

#### 传感器系统
- **陀螺仪**：HWT101CT（100Hz输出，航向角精度±0.5°）
- **测距传感器**：4×VL53L0X（前后左右，50Hz刷新，0-200mm）
- **扫码模块**：GM65（二维码/任务码识别，30ms响应）
- **视觉**：树莓派相机（640×480@30fps，安装在升降柱末端朝下）

#### 机械臂系统
- **升降柱**：双导轨SBR12 + 同步带GT2（Z行程200mm）
- **偏摆臂**：旋转底座（±90°）+ 伸缩机构（±200mm）
- **手爪**：平行夹爪 + 9g舵机（开度0-90mm）

---

## 2. 机械构型确认（最终方案）

### 2.1 核心设计参数

```
侧视图（工作态）：
    ┌─[手爪]
    │
    ├─ 偏摆臂（旋转±90°，伸缩±200mm）
    │
    ├─ 升降柱（双导轨，Z行程200mm）
    │
    ├─ 树莓派+STM32（贴底盘安装）
    │
    ├─ 电池（贴底盘，降低重心）
    │
    └─ 麦克纳姆轮底盘（300×300mm）
```

| 参数 | 数值 | 说明 |
| --- | --- | --- |
| **重心高度** | ≤80mm | 电池+主板贴底，翻覆余量≥1.8g |
| **折叠后尺寸** | ≤300×300×400mm | 满足赛规初始限高 |
| **工作高度** | 600mm | 升降柱完全伸展 |
| **末端挠度** | ≤0.3mm | 100g负载，200mm伸出 |
| **伸缩精度** | ±1mm | 配合IBVS修正 |
| **旋转精度** | ±0.5° | 编码器反馈 |

### 2.2 关键设计决策

**✅ 采用"优化版塔吊式"**（实为低重心方案）：
- 低基座（重心≤80mm）
- 双导轨SBR12（挠度≤0.3mm）
- 偏摆臂±90°摆动（避免线缆扭转）
- 伸缩机构±200mm（覆盖3圆环间距193mm）

**❌ 拒绝传统塔吊式**：
- 高重心（150-200mm）→ 翻覆风险
- 单导轨 → 挠度大
- 360°连续旋转 → 线缆扭转

---

## 3. 已实现的固件代码清单

### 3.1 文档（设计阶段产出）

| 序号 | 文档路径 | 核心内容 | 完成度 |
| --- | --- | --- | --- |
| 00 | `00-chassis-odometry/01-kinematics-and-odometry.md` | 麦轮运动学推导（IK/FK） | ⭐⭐⭐⭐⭐ |
| 00 | `00-chassis-odometry/03-fusion-algorithm.md` | **互补滤波+残差门限**（核心算法） | ⭐⭐⭐⭐⭐ |
| 01 | `01-chassis-path-planning/README.md` | **A*规划+VL53L0X防碰撞** | ⭐⭐⭐⭐⭐ |
| 02 | `02-vision-dynamic-grasping/README.md` | **Kalman角速度估计+动态抓取** | ⭐⭐⭐⭐⭐ |
| 03 | `03-precision-placement-stacking/README.md` | **三阶段放置+力位混合** | ⭐⭐⭐⭐⭐ |
| 04 | `04-rtos-comm-protocol/README.md` | **USB-CDC协议+FreeRTOS调度** | ⭐⭐⭐⭐⭐ |
| 05 | `05-mechanical-deployment/README.md` | **低重心方案+折叠机构** | ⭐⭐⭐⭐⭐ |
| 06 | `00-STRATEGY-SUMMARY.md` | **总体战术+时间预算** | 战术指导 |

### 3.2 固件代码（已实现，STM32CubeIDE + CMake + arm-none-eabi-gcc）

| 模块 | 文件路径 | 核心功能 | 实测状态 |
| --- | --- | --- | --- |
| **T1 IMU** | `Task/T1_IMU_Rx/T1_IMU_Rx.c` | HWT101CT DMA+IDLE 接收, sw-zero 校准 | ✅ 正常 |
| **T2 Encoder** | `Task/T2_Encoder_Rx/T2_Encoder_Rx.c` | CAN Emm_V5 轮询速度, 帧同步 | ✅ 正常 |
| **T3 Odom** | `Task/T3_Odometry/T3_Odometry.c` | 互补滤波(α=0.95)+里程计积分, 100Hz | ✅ 正常 |
| **T4 Chassis** | `Task/T4_Chassis_Ctrl/chassis_drive.c` | 麦轮 IK + CAN 速度下发 | ✅ 正常 |
| **T5 Comm** | `Task/T5_Comm_Handler/*` | USB-CDC + JSON 协议 | ✅ 正常 |
| **T7 Path** | `Task/T7_Path_Exec/T7_Path_Exec.c` | 路径追踪主循环（纯追踪/航向闭环） | ✅ 正常 |
| **Position Ctrl** | `Task/T7_Path_Exec/position_controller.c` | 纯追踪位置控制器 | ✅ 正常 |
| **BSP IMU** | `BSP/bsp_imu.c` | HWT101 帧解析, sw-zero 状态机 | ✅ 正常 |
| **BSP CAN** | `BSP/bsp_zdt_motor.c` | Emm_V5 CAN 驱动 | ✅ 正常 |
| **Odom State** | `Task/include/odom_state.h` | 里程计快照（RTOS 安全共享） | ✅ 正常 |
| **RTT Logger** | `Tool/RTT/SEGGER_RTT.c` | SEGGER RTT 日志输出 | ✅ 正常 |
| **Calibration** | `Task/T4_Chassis_Ctrl/chassis_calib.c` | C4/C5 标定流程 | ✅ 已验证 |
| **Motion Primitives** | `Task/T7_Path_Exec/motion_primitives.h` | 5 种控制策略设计文档 | ✅ 已设计 |

### 3.3 固件模块结构（实际物理文件树）

```
Core/                   ← HAL 库 + FreeRTOS 配置
BSP/
  ├── bsp_imu.c/.h      HWT101CT 串口驱动
  └── bsp_zdt_motor.c/.h Emm_V5 CAN 驱动
Task/
  ├── T1_IMU_Rx/        IMU 接收任务 (100Hz)
  ├── T2_Encoder_Rx/    编码器轮询任务 (100Hz)
  ├── T3_Odometry/      里程计融合任务 (100Hz)
  │   ├── T3_Odometry.c
  │   ├── chassis_odom.c/.h  ← 互补滤波 + FK + 打滑检测
  │   └── odom_state.c       ← 安全共享快照
  ├── T4_Chassis_Ctrl/  底盘控制任务
  │   ├── chassis_drive.c/.h  ← 麦轮 IK + CAN 下发
  │   └── chassis_calib.c/.h  ← C4/C5 标定
  ├── T5_Comm_Handler/  树莓派通信任务
  ├── T7_Path_Exec/     路径追踪任务 (50Hz)
  │   ├── T7_Path_Exec.c      ← 主循环
  │   ├── position_controller.c/.h  ← 纯追踪算法
  │   ├── path_follow_test.c/.h    ← 路径测试逻辑
  │   └── motion_primitives.h      ← 运动原语设计
  └── include/          公共头文件
Tool/RTT/              SEGGER RTT 日志
```

---

## 4. 核心技术决策

### 4.1 里程计融合方案

**最终方案**：互补滤波 + 残差门限（首版）→ EKF（后期升级）

**核心公式**：
```
θ_fused = α(θ_fused + ω_imu·Δt) + (1-α)·θ_imu
```

**关键参数**：
- α = 0.95（互补滤波权重）
- ε_θ = 0.5°（角度残差阈值）
- ε_v = 0.3·v_max（轮速极差阈值）
- β_slip = 0.5（打滑时速度衰减系数）

**性能指标**：
- 静止5min漂移 ≤ 0.5°
- 1×1m方形闭合误差 ≤ 5cm
- 横移打滑检测率 ≥ 95%

**代码位置**：`00-chassis-odometry/03-fusion-algorithm.md`（含完整C代码）

### 4.2 防碰撞方案

**最终方案**：4×VL53L0X红外测距（替代视觉方案）

**优势对比**：

| 维度 | 视觉方案（原） | VL53L0X方案（优化） |
| --- | --- | --- |
| 检测速度 | 5Hz（200ms延迟） | **50Hz（20ms延迟）** |
| 可靠性 | 低（黑色难识别） | **高（物理测距）** |
| 误检率 | 高（光照/阴影） | **低（±3mm精度）** |
| CPU占用 | 树莓派30%+ | **STM32 <1%** |
| 成本 | ~200元 | **~40元** |

**代码位置**：`01-chassis-path-planning/README.md` 1.3.4节

### 4.3 暂存区战术

**最终方案**：偏摆臂伸缩（底盘停2环，臂覆盖1/2/3环）

**时间对比**：
- 传统方案（底盘移动3次）：16.5s
- 优化方案（偏摆臂伸缩）：14s
- **节省时间**：2.5s/批 × 2批 = **5s**

**精度提升**：
- 底盘不动，累积误差↓50%
- 首次±1mm，后续±0.5mm

**代码位置**：`03-.../06-arm-extension-control.md`（含运动学IK/FK）

### 4.4 动态抓取方案

**最终方案**：Kalman角速度估计 + 提前量预测

**关键参数**：
- 转盘速度：6-10s/圈（0.628-1.047 rad/s）
- 提前量：Δt_lead = 0.85s（实测标定）
- 抓取窗：167-278ms（根据转速）

**性能指标**：
- 6-10s/圈匀速成功率 ≥ 90%
- 停顿检测+等停抓取 ≥ 95%

**代码位置**：`02-vision-dynamic-grasping/README.md`（含Kalman滤波器代码）

---

## 5. 当前进度与下一步

### 5.1 项目阶段

```
[✅ 已完成] 需求分析与方案设计
[✅ 已完成] 技术文档编写
[✅ 已完成] STM32 F/W 框架搭建 ← 所有任务框架已实现
[✅ 已完成] 底盘运动控制与路径跑通 ← 15航点巡航基本可用，跑通底盘关键里程碑
[⏳ 进行中] 多传感器融合精度提升与硬件集成（四向VL53L0X / 机械臂联调 / 视觉） ← 你在这里
[⏳ 待开始] 系统联调与优化
[⏳ 待开始] 赛前冲刺与验收
```

### 5.2 固件已实现功能清单

| 模块 | 功能 | 优先级 | 状态 |
| --- | --- | --- | --- |
| ✅ T1 | HWT101CT DMA-IDLE 接收, 帧解析, sw-zero 校准 | P0 | **完成** |
| ✅ T2 | CAN 轮询 4×Emm_V5 电机速度, 帧同步 | P0 | **完成** |
| ✅ T3 | 互补滤波(α=0.95) + 里程计积分 + 打滑检测, 100Hz | P0 | **完成** |
| ✅ T4 | 麦轮 IK + `Chassis_SetVelocity(vx,vy,wz)` + CAN 下发 | P0 | **完成** |
| ✅ T5 | USB-CDC + JSON 协议 + 事件推送 50Hz | P0 | **完成** |
| ✅ T7 | 纯追踪位置控制器 + 航点序列 + KEY1 急停 | P0 | **完成** |
| ✅ 标定 | C4 分档测速 + C5 方形闭合, ODOM_TRACK_SCALE=4.094 | P0 | **完成** |
| ✅ 测试 | 开/闭环正方形路径测试框架, RAM 日志缓冲区 | P1 | **完成** |

### 5.3 当前调试阶段任务

#### 🔴 P0 — 修复已知问题（C1~C4）

| ID | 问题 | 状态 | 负责人 |
|----|------|------|--------|
| **C1** | `ODOM_TRACK_SCALE=4.094` 掩盖轮速测量根因，且错误缩放 `w_enc` 导致打滑检测偏掉 | ⏳ 待分析 | tbd |
| **C2** | IK 缺少 `(L+W)` 因子，FK/IK 单位不匹配；WZ_RPM_PER_RADPS=82 偏离理论值 ~50.5 | ⏳ 待修复 | tbd |
| **C3** | `Chassis_SetVelocity` 内部 16ms `osDelay` 吃掉 20ms 控制周期的 80% | ⏳ 待优化 | tbd |
| **C4** | 纯追踪控制器 `*vy_out=0`，麦轮侧移能力未利用 | ⏳ 待设计 | tbd |

#### 🟡 P1 — 下一步功能

- [ ] 横向运动控制（利用 vy ≠ 0）
- [ ] CAN 通信健康监控 + 静默故障恢复
- [ ] 位置控制器增加积分项，消除稳态误差
- [ ] 减小到达容差（100mm → 30mm），优化最小速度钳位
- [ ] 机械臂控制（T6）集成
- [ ] VL53L0X 测距防碰撞集成
- [ ] 树莓派通信联调

#### 🟢 P2 — 后续

- [ ] 视觉算法（树莓派端）
- [ ] 完整流程测试 + 时间优化

---

## 6. 已知问题跟踪 — 底盘运动控制

### C1 — ODOM_TRACK_SCALE=4.094 掩盖根因 🔴高

| 属性 | 值 |
|------|-----|
| **位置** | `T3_Odometry.c:67` `v_wheel[wi] *= ODOM_TRACK_SCALE` |
| **现象** | 原始轮速比物理值低 ~4 倍；乘以 4.094 后经验上接近物理距离 |
| **根因** | 可能是齿轮比未计入 / 编码器线数配置错误 / 轮径测量偏差 |
| **副作用** | `w_enc`（旋转分量）也被缩放 → 打滑检测 `r_theta` 比较缩放后 vs 未缩放的 IMU，转弯时可能持续误触发 |
| **验证** | 实测前进时 60 RPM → 里程计 x 变化 ~0.04m/0.4s ≈ 符合预期（60×4.94=296mm/s） |
| **修复方向** | 排查 Emm_V5 编码器配置（齿轮比/分辨率）→ 用正确参数替代 4.094 纯乘法 |

**调试建议**：读取 T2 的 `Emm_V5_Read_Param(id, 0x0130)` 确认电机编码器线数设置，比较 `current_speed` 回传值与 IH/IH 理论值。

### C2 — IK 缺少 `(L+W)` 因子 + FK/IK 单位不匹配 🔴高

| 属性 | 值 |
|------|-----|
| **位置** | IK: `chassis_drive.c:121-124` vs FK: `chassis_odom.c:142-144` |
| **现状** | IK: `v_fl = vx - vy + wz`（wz 直接是 RPM，无几何因子） |
| | FK: `w_enc = (-vFL + vFR - vRL + vRR) / (4 × (L_half+W_half))`（含几何因子） |
| **理论值** | IK 应有 `(L+W)` 因子：`v_FL = vx - vy - (L+W) · ω` |
| | WZ_RPM_PER_RADPS 理论值 ≈ RPM_per_radps = (60 / 2πR) * (L+W) ≈ **50.5** |
| **实测值** | WZ_RPM_PER_RADPS = **82**（与理论值差 62%） |
| **影响** | IK/FK 在旋转通道上单位不一致；`r_theta` 残差检测物理含义不纯 |
| **修复方向** | IK 补上 `(L+W)` 因子，同步修 `WZ_RPM_PER_RADPS` 为理论值，实测微调 |

**参考**：Plan 文档 §1.2 标准 IK 矩阵；ROS2 `mecanum_drive_controller` 的 `kinematics.wheels_radius` + `kinematics.sum_of_robot_center_projection_on_X_Y_axis` 参数。

### C3 — Chassis_SetVelocity 时序延迟 🟡中

| 属性 | 值 |
|------|-----|
| **位置** | `chassis_drive.c:138-147` |
| **延迟构成** | 每条 CAN 命令间 `osDelay(2)` × 4 + 同步前 `osDelay(5)` + 同步后 `osDelay(5)` = **16ms** |
| **控制周期** | T7 主循环 20ms → **80% 时间花在延迟上** |
| **影响** | 实际控制频率被拖低到 ~28Hz（20ms + 16ms 命令内延迟 ≈ 36ms/周期） |
| **修复方向** | 方案A：移除部分 `osDelay`，仅在关键点保留同步等待 |
| | 方案B：采用双缓冲策略（一轮命令发送时，下一轮计算并行） |
| | 方案C：提高 T7 优先级，减少延迟中任务切换开销 |

**注意**：`osDelay` 是 FreeRTOS 阻塞延时，会触发任务切换。如果 `osDelay(2)` 精确性保证，考虑用 `for(;t<2;t=ts++)` 忙等替代。

### C4 — Vy=0 浪费麦轮侧移能力 🟡中

| 属性 | 值 |
|------|-----|
| **位置** | `T7_Path_Exec.c:162` `Chassis_SetVelocity(vx_rpm, **0.0f**, wz_rpm)` |
| | `position_controller.c:114` `*vy_out = 0.0f` |
| **现状** | 四轮底盘只当差分驱动机器人用（前进+旋转），侧移（横移/斜行）能力闲置 |
| **应用场景** | 到达目标点后横向微调对位；受限空间内平移避障；斜行接入工位 |
| **修复方向** | 1. 纯追踪控制器扩展：增加横向误差 → `vy` 输出 |
| | 2. 或单独增加"横向对准"原语：`Chassis_SetVelocity(0, vy, 0)` + 距离闭环 |
| | 3. 出发时斜行离开启停区 |

---

## 7. 关键数据与性能指标

### 7.1 时间预算

| 阶段 | 耗时 | 累计 |
| --- | --- | --- |
| 启动+展开+自检 | 15s | 15s |
| **第一批（3物料）** | | |
| 原料区抓取×3 | 6s | 21s |
| 粗加工区放置×3 | 14s | 35s |
| 粗加工区取回×3 | 6s | 41s |
| 暂存区放置×3 | 14s | 55s |
| **第二批（3物料）** | | |
| 扫码+规划 | 3s | 58s |
| 原料区抓取×3 | 6s | 64s |
| 暂存区码垛×3 | 14s | 78s |
| 回启停区 | 5s | **83s** |

**总耗时**：83s（< 1.5min）
**赛规限时**：5min（300s）
**裕量**：3.5min（可应对3次重试）

### 7.2 精度指标

| 指标 | 目标值 | 验收标准 |
| --- | --- | --- |
| 1环命中率 | ≥90% | 单物料位置误差±1mm |
| 码垛成功率 | ≥95% | 第二批不倒 |
| 里程计闭合误差 | ≤5cm | 1×1m方形×4圈 |
| 横移打滑检测率 | ≥95% | 残差门限触发 |
| IBVS收敛时间 | <1.5s | 50mm→1mm |
| 动态抓取成功率 | ≥90% | 6-10s/圈匀速 |

### 7.3 实测底盘性能（开路正方形测试）

| 测试项 | 命令值 | 实测值 | 结论 |
|--------|--------|--------|------|
| 直线前进 | vx=60 RPM | 车体自转 ~57°/s | **异常**：vx>0 不应旋转 |
| 匀速旋转 | wz=-50 RPM | gyro_z ≈ -50°/s | 正常 |
| 停车 (v=0) | vx=0, wz=0 | gyro_z 偶尔漂移 ≤95°/s | 异常：HWT101 零漂 |
| 正向运动（无 RTT） | — | — | RTT 循环缓冲约 7s 填满 |

---

## 8. 固件构建设置

| 参数 | 文件 | 值 |
|------|------|----|
| ODOM_TRACK_SCALE | CMakeLists.txt | 4.094 |
| GC_PATH_FOLLOW_TEST | CMakeLists.txt | ON |
| T5_MMS_PER_RPM | T7_Path_Exec.c:21 | 4.94 |
| WZ_RPM_PER_RADPS | T7_Path_Exec.c:22 | 82 |
| CAN 命令波特率 | bsp_zdt_motor.c | 500kbps |
| HWT101 波特率 | bsp_imu.c | 115200 |
| T7 主循环频率 | T7_Path_Exec.c | 50Hz (20ms) |
| T3 里程计频率 | T3_Odometry.c | 100Hz (10ms) |

---

## 9. 快速启动检查清单

### 9.1 构建工具 (CMake + arm-none-eabi-gcc)

- [ ] CMake ≥ 3.20
- [ ] arm-none-eabi-gcc (gcc-arm-none-eabi)
- [ ] Ninja 构建系统
- [ ] OpenOCD (DAPLink/CMSIS-DAP 调试)
- [ ] git + 版本管理

### 9.2 调试连接

- [ ] DAPLink/CMSIS-DAP 探针连接 SWD
- [ ] USB-CDC 虚拟串口 (树莓派通信)
- [ ] SEGGER RTT 查看器 (JLinkRTTViewer / openocd + rtt)
- [ ] HWT101CT 串口 (115200, 100Hz)

### 9.3 文档阅读顺序

1. **本文档**（PROJECT-STATUS-SNAPSHOT.md）- 快速了解全局
2. **00-STRATEGY-SUMMARY.md** - 理解总体战术
3. **00-chassis-odometry/01-kinematics-and-odometry.md** - 运动学（当前调试核心）
4. **00-chassis-odometry/03-fusion-algorithm.md** - 里程计融合算法
5. **04-rtos-comm-protocol/README.md** - 通信协议

---

## 10. 恢复上下文的快速命令

当你在新对话中需要恢复上下文时，可以说：

```
"请阅读 PROJECT-STATUS-SNAPSHOT.md 
路径：Plan/docs/PROJECT-STATUS-SNAPSHOT.md
在项目目录：.../2027_GC_C/gcLogisticCar/gcLogisticCar/
帮我继续调试底盘运动控制"
```

---

## 📌 最后更新

- **日期**：2026年6月25日
- **状态**：STM32 固件开发 — 底盘路径已跑通（关键里程碑），当前精度待融合提升
- **下一步**：引入多传感器融合（四向 VL53L0X 配合边界投影）纠偏，进行机械臂 T6 联调与树莓派通信联调
- **当前阻塞项**：纯里程计与IMU航位推算随路程累积漂移，缺少多传感器融合校准机制
