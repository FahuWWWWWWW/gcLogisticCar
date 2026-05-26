# 项目进度报告（Plan 对比实施）

> **分析日期**：2026-05-26（HWT101CT 已接 USART2；BSP 厂商资料已索引）  
> **对比基准**：`Plan/` 国特攻关方案（docs/00–05 + 阶段时间线 W1–W10+）  
> **实施基准**：`Task/`、`Hostcode/`、`workflow/`、CubeMX/HAL 工程  

---

## 1. 执行摘要

| 维度 | Plan 状态 | 工程现状 | 差距一句话 |
|------|-----------|----------|------------|
| 方案文档 | ✅ 完整（00–05 + 战术/标定） | 同仓 `Plan/` | 文档领先代码约 **1–2 个 Phase** |
| STM32 工程骨架 | 计划中的模块清单 | ✅ CubeMX + CMake + 9 Task 占位 | **壳已搭好** |
| 通讯链路 | USB-CDC + 全命令表 | ✅ 传输/会话稳定（6/6、DTR/LED）；❌ 未驱动执行 | **传输层 ~55%，命令执行 ~10%** |
| 底盘/里程计 | 00 文档 + Phase0 闭合 ≤5cm | ❌ T1–T4 仅 `osDelay` | **核心算法未落地** |
| 路径/视觉/抓放 | 01–03 在 Pi+STM32 分工 | ❌ 无 `Hostcode/Vision` 等 | **上位机仅 Comm 验证** |
| 机械/展开 | 05 方案已定 | ⚠️ 软件无展开状态机 | 依赖硬件队并行 |
| 自动化验证 | 未写在旧 Snapshot | ✅ `validate.ps1` 双 Profile PASS | **领先旧 Plan 快照** |
| 团队流程 | — | ✅ GitLab + `TEAM_DEVELOPMENT_GUIDE` + QA | 需按 Goal 节奏执行 |

**当前所处 Plan 阶段（估算）**：介于 **Phase 0 后半**（工程骨架 + 通讯冒烟）与 **Phase 1 起点**（里程计/大循环未开始）之间。

**旧快照说明**：`Plan/docs/PROJECT-STATUS-SNAPSHOT.md` 写「待创建 CubeMX」已过时；以本文为准。

---

## 2. Plan 阶段时间线 vs 实际进度

Plan 来源：[`Plan/README.md`](../Plan/README.md) §5。

| Plan 阶段 | 周次 | 里程碑（Plan） | 2026-05-26 实际 | 判定 |
|-----------|------|----------------|-----------------|------|
| **Phase 0** | W1–W2 | 机械定型；里程计 1×1m 闭合 ≤5cm | 固件骨架 + **USB-CDC 联调闭环**（`pi-host-usb` 6/6、DTR/LED）；**无**融合/闭合测试 | 🟡 进行中（软侧通讯子项可验收） |
| **Phase 1** | W3–W4 | 任务码 + 大循环静态成功率 ≥80% | 未开始（无扫码/规划/巡航集成） | 🔴 未开始 |
| **Phase 2** | W5–W6 | 动态抓取 ≥90%；1 环放置 ≥70% | 未开始 | 🔴 未开始 |
| **Phase 3** | W7–W8 | 码垛 ≥90%；障碍抽签 ≥80% | 未开始 | 🔴 未开始 |
| **Phase 4** | W9–W10 | 两次跑分 ≥90 分；50 次零故障 | 未开始 | 🔴 未开始 |
| **Phase 5** | W11+ | 决赛创新实践 | 未开始 | ⚪ 远期 |

---

## 3. 分模块对照表（Plan 文档 → 代码）

### 3.1 总览矩阵

| Plan 模块 | 文档路径 | 计划核心能力 | 对应 Task / Hostcode | 完成度 | 说明 |
|-----------|----------|--------------|----------------------|--------|------|
| **00 里程计** | `docs/00-chassis-odometry/` | FK + 互补滤波 + 打滑检测 | T1/T2/T3 | **10%** | **IMU 已接线**；驱动未写 |
| **01 路径规划** | `docs/01-chassis-path-planning/` | A* + Pure Pursuit + VL53 + IBVS | T7 + Pi | **0%** | T7 占位；无 Pi 规划代码 |
| **02 动态抓取** | `docs/02-vision-dynamic-grasping/` | Kalman + 抓取窗 | Pi 视觉 + T6 | **0%** | 仓库无视觉 Hostcode |
| **03 精准放置码垛** | `docs/03-precision-placement-stacking/` | IBVS + 力位混合 + 码垛验证 | T6 + Pi | **0%** | T6 占位；dispatch 仅 ACK |
| **04 通信协议** | `docs/04-rtos-comm-protocol/` | 帧协议 + 命令执行 + 50Hz EVT_POSE | T5 + `Hostcode/Comm` | **45%** | 传输层见 §3.2；执行层未动 |
| **05 机械部署** | `docs/05-mechanical-deployment/` | 折叠/重心/偏摆臂机构 | 机械 + 少量 GPIO | **文档✅ / 实机?** | 需硬件队确认 Phase0 |
| **工程设施** | — | — | `workflow/`、Git、QA | **70%** | 见 §3.3 |

完成度定义：**0%** 无实现 · **5–20%** 骨架/日志 · **40%** 可联调单点 · **70%** 子系统可验收 · **100%** 达到 Plan 指标。

---

### 3.2 模块 04 通信（当前最强项）

**分层完成度（2026-05-26）**

| 层次 | 完成度 | 说明 |
|------|--------|------|
| USB-CDC 传输与会话 | **~70%** | DTR `wValue`、开闭串口 LED、Send 与会话解耦；见 QA 归纳 |
| 帧协议 + 冒烟应答 | **~90%** | 解析/CRC/PING-PONG/6×ACK |
| 命令驱动整车 | **~10%** | dispatch 仍 ACK，队列未接线 |

| Plan 要求 | 实现状态 | 位置 |
|-----------|----------|------|
| 帧格式 AA55 + CRC16 | ✅ | `pi_protocol.c` |
| 状态机解析 | ✅ | `RPI_Proto_ProcessByte` |
| 命令字 0x10–0x41 定义 | ✅ | `pi_protocol.h` |
| PING → PONG 0x90 | ✅ | `pi_protocol_dispatch.c` |
| USB 开闭串口 / DTR 语义 | ✅ | `usbd_cdc_if.c`、`usb_cdc_interface.c` |
| 主机会话 LED（`LED_USR`） | ✅ | `comm_led.c`；与 Send 解耦 |
| 联调经验文档 | ✅ | [`Task/T5_Comm/QA/USB-CDC-LED-SESSION-LESSONS.md`](../Task/T5_Comm/QA/USB-CDC-LED-SESSION-LESSONS.md) |
| 其它命令 **执行** | ❌ 仅 `SendACK` + RTT 打印 | `pi_protocol_dispatch.c` |
| MOV/ARM → T4/T6/T7 队列 | ❌ | `Queue_*` 在 `freertos.c` 未接入 Task |
| EVT_POSE 50Hz | ❌ | 无 `RPI_Proto_SendEvent` 周期任务 |
| EVT_FAULT / ARM_DONE | ❌ | — |
| Pi Python 库 | ✅ 验证脚本 | `Hostcode/Comm/rpi_*.py` |
| 自动化 6/6 + RTT | ✅ 稳定 | `workflow/profiles/pi-host-usb.json`；曾修 0/6 与会话 tick |

**结论**：**「能稳定对话」**（含 PC 串口助手/XCOM DTR）已验收；**「能指挥整车」**仍依赖 P0（T3 + dispatch 队列 + EVT_POSE）。

**近期已关闭的联调项**（详见 `Task/T5_Comm/QA/`）：

- 主机会话超时 + `g_cdc_connected` 挡住 `USB_CDC_Send` → 主机 0/6 超时  
- `SET_CONTROL_LINE_STATE` 未读 Setup **wValue** → 关端口 LED 不灭 / DTR 勾选无效  
- 上电枚举 Line Coding 误亮 LED；RX-only 超时误灭  

---

### 3.3 已完成的工程能力（Plan 未单独成章）

| 能力 | 证据 |
|------|------|
| CMake + Ninja Debug 构建 | `CMakeLists.txt`、`build/Debug/` |
| 9 个 FreeRTOS 任务 + Cube 转发 | `Core/Src/freertos.c`、`Task/*` |
| USB CDC 双任务收发 + 主会话 LED | `T5_Comm`、`usb_cdc_interface.c`、`usbd_cdc_if.c` |
| T5 联调经验总览（DTR/LED/Send） | `Task/T5_Comm/QA/USB-CDC-LED-SESSION-LESSONS.md` |
| Profile 驱动验证流水线 | `workflow/lib/Workflow.ps1` |
| 联调问题库（3 篇 QA + 索引） | `Task/T5_Comm/QA/`、`Task/QA_WORKFLOW.md` |
| GitLab 托管 + 团队指南 | `TEAM_DEVELOPMENT_GUIDE.md` |

---

### 3.4 各 Task 代码实况（2026-05-26）

| Task | Plan 职责 | 当前代码 | 状态 |
|------|-----------|----------|------|
| T1_IMU_Rx | HWT101 100Hz | `bsp_imu` DMA+IDLE → `Queue_IMURawData` + RTT 200ms | ✅ **`imu-smoke` PASS**（2026-05-27，109 行 RTT） |
| T2_Encoder_Rx | CAN 轮速 Emm_V5 | 空循环 | 🔴 待实现 |
| T3_Odometry | 融合 + 积分 | 空循环 | 🔴 **P0 阻塞项** |
| T4_Chassis_Ctrl | 麦轮 IK/PID | 空循环 | 🔴 依赖 T3 |
| T5_Comm | USB + 协议 | RX/TX + 协议 + **会话/LED 已验收**；dispatch 仍 ACK | 🟢 传输 / 🟡 业务 |
| T6_Arm_Ctrl | 臂/爪/伸缩 | 空循环 | 🔴 P1：见 §3.5 |
| T7_Path_Exec | 路径跟踪 + 测距 | 空循环 | 🔴 依赖 T3/T4；VL53 先 1 后 4 |
| T8_Display | OLED/任务码 | 空循环 | 🔴 |
| T9_Watchdog | 心跳/故障 | 空循环 | 🔴 |

CubeMX 已为 **VL53 XSHUT×4** 等留有引脚（`gpio.c`），但 **无** `Task` 级驱动与测距逻辑。

---

### 3.5 执行器与 BSP（硬件已确认，2026-05-26）

> 详表与移植阶段：**[`BSP/README.md`](../BSP/README.md)** §0、§5–7。

| 节点 | 机构 | 实车 | 软件阶段 |
|------|------|------|----------|
| 0x01–0x04 | 麦轮 | Emm CAN | **P0** — `can/` + `emm_v5/`，T2/T4 |
| 0x05 | 臂云台转向 | Emm CAN | **P1** — T6 位置模式 |
| 0x06 | 直线模组升降 | Emm CAN | **P1** — T6 位置 + 回零 |
| 0x07 | 伸缩（备选） | 未接线 | P2 — 与 Servo_F 二选一 |
| Servo_F | **伸缩（当前）** | TIM14 | **P1** — 角→mm 标定 + 缩限位 |
| Servo_M / S | 托盘 / 夹爪 | TIM13/12 | **P1** — `bsp_servo` |
| LED_USR | USB 指示 | GPIO | ✅ T5 `comm_led` |
| 其它板载 LED | — | **无** | 不移植 `bsp_led` |
| VL53L0X ×4 | 防撞 | I2C1 | **P1 先 1 颗**验证 → 再扩 4 |
| **HWT101CT** | 航向 IMU | **USART2** PD5/PD6，115200 | **已接线** → `imu-smoke` 验收 P0-1 |

**BSP 仓库状态**：`bsp_imu`、`bsp_ringbuffer`(lwrb)、`bsp_can`、`X_V2`、`bsp_delay`、`bsp_fifo` **已进 CMake**；T3 尚未消费 IMU 队列。

---

## 4. 差距分析（为何卡在 Phase 0/1 交界）

```text
Plan 假设链：  里程计可信 → 巡航可跑 → Pi 发 MOV_CRUISE_TO → 视觉 IBVS → 臂抓放
当前断点：      T3 未实现 ────────────────────┘
                T5 dispatch 只 ACK、未投递队列 ─┘
（已消除）      USB 传输/LED 不再阻塞 Pi 侧 6/6 验证
```

1. **算法文档在 Plan，代码仍在「任务壳」**：`00-chassis-odometry/05-simple-fk-implementation.md` 未移植进 `T3_Odometry.c`。  
2. **协议与执行解耦未完成**：`04-rtos-comm-protocol` 要求命令驱动状态机，现仅有协议外壳。  
3. **Pi 侧能力不平衡**：`Hostcode/Comm` 成熟，**无** `Hostcode/Vision`、`Hostcode/Planning` 对应 01/02/03。  
4. **验证范围偏通讯**：`pi-host-usb` PASS 仅覆盖协议冒烟与 CDC 链路；**不能**代表 Phase1+ 赛规指标（闭合误差、1 环命中率等）。  
5. **T5 传输层已收敛**：后续精力应从「串口/LED 联调」转向 **T3 + EVT_POSE + dispatch 队列**（见 P0）。

---

## 5. 下一步做什么（技术路线，按优先级）

与 [`ENGINEERING_MANAGEMENT.md`](ENGINEERING_MANAGEMENT.md) 中 Sprint 一致；此处为技术拆解。

### 当前一周（双轨并行）

**轨 A — IMU（你已接线，建议先做）**

| 顺序 | 工作项 | 产出 / 验收 |
|------|--------|-------------|
| **A1** | 确认接线：模块 **TX→PD6(RX)**、**RX→PD5(TX)**、共地、115200 | 串口助手可见连续 HEX |
| **A2** | `Task/T1_IMU_Rx`：`huart2` + DMA 环形收 + IDLE 帧切分 | ✅ 已实现（`bsp_imu.c`） |
| **A3** | 解析 **0x55 0x52/0x53** 帧 → `yaw_deg`、`gyro_z_dps` | ✅ RTT `[T1] yaw=`；实机 `imu-smoke` |
| **A4** | 写入 `Queue_IMURawData`（12 字节/条，见 `freertos.c`） | ✅ T1 入队；T3 待接 |

**轨 B — 底盘 CAN（电机总线就绪后）**

| 顺序 | 工作项 | 产出 / 验收 |
|------|--------|-------------|
| **B1** | `can.c`：Filter + `HAL_CAN_Start` + RX0 中断 | 可见 CAN 收帧 |
| **B2** | `BSP/can/` + `emm_v5/` 进 CMake（对照 [`BSP/README.md`](../BSP/README.md) §8 `X_V2` 速度帧） | 编译通过 |
| **B3** | T4 试转：0x01–0x04 `En` + 低速 `Vel_Control` | 四轮转 5s 后停 |
| **B4** | T2：异步 0x35 → `Queue_EncoderData` | 手推有速度 |

完成 **A3** 或 **B3** 任一即可开 Sprint 1 周末验收；理想情况 **A4 + B4** 后接 T3 融合。

### P0 — 打通「数据 → 位姿 → 协议」（2–3 周，Phase 0 闭环）

| 序号 | 工作项 | Plan 依据 | 产出 / 验收 |
|------|--------|-----------|-------------|
| P0-0 | BSP `can/` + `emm_v5/` 移植 + CMake | [`BSP/README.md`](../BSP/README.md) §5 | 编译通过 + ③ 验收 |
| P0-1 | HWT101CT @ **USART2** + `T1` → `Queue_IMURawData` | 00 §4.4 | `.\workflow\scripts\validate.ps1 -Profile imu-smoke` PASS |
| P0-2 | Emm_V5 CAN 速度反馈 + `T2` → `Queue_EncoderData` | 00、Snapshot | 四轮速度有效 |
| P0-3 | 移植简易 FK/互补滤波到 `T3` | `05-simple-fk-implementation.md` | 1×1m 闭合 ≤5cm（手测记录进 QA） |
| P0-4 | `pi_protocol_dispatch`：`MOV_*`/`SYS_RESET_POSE` 投递 `Queue_OdomCmd` 等 | `04-rtos-comm-protocol` | Pi 发 0x20 后 T4/T7 有日志动作 |
| P0-5 | 周期 `EVT_POSE`（50Hz）从 T3 经 T5 发出 | 04 §4.3.2 | `rpi_proto` 或新脚本可收 0x60 |
| P0-6 | 新增 workflow Profile `odom-smoke`（可选 RTT 模式字） | workflow 惯例 | `validate.ps1` PASS |

### P1 — Phase 1 最小大循环（3–4 周）

| 序号 | 工作项 | Plan 依据 | 验收 |
|------|--------|-----------|------|
| P1-1 | T4 麦轮 IK + 速度环；`MOV_VEL`/`MOV_STOP` 真执行 | 00、01 | 直线/横移 0.5m 可复现 |
| P1-2 | T7 接收航点队列 + Pure Pursuit 简化版 | 01 | `MOV_CRUISE_TO` 到点 ±50mm |
| P1-3a | VL53L0X **单颗**（`XSHUT_0`）驱动 + 读距 RTT | 01 §1.3.4 | 挡板距离合理 |
| P1-3b | 扩为 **四向** + 紧急减速 | 01 §1.3.4 | 挡板 20cm 内减速 |
| P1-3c | T6：`Servo_F` 伸缩标定 + 0x05/0x06 回零 | 05 偏摆臂 | 伸缩/升降各走一次 |
| P1-4 | `Hostcode/Planning` 占位：发 3 个航点序列脚本 | 01、08 战术 | PC 脚本跑通一段路径 |
| P1-5 | GM65/任务码 → `DISP_TASKCODE` + T8 | Phase1 | 屏上可见任务码 |

### P2 — Phase 2/3 抓放与视觉（并行于机械）

| 序号 | 工作项 | Plan 依据 |
|------|--------|-----------|
| P2-1 | `Hostcode/Vision`：圆环/物料检测原型 | 02、03 |
| P2-2 | T6 臂状态机 + `ARM_*` 非 ACK | 03、06-arm-extension |
| P2-3 | Pi IBVS 发 `MOV_SERVO_ERR` 闭环 | 01 §1.2 阶段2 |
| P2-4 | 动态转盘抓取联调 | 02 |
| P2-5 | 码垛三验证 + `EVT_BATCH_DONE` | 03 |

### 不建议现在做

- 上 EKF 替代互补滤波（Plan 标明后期升级）  
- 全面 A* 栅格在 Pi（先 Pure Pursuit + 少量航点）  
- GitLab Shared Runner / 云端 CI（团队已决定不用）

---

## 6. 建议阅读与实施顺序（对齐 Plan README）

1. **本周优先**：§5 **轨 A** A1–A4（HWT101 已接线）  
2. **本周并行**：§5 **轨 B** B1–B3（CAN 让车转）；厂商例程见 `BSP/README.md` §8  
3. **轨 A+B 后**：`05-simple-fk-implementation.md` → `T3` 读 IMU 队列 + 轮速队列  
4. **下周**：`04-rtos-comm-protocol` §4.3 → `EVT_POSE`；臂/VL53 仍 P1

---

## 7. 进度可视化

```text
文档 Plan ████████████████████  ~95%
工程骨架 ████████░░░░░░░░░░░░  ~40%
通讯协议 █████████░░░░░░░░░░░  ~45%  （传输/会话 ~70%，命令执行 ~10%）
底盘里程 ██░░░░░░░░░░░░░░░░░░  ~10%  （IMU 已接线）
路径规划 ░░░░░░░░░░░░░░░░░░░░  ~0%
视觉抓放 ░░░░░░░░░░░░░░░░░░░░  ~0%
赛规全流程 ░░░░░░░░░░░░░░░░░░░  ~0%
```

---

## 8. 更新记录

| 日期 | 变更 |
|------|------|
| 2026-05-26 | 首版：对比 Plan vs gcLogisticCar 实施态，定义 P0–P2 |
| 2026-05-26 | T5：USB-CDC 会话/DTR/LED 联调闭环；`pi-host-usb` 6/6 稳定；QA 归纳 `USB-CDC-LED-SESSION-LESSONS.md`；模块 04 完成度 35%→45% |
| 2026-05-26 | 执行器表：0x05 云台、0x06 升降、伸缩实车 Servo_F；VL53 先 1 后 4；无板载三 LED；§3.5 + §5 当前一周 |
| 2026-05-26 | HWT101CT 接 USART2；§5 拆轨 A(IMU)/B(CAN)；`BSP/README.md` §8 厂商资料 |

*下次更新时请修改 §2 阶段判定、§3 完成度百分比，并在 §8 追加一行。*
