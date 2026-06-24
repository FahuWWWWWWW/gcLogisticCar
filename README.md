# GC Logistic Car — 2027全国大学生工程实践与创新能力大赛参赛项目

## 项目简介

本项目是一套基于 **STM32F407VET6** 微控制器与 **FreeRTOS** 实时操作系统构建的麦克纳姆轮全向物流小车嵌入式固件，参加**2027届全国大学生工程实践与创新能力大赛（国特）C题（物流搬运机器人）**。

小车具备完整的**全向运动控制**、**IMU 航向闭环**、**多轮里程计精确定位**、**点到点自主寻迹**以及**多传感器通信融合**能力，支持上位机（Raspberry Pi）通过 USB-CDC 协议远程下发路径指令。

---

## 硬件平台

| 组件 | 型号/规格 |
|------|-----------|
| 主控 MCU | STM32F407VET6（Cortex-M4，168MHz，512KB Flash，128KB RAM） |
| 底盘 | 麦克纳姆轮 × 4（轮径 77mm，轴距 241mm，轮距 258mm） |
| 驱动器 | ZDT Emm V5 步进电机控制器 × 4（CAN 总线，500kbps） |
| 航向传感器 | HWT101CT 九轴 IMU（USART2，115200bps，连续输出 Yaw/Gyro） |
| 距离传感器 | VL53L0X 飞行时间测距 × 1（I2C bitbang，已验收，计划扩展至 4 路） |
| 二维码扫描 | GM65 扫描模块（UART，任务码识别） |
| 显示屏 | 淘晶驰 TJC 串口屏（UART5，115200bps，HMI 任务码显示） |
| 上位机 | Raspberry Pi（USB-CDC，任务调度） |

---

## 软件架构

### FreeRTOS 任务划分

| 任务 | 频率 | 职责 |
|------|------|------|
| **T1_IMU_Rx** | 100Hz DMA | HWT101 航向角接收、软件零点校准 |
| **T2_Encoder_Rx** | 异步 CAN IRQ | 4 路 Emm V5 轮速读取（S_VEL 寄存器） |
| **T3_Odometry** | 100Hz | IMU + 轮速融合里程计，FK 积分，世界坐标 X/Y/θ 实时更新 |
| **T4_Chassis_Ctrl** | 事件驱动 | 麦轮 IK 逆解、Yaw PID 闭环、电机 CAN 下发 |
| **T5_Comm** | 50Hz | USB-CDC 上位机通信、pi_protocol 帧解析、EVT_POSE 上报 |
| **T6_Arm_Ctrl** | — | 机械臂舵机/CAN 伺服控制（开发中） |
| **T7_Path_Exec** | 50Hz | 多航点路径执行、CTE 横向纠偏、全向边走边转寻迹 |
| **T8_Display** | 事件驱动 | 串口屏 HMI 协议驱动，QR 队列消费，任务码显示确认 |
| **T9_Watchdog** | 1Hz | 系统心跳看门狗（计划中） |
| **T10_GM65_Scan** | 异步 | GM65 二维码扫描，QR 队列投递 |

### 核心算法模块

```
Task/
├── chassis_config.h            # 全局唯一参数表（几何常量 + 3x3 K矩阵 + Yaw PID）
├── T3_Odometry/
│   ├── chassis_odom.c          # 麦轮正运动学 (FK) + 世界坐标积分
│   └── odom_state.c            # 里程计线程安全共享缓存（FreeRTOS Mutex）
├── T4_Chassis_Ctrl/
│   ├── chassis_drive.c         # 麦轮逆运动学 (IK) + YawLock IMU 闭环 + CAN 下发
│   ├── pid_controller.c        # 通用 PID 控制器（含积分防饱和、输出限幅）
│   └── chassis_calib.c         # C4/C5 标定例程（eps_v 测定 + 尺量闭合验收）
└── T7_Path_Exec/
    ├── waypoint_controller.c   # P2P 寻迹状态机（CTE 纠偏 + 终点精对齐）
    └── T7_Path_Exec.c          # 多航点队列调度 + 50Hz 主控制循环
```

---

## 核心技术亮点

### 1. 3×3 运动学解耦标定矩阵
为解决麦轮底盘因机械装配误差导致的**轴间耦合问题**（直行时产生侧滑），采用 3×3 标定矩阵替代传统单轴比例标定：

```
V_physical = K * V_encoder_raw
```

在底层指令下发时，通过 **Cramer's Rule** 精确求解矩阵逆变换，将理论速度映射到物理电机转速空间，彻底消除螃蟹走路现象。

### 2. YawLock IMU 闭环补偿
底盘平移运动时，在每次 `Chassis_SetVelocityEx()` 调用中：
- 实时读取 HWT101 绝对 Yaw 角
- PID 计算修正角速度 `wz_comp` 并叠加
- 确保全向平移时车头严格保持目标朝向

### 3. 全向边走边转寻迹（Holonomic Move-and-Turn）
在 WP_CRUISE 阶段，根据行程进度在起始朝向与目标朝向之间进行**线性插值**，实时更新 YawLock 目标角，实现到达终点时朝向已精确对齐，无需额外停车旋转。

### 4. CTE 横向纠偏（Cross-Track Error）
将车体相对路径的横向偏差投影到路径法向，通过 P 控制叠加横向速度分量，持续将车体拉回路径线，保证连续多段寻迹时的轨迹精度。

### 5. 双重终点判定（防高速过点）
- **主条件**：绝对距离 `dist ≤ 4cm`（标准进圈判定）
- **备份条件**：纵向投影剩余距离 `dist_long ≤ 2cm`（防止高速越过终点后无法重新进圈）

---

## 项目进度（2026-06-25）

### 已完成
| 模块 | 完成度 | 说明 |
|------|--------|------|
| 底盘里程计（T3） | **~90%** | C1–C5 全量标定通过，FK+IMU 融合，1×1m 闭合误差 ≤2cm |
| 底盘运动控制（T4） | **~85%** | 3x3 矩阵 IK、YawLock 闭环、方形路径 RTT 验收 |
| 多航点寻迹（T7） | **~80%** | 15个比赛航点路径执行全线跑通，视为关键节点；精度待多传感器融合提升 |
| USB-CDC 通信（T5） | **~70%** | 帧协议、EVT_POSE 50Hz 上报、MOV_VEL 指令接入 |
| 二维码扫描（T10） | **~95%** | GM65 驱动、QR 队列 T10→T8 互通 |
| 串口屏显示（T8） | **~95%** | TJC HMI 协议、按键→扫码→显示→确认完整闭环 |
| IMU 驱动（T1） | **100%** | HWT101 软件零点、双缓冲 DMA |
| CAN/电机驱动（T2） | **100%** | Emm V5 四轮速读取、台架测试通过 |

### 进行中
| 模块 | 完成度 | 当前工作 |
|------|--------|---------|
| 机械臂（T6） | **~5%** | 舵机 BSP 就绪，CAN 伺服联调中 |
| 路径规划 | **~25%** | 单颗 VL53L0X 测距验收，四向 VL53L0X 边界纠偏融合算法设计中 |
| 赛规全流程 | **~10%** | 15航点路径跑通，精度提升与多任务大循环待集成 |

### 总体进度可视化
```
底盘里程计   █████████░  ~90%
运动控制     ████████░░  ~85%
多段寻迹     ████████░░  ~80%
USB通信      ███████░░░  ~70%
二维码+屏   █████████░  ~95%
路径规划     ███░░░░░░░  ~25%
机械臂       █░░░░░░░░░  ~5%
视觉抓放     ░░░░░░░░░░  ~0%
```

---

## 快速开始

### 环境要求
- STM32CubeCLT（包含 arm-none-eabi-gcc）
- CMake ≥ 3.22
- Ninja
- OpenOCD 0.12.0（配合 DAPLink/CMSIS-DAP 烧录）

### 编译
```powershell
cmake --build build/Debug -j12
```

### 烧录
```powershell
powershell -ExecutionPolicy Bypass -File workflow\scripts\openocd-flash.ps1
```

### RTT 日志捕获
```powershell
powershell -ExecutionPolicy Bypass -File workflow\scripts\openocd-dap-rtt-capture.ps1
```

---

## 标定参数（当前实测值）

| 参数 | 值 | 说明 |
|------|-----|------|
| `ODOM_WHEEL_R_M` | 0.0385 m | 麦轮滚动半径 |
| `ODOM_L_HALF_M` | 0.1205 m | 半轴距（241mm/2） |
| `ODOM_W_HALF_M` | 0.1290 m | 半轮距（258mm/2） |
| `CHASSIS_K_XX` | 2.756 | X 轴主标定比例 |
| `CHASSIS_K_YX` | 0.163 | X→Y 侧滑串扰补偿 |
| `CHASSIS_K_YY` | 1.802 | Y 轴主标定比例 |
| `YAW_PID_KP` | 1.8 | Yaw PID 比例系数 |
| `YAW_PID_KD` | 0.25 | Yaw PID 微分系数 |

---

## 工程文件结构

```
gcLogisticCar/
├── BSP/                    # 板级支持包（IMU、CAN、电机、VL53、GM65、舵机）
├── Core/                   # STM32CubeMX 生成代码（main、freertos、外设初始化）
├── Task/                   # 应用任务层（10个FreeRTOS任务）
│   ├── chassis_config.h    # 全局统一参数配置
│   ├── T1_IMU_Rx/          # IMU 数据接收
│   ├── T2_Encoder_Rx/      # 编码器/轮速读取
│   ├── T3_Odometry/        # 里程计融合解算
│   ├── T4_Chassis_Ctrl/    # 底盘运动控制
│   ├── T5_Comm/            # USB-CDC 上位机通信
│   ├── T6_Arm_Ctrl/        # 机械臂控制
│   ├── T7_Path_Exec/       # 路径执行寻迹
│   ├── T8_Display/         # 串口屏 HMI 显示
│   ├── T9_Watchdog/        # 系统看门狗
│   └── T10_GM65_Scan/      # 二维码扫描
├── Tool/                   # SEGGER RTT 等工具库
├── workflow/               # 自动化脚本（编译、烧录、标定、日志捕获）
├── Goal/                   # 项目目标与进度文档
└── Plan/                   # 方案设计文档（Phase 0–5）
```

---

## 许可证

本项目为竞赛参赛作品，代码仅供学习参考。
