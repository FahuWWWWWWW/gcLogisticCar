# BSP 移植说明（gcLogisticCar）

> **来源**：去年物流车「电机跑通」半更新版本 BSP。  
> **原则**：**一切硬件以现工程 CubeMX / `main.h` 为准**；BSP 只保留可复用逻辑，按层拆分。  
> **目标**：先让底盘 **Emm_V5 + CAN（0x01–0x04）** 转起来，再逐步接舵机/按键/VL53/板载指示灯。

---

## 1. 目录规划（细分后）

```text
BSP/
├── README.md                 # 本文件
├── can/                      # 仅 CAN 传输层（与电机协议无关）
│   ├── bsp_can.c
│   └── bsp_can.h
├── emm_v5/                    # 张大头 Emm_V5 命令与应答语义
│   ├── bsp_emm_v5.c          # 从原 bsp_stepper.c 拆出 Emm_V5_* 段
│   └── bsp_emm_v5.h
├── servo/                     # 仅 Servo_M / Servo_S（TIM12/13）
│   ├── bsp_servo.c
│   └── bsp_servo.h
├── button/                    # 按键 FSM（KEY_USR + KEY1~4）
│   ├── bsp_button.c
│   └── bsp_button.h
├── board_led/                 # 核心板「另外三颗灯」（非 LED_USR）
│   ├── bsp_board_led.c       # 由原 bsp_led.c 改名改写
│   └── bsp_board_led.h
└── _legacy/                   # 暂不编入 CMake，仅作参考
    ├── bsp_stepper_pwm.c     # 原 TIM2/3/4/9 本地脉冲 + 梯形曲线
    ├── bsp_fifo.c
    └── bsp_i2c.c             # INA219；现车 I2C1 给 VL53，默认不启用
```

| 模块 | 归属 Task | 备注 |
|------|-----------|------|
| `can/` + `emm_v5/` | **T2** 收、**T4** 发 | P0「先转」 |
| `servo/` | **T6** | 仅 M/S 两路 |
| `button/` | **T8** 或 T9 5ms 节拍 | |
| `board_led/` | **T8** / 系统状态 | 与 `comm_led`（USB）分离 |
| VL53 | 新建 `bsp_vl53/`（后续） | 不用旧 `bsp_i2c` |

**明确不合并**：`Task/T5_Comm/comm_led.c` 继续独占 **`LED_USR`**（USB 会话指示）。

---

## 2. 底盘驱动：CAN Emm_V5 vs 本地 TIM 脉冲（对比）

现工程 **同时存在** 两套硬件引脚：

| 能力 | 引脚/外设 | 旧 BSP | 现 CubeMX |
|------|-----------|--------|-----------|
| 闭环步进驱动器 | CAN1 PD0/PD1 | `can_SendCmd` + `Emm_V5_*` | `hcan1` 已初始化，**缺 Filter/Start** |
| 脉冲/方向/使能 | TIM1 STP + DIR/EN | `Motor1~4` + `htim2/3/4/9` | **TIM1** + `STEPPER_STP_1~4` 等 |

### 2.1 Emm_V5 + CAN（**底盘首选，与 Plan 一致**）

| 优点 | 缺点 |
|------|------|
| 驱动器内闭环，不丢步；速度/位置反馈走 CAN | 依赖 TJA1050 与布线；需正确 Filter/波特率 |
| 与 Plan T2/T3/T4 架构一致（`S_VEL`、`Vel_Control`） | 旧代码大量 **阻塞等 CAN** → 必须改为 ISR + 队列 |
| 四轮 0x01–0x04 已确认 | RX 回调里 **回显发送** 必须删除 |

### 2.2 本地 TIM 脉冲 + DIR/EN（**现 Cube 有脚，旧 BSP 定时器不对**）

| 优点 | 缺点 |
|------|------|
| 主控完全掌握脉冲时序；适合 **伸缩臂对比实验**（`Servo_F` vs 步进） | 四轮开环脉冲 **不适合** 麦轮里程计主方案 |
| 可与 `Servo_F` 预留接口同一套「非 CAN」执行器思维 | 需重写绑定 **htim1**；与 Emm 同时接同一电机时会 **冲突** |
| 梯形加减速代码可留给 **臂部步进** | 振动大，Plan 要求与 IMU **运动节拍隔离** |

### 2.3 结论（本项目）

```text
底盘四轮：只用 Emm_V5 + CAN（0x01–0x04），不编 bsp_stepper_pwm 进 P0。
TIM1 STP/DIR/EN：保留给「伸缩臂步进 vs Servo_F」对比或副轴，P2 再动。
```

---

## 3. VL53L0X 数量（你的点云疑问）

| 方案 | 传感器数 | 适用 | 注意 |
|------|----------|------|------|
| **Plan 默认** | 4（前后左右） | 50Hz 全向防撞、倒车/横移盲区小 | I2C 地址 + XSHUT 逐一配置 |
| **精简** | 1 前向 或 2 前+侧 | 成本/布线简单；直线巡航为主 | 转弯/侧移时盲区大，需降速或靠 Pi 视觉补 |
| **「点云」感** | 1×VL53L0X + 舵机扫角 | 稀疏扫描点，**不是**真点云 | 刷新慢（~100–500ms/扇区），不适合 50Hz 紧急刹停 |
| **真分区测距** | 换 **VL53L5CX** 等 | 多 zone / 可出 depth | **另一颗芯片**，不能当 L0X 直接减数量替代 |

**建议路径**：Phase1 仍按 **至少 2 颗（前 + 后或前 + 侧）** 做硬防撞；是否从 4 减到 2，等你定赛道跑法（是否常倒车/横移）后再改 Cube XSHUT 与 Plan。Pi 视觉点云与 VL53 **分工不同**，不互相替换。

---

## 4. 舵机与 LED（已确认）

| 通道 | 用途 | 移植 |
|------|------|------|
| `SERVO_M` (TIM13) | 托盘 | `bsp_servo` 通道 1 |
| `SERVO_S` (TIM12) | 夹爪 | 通道 2 |
| `SERVO_F` (TIM14) | 与伸缩臂步进 **性能对比预留** | P2；默认不初始化 |
| `LED_USR` | USB 通讯 | **仅** `comm_led.c`，不动 BSP |
| 另外三颗灯 | 系统/模式指示 | `board_led/`；需在 Cube 补 GPIO 定义（**现 `main.h` 仅有 LED_USR**） |

旧 `bsp_led.c` 的 `LED_YH` 不在现工程 → 移植 `board_led` 前请提供 **三灯原理图符号名或引脚**。

---

## 5. P0 执行清单：先让车转（CAN 与电机操控分离）

### 5.1 `can/` 传输层

- [ ] `Core/Src/can.c`：`Filter` + `HAL_CAN_Start` + RX0 中断（现缺失）
- [ ] 从 `bsp_can.c` 迁入 `can_SendCmd`、`CAN_t`、`Can_Rx_buf`
- [ ] **删除** `HAL_CAN_RxFifo0MsgPendingCallback` 内 `HAL_CAN_AddTxMessage` 回显
- [ ] RX 回调只做：`GetRxMessage` → 入 **FreeRTOS 队列**（按 `ExtId` 拆 0x01–0x04）→ 置位通知

### 5.2 `emm_v5/` 协议层（纯操控，不含 HAL 收发实现）

- [ ] 从 `bsp_stepper.c` 拆出全部 `Emm_V5_*`、`SysParams_t`
- [ ] 发送统一走 `can_SendCmd`；接收 **禁止** `while + rt_thread_mdelay`
- [ ] 替换 `wait_and_validate_can_message` → `emm_v5_wait_response(timeout_ms)`（T2/T4 上下文）
- [ ] P0 验收 API：`Emm_V5_En_Control`、`Emm_V5_Vel_Control`（四轮 0x01–0x04）

### 5.3 Task 接线

- [ ] **T2**：CAN RX 解析 → `Queue_EncoderData`（速度 `S_VEL` / 0x35）
- [ ] **T4**：最小开环：固定 `vel` 四轮同向/麦轮组合 → 车能动
- [ ] **T3**：可仍占位；P0 只验证 T4 发令

### 5.4 CMake

- [ ] `add_subdirectory(BSP)` 或显式列出 `can/` + `emm_v5/` 源文件
- [ ] **不加入** `_legacy/`、`bsp_i2c`、`bsp_led.c`（旧路径）

### 5.5 验证

- [ ] RTT：`[T2] CAN RX id=0x0x` / `[T4] vel cmd`
- [ ] 实机：四轮 0x01–0x04 使能 + 低速 `Vel_Control` 5s 后停止
- [ ] （可选）workflow profile `can-motor-smoke`

---

## 6. P1 / P2（BSP 其余有用部分）

| 优先级 | 模块 | 内容 |
|--------|------|------|
| P1 | `servo/` | 仅 M/S；按 `tim.c` 重算 PWM 脉宽 |
| P1 | `button/` | `button_ticks` → TIM6 或软定时 5ms |
| P1 | `bsp_vl53/`（新建） | I2C1 + XSHUT；数量 2 或 4 待决策 |
| P2 | `board_led/` | 三灯 GPIO 定义后移植 |
| P2 | `_legacy` PWM | 仅伸缩臂/对比实验；绑 TIM1 + `STEPPER_*` |
| 弃用 | `bsp_fifo` | 用 FreeRTOS Queue |
| 弃用 | `bsp_i2c` INA219 | 现车无此器件 |

---

## 7. 待你补充（一项即可开工 board_led）

1. **三颗板载 LED** 在现原理图上的网络名 / GPIO（Cube 尚未生成宏）。  
2. **VL53 数量决策**：P1 用 **4 / 2 / 1** 哪档（与是否常倒车相关）。  

---

## 8. 变更记录

| 日期 | 说明 |
|------|------|
| 2026-05-26 | 根据团队确认：硬件以现工程为准；底盘 CAN 0x01–0x04；舵机 M/S；LED_USR 归 T5 |
