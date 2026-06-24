# 项目进度报告（Plan 对比实施）

> **分析日期**：2026-06-20（T8 串口屏驱动验收）
> **上次更新**：2026-06-20（**T8 Display HMI 串口屏驱动验收**：UART5 淘晶驰 TJC 驱动完整实现；按键→QR 扫码→数字显示→屏幕确认闭环；帧解码 `0x55` 头/单 `0xFF` 尾；上电握手 `0x00 0xFF×3` + `bkcmd=3` + `sleep=0`；`recmod` 配置后数字控件正常修改；QR 队列 T10→T8 互通）
> **对比基准**：`Plan/` 国特攻关方案（docs/00–05 + 阶段时间线 W1–W10+）
> **实施基准**：`Task/`、`Hostcode/`、`workflow/`、CubeMX/HAL 工程

---

## 1. 执行摘要

| 维度           | Plan 状态                    | 工程现状                                                                                      | 差距一句话                                                           |
| -------------- | ---------------------------- | --------------------------------------------------------------------------------------------- | -------------------------------------------------------------------- |
| 方案文档       | ✅ 完整（00–05 + 战术/标定） | 同仓 `Plan/`                                                                                  | 文档领先代码约 **1–2 个 Phase**                                      |
| STM32 工程骨架 | 计划中的模块清单             | ✅ CubeMX + CMake + 10 Task 占位                                                              | **壳已搭好**                                                         |
| 通讯链路       | USB-CDC + 全命令表           | ✅ 传输稳定；🟡 `MOV_VEL`/`MOV_STOP`/`E-STOP`/`RESET_POSE` 已同步调 T4/T3；❌ 无 `EVT_POSE` | **传输 ~70%，命令执行 ~35%**                                       |
| 底盘/里程计    | 00 文档 + Phase0 闭合 ≤5cm   | ✅ T3 互补滤波 + FK + **C1–C5 标定**（`ODOM_TRACK_SCALE=4.094`）；T4 IK + C5 尺量闭合 **PASS**；方形路径为航向演示 | **Phase0 里程计指标已验收** |
| 路径/视觉/抓放 | 01–03 在 Pi+STM32 分工       | ❌ 无 `Hostcode/Vision` 等                                                                    | **上位机仅 Comm 验证**                                               |
| 机械/展开      | 05 方案已定                  | ⚠️ 软件无展开状态机                                                                           | 依赖硬件队并行                                                       |
| 自动化验证     | 未写在旧 Snapshot            | ✅ `can-emm-api` + **`can-four-motor-probe` / `can-motor-drive` / `can-four-motor-mmcl`** PASS | **底盘台架三门禁 2026-05-31**                                        |
| 团队流程       | —                            | ✅ GitLab + `TEAM_DEVELOPMENT_GUIDE` + QA                                                     | 需按 Goal 节奏执行                                                   |

**当前所处 Plan 阶段（估算）**：**Phase 1 入口** — Phase0 标定 **C1–C5 已完成**（尺量闭合 Δx=2 cm、Δy=0.4 cm；边长偏差 +1.3～+5.1 cm）→ 主战场 **`MOV_VEL` 闭环 / `EVT_POSE` / T7 航点**。

**旧快照说明**：`Plan/docs/PROJECT-STATUS-SNAPSHOT.md` 写「待创建 CubeMX」已过时；以本文为准。

---

## 2. Plan 阶段时间线 vs 实际进度

Plan 来源：[`Plan/README.md`](../Plan/README.md) §5。

| Plan 阶段   | 周次   | 里程碑（Plan）                  | 2026-05-26 实际                                                                                                                         | 判定                                   |
| ----------- | ------ | ------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------- |
| **Phase 0** | W1–W2  | 机械定型；里程计 1×1m 闭合 ≤5cm | USB-CDC 6/6；IMU PASS；CAN/Emm 台架 PASS；**C1–C5 标定**（几何 R/L/W、C2 漂移、C4 `eps_v`、**C5 尺量闭合 PASS**）；方形路径 RTT 验收 | ✅ **Phase0 软件指标达标** |
| **Phase 1** | W3–W4  | 任务码 + 大循环静态成功率 ≥80%  | `MOV_VEL` 已接 T4；**待** `EVT_POSE` 50Hz、T7 航点、Pi 战术脚本                                                                               | 🟡 **已启动**                          |
| **Phase 2** | W5–W6  | 动态抓取 ≥90%；1 环放置 ≥70%    | 未开始                                                                                                                                  | 🔴 未开始                              |
| **Phase 3** | W7–W8  | 码垛 ≥90%；障碍抽签 ≥80%        | 未开始                                                                                                                                  | 🔴 未开始                              |
| **Phase 4** | W9–W10 | 两次跑分 ≥90 分；50 次零故障    | 未开始                                                                                                                                  | 🔴 未开始                              |
| **Phase 5** | W11+   | 决赛创新实践                    | 未开始                                                                                                                                  | ⚪ 远期                                |

---

## 3. 分模块对照表（Plan 文档 → 代码）

### 3.1 总览矩阵

| Plan 模块           | 文档路径                                | 计划核心能力                      | 对应 Task / Hostcode | 完成度             | 说明                                                                             |
| ------------------- | --------------------------------------- | --------------------------------- | -------------------- | ------------------ | -------------------------------------------------------------------------------- |
| **00 里程计**       | `docs/00-chassis-odometry/`             | FK + 互补滤波 + 打滑检测          | T1/T2/T3             | **~85%**           | C1–C5 完成；`ODOM_TRACK_SCALE=4.094`；C5 尺量闭合 PASS；见 `CALIBRATION_LOG.md` |
| **01 路径规划**     | `docs/01-chassis-path-planning/`        | A\* + Pure Pursuit + VL53 + IBVS  | T7 + Pi              | **15%**            | **VL53L0X 单颗测距已验收**；T7 占位；无 Pi 规划代码                              |
| **02 动态抓取**     | `docs/02-vision-dynamic-grasping/`      | Kalman + 抓取窗                   | Pi 视觉 + T6         | **0%**             | 仓库无视觉 Hostcode                                                              |
| **03 精准放置码垛** | `docs/03-precision-placement-stacking/` | IBVS + 力位混合 + 码垛验证        | T6 + Pi              | **0%**             | T6 占位；dispatch 仅 ACK                                                         |
| **04 通信协议**     | `docs/04-rtos-comm-protocol/`           | 帧协议 + 命令执行 + 50Hz EVT_POSE | T5 + `Hostcode/Comm` | **~55%**           | `MOV_*`/`RESET_POSE` 已调 T4/T3；缺 `EVT_POSE` 周期上报                          |
| **05 机械部署**     | `docs/05-mechanical-deployment/`        | 折叠/重心/偏摆臂机构              | 机械 + 少量 GPIO     | **文档✅ / 实机?** | 需硬件队确认 Phase0                                                              |
| **工程设施**        | —                                       | —                                 | `workflow/`、Git、QA | **75%**            | 新增 `can-emm-api` / `can-motor-drive` Profile                                   |

完成度定义：**0%** 无实现 · **5–20%** 骨架/日志 · **40%** 可联调单点 · **70%** 子系统可验收 · **100%** 达到 Plan 指标。

---

### 3.2 模块 04 通信（当前最强项）

**分层完成度（2026-05-26）**

| 层次               | 完成度   | 说明                                                    |
| ------------------ | -------- | ------------------------------------------------------- |
| USB-CDC 传输与会话 | **~70%** | DTR `wValue`、开闭串口 LED、Send 与会话解耦；见 QA 归纳 |
| 帧协议 + 冒烟应答  | **~90%** | 解析/CRC/PING-PONG/6×ACK                                |
| 命令驱动整车       | **~35%** | `MOV_VEL`/`STOP`/`E-STOP`→`Chassis_*`；`RESET_POSE`→`OdomState`；无队列/EVT |

| Plan 要求                 | 实现状态                   | 位置                                                                                                  |
| ------------------------- | -------------------------- | ----------------------------------------------------------------------------------------------------- |
| 帧格式 AA55 + CRC16       | ✅                         | `pi_protocol.c`                                                                                       |
| 状态机解析                | ✅                         | `RPI_Proto_ProcessByte`                                                                               |
| 命令字 0x10–0x41 定义     | ✅                         | `pi_protocol.h`                                                                                       |
| PING → PONG 0x90          | ✅                         | `pi_protocol_dispatch.c`                                                                              |
| USB 开闭串口 / DTR 语义   | ✅                         | `usbd_cdc_if.c`、`usb_cdc_interface.c`                                                                |
| 主机会话 LED（`LED_USR`） | ✅                         | `comm_led.c`；与 Send 解耦                                                                            |
| 联调经验文档              | ✅                         | [`Task/T5_Comm/QA/USB-CDC-LED-SESSION-LESSONS.md`](../Task/T5_Comm/QA/USB-CDC-LED-SESSION-LESSONS.md) |
| `MOV_VEL` / `MOV_STOP` / `MOV_ESTOP` | 🟡 同步调 T4 | `pi_protocol_dispatch.c` → `Chassis_SetVelocity` / `Chassis_EStop`                                    |
| `SYS_RESET_POSE`          | 🟡 调 T3                   | `OdomState_RequestReset` + RTT 打印                                                                   |
| 其它命令 **执行**         | ❌ 仍 ACK                   | `MOV_CRUISE_TO`、ARM 系列未接                                                                         |
| MOV/ARM → 任务队列        | ❌                         | `Queue_*` 在 `freertos.c` 未接入（当前在 dispatch 上下文直接调）                                        |
| EVT_POSE 50Hz             | ❌                         | 无 `RPI_Proto_SendEvent` 周期任务                                                                     |
| EVT_FAULT / ARM_DONE      | ❌                         | —                                                                                                     |
| Pi Python 库              | ✅ 验证脚本                | `Hostcode/Comm/rpi_*.py`                                                                              |
| 自动化 6/6 + RTT          | ✅ 稳定                    | `workflow/profiles/pi-host-usb.json`；曾修 0/6 与会话 tick                                            |

**结论**：**「能稳定对话」**（含 PC 串口助手/XCOM DTR）已验收；**「能指挥整车」**仍依赖 P0（T3 + dispatch 队列 + EVT_POSE）。

**近期已关闭的联调项**（详见 `Task/T5_Comm/QA/`）：

- 主机会话超时 + `g_cdc_connected` 挡住 `USB_CDC_Send` → 主机 0/6 超时
- `SET_CONTROL_LINE_STATE` 未读 Setup **wValue** → 关端口 LED 不灭 / DTR 勾选无效
- 上电枚举 Line Coding 误亮 LED；RX-only 超时误灭

---

### 3.3 已完成的工程能力（Plan 未单独成章）

| 能力                            | 证据                                                                                                |
| ------------------------------- | --------------------------------------------------------------------------------------------------- |
| CMake + Ninja Debug 构建        | `CMakeLists.txt`、`build/Debug/`                                                                    |
| 9 个 FreeRTOS 任务 + Cube 转发  | `Core/Src/freertos.c`、`Task/*`                                                                     |
| USB CDC 双任务收发 + 主会话 LED | `T5_Comm`、`usb_cdc_interface.c`、`usbd_cdc_if.c`                                                   |
| T5 联调经验总览（DTR/LED/Send） | `Task/T5_Comm/QA/USB-CDC-LED-SESSION-LESSONS.md`                                                    |
| Profile 驱动验证流水线          | `workflow/lib/Workflow.ps1`                                                                         |
| CAN/Emm 自动化矩阵              | `can-emm-api.json`、`emm_api_test.c`、[`EMM_API_TEST.md`](../Task/T2_Encoder_Rx/QA/EMM_API_TEST.md) |
| CAN 硬件冒烟与排障 QA           | `Task/T2_Encoder_Rx/QA/CAN-*.md`                                                                    |
| 联调问题库（3 篇 QA + 索引）    | `Task/T5_Comm/QA/`、`Task/QA_WORKFLOW.md`                                                           |
| GitLab 托管 + 团队指南          | `TEAM_DEVELOPMENT_GUIDE.md`                                                                         |

---

### 3.4 各 Task 代码实况（2026-05-26）

| Task            | Plan 职责       | 当前代码                                                                                          | 状态                          |
| --------------- | --------------- | ------------------------------------------------------------------------------------------------- | ----------------------------- |
| T1_IMU_Rx       | HWT101 100Hz    | `bsp_imu` DMA+IDLE+双缓冲；软件零点（静止 Δ 判定→20 帧；KEY_USR 1s）；`Queue_IMURawData` 低频入队 | ✅ **`imu-smoke` PASS**       |
| T2_Encoder_Rx   | CAN 轮速 Emm_V5 | **冒烟**：1s 读 0x01 `S_VBUS`；`bsp_can` 统计 tx/rx；**S_VEL/S_CPOS 已实现**                      | ✅ **探测完成 + 轮速读取**    |
| T3_Odometry     | 融合 + 积分     | 100Hz IMU+轮速；**C1–C5 标定**（R/L/W、`eps_v=0.044`、`ODOM_TRACK_SCALE=4.094`）；C5 尺量闭合 PASS | ✅ **Phase0 里程计验收** |
| T4_Chassis_Ctrl | 麦轮 IK/PID     | `chassis_drive` / `chassis_bench` / **`chassis_calib`**（C4/C5）/ `chassis_square_path`；Pi `MOV_VEL` 已可达 | 🟢 **IK+标定 OK**；巡航闭环待 T7 |
| T5_Comm         | USB + 协议      | RX/TX + 协议 + **会话/LED 已验收**；dispatch 仍 ACK                                               | 🟢 传输 / 🟡 业务             |
| T6_Arm_Ctrl     | 臂/爪/伸缩      | 空循环                                                                                            | 🔴 P1：见 §3.5                |
| T7_Path_Exec    | 路径跟踪 + 测距 | **VL53L0X 单颗驱动验收**：bitbang I2C、Pololu 初始化/标定/连续测距、`-20 mm` 偏移校正、RTT Terminal 10 实时打印 | 🟢 **VL53 单颗 OK**；航点跟踪待 T3/T4 |
| T8_Display      | OLED/任务码     | **HMI 串口屏驱动完整实现**：UART5 115200 + TJC 淘晶驰协议；RX 帧解码 `0x55` 头/单 `0xFF` 尾；TX ASCII 指令 + `0xFF×3`；按钮 `55 01 FF` 启动；QR 队列 T10→T8 互通；发送 `n0.val=1` 数字 + `t0.txt="OK"`；等待屏幕确认 `55 AA FF`；3s 超时容错；上电握手 `0x00 0xFF×3` + 300ms 延时；`bkcmd=3` + `sleep=0` | ✅ **全流程闭环验收** |
| T9_Watchdog     | 心跳/故障       | 空循环                                                                                            | 🔴                            |
| T10_GM65_Scan  | 二维码扫描      | GM65 UART 驱动；原始帧 RTT 日志；`+` 号替换问题排查结束（二维码生成端问题）；BSP 层新增 CRC-16/WriteZoneBit/SaveEEPROM/ResetToDefaults；**QR 队列 T8 互通** | ✅ **扫描+解码验收** |

CubeMX 已为 **VL53 XSHUT×4** 留有引脚（`gpio.c`）；`Task/T7_Path_Exec` 已集成 `BSP/bsp_vl53l0x.c` Pololu 驱动，单颗 `XSHUT_0` 连续测距并 RTT 输出。四向扩展待后续。

---

### 3.5 执行器与 BSP（硬件已确认，2026-05-26）

> 详表与移植阶段：**[`BSP/README.md`](../BSP/README.md)** §0、§5–7。

| 节点         | 机构             | 实车                       | 软件阶段                           |
| ------------ | ---------------- | -------------------------- | ---------------------------------- |
| 0x01–0x04    | 麦轮             | Emm CAN                    | **P0** — `can/` + `emm_v5/`，T2/T4 |
| 0x05         | 臂云台转向       | Emm CAN                    | **P1** — T6 位置模式               |
| 0x06         | 直线模组升降     | Emm CAN                    | **P1** — T6 位置 + 回零            |
| 0x07         | 伸缩（备选）     | 未接线                     | P2 — 与 Servo_F 二选一             |
| Servo_F      | **伸缩（当前）** | TIM14                      | **P1** — 角→mm 标定 + 缩限位       |
| Servo_M / S  | 托盘 / 夹爪      | TIM13/12                   | **P1** — `bsp_servo`               |
| LED_USR      | USB 指示         | GPIO                       | ✅ T5 `comm_led`                   |
| 其它板载 LED | —                | **无**                     | 不移植 `bsp_led`                   |
| VL53L0X ×4   | 防撞             | I2C1                       | **P1 先 1 颗**验证 → 再扩 4        |
| **HWT101CT** | 航向 IMU         | **USART2** PD5/PD6，115200 | **已接线** → `imu-smoke` 验收 P0-1 |

**BSP 仓库状态**：`bsp_imu`、`bsp_ringbuffer`(lwrb)、`bsp_can`、`BSP/ZDT_Lib`（`bsp_Emm_Lib` + `bsp_X_Lib`）、`bsp_delay` **已进 CMake**；**已移除** `BSP/X_V2/`；T2/T4 经 `bsp_zdt_motor.h` / Emm V5 API 发 CAN。

**IMU 要点（2026-05-26）**：0x53 航向 byte6–7；0x52 用 **Wy@4–5**；上电/按键 **先判静止再采 20 帧**（yaw+gz 对称）；`imu-gyro-calibrate.ps1` 可选标定。

---

## 4. 差距分析（为何卡在 Phase 0/1 交界）

```text
Plan 假设链：  里程计可信 → 巡航可跑 → Pi 发 MOV_CRUISE_TO → 视觉 IBVS → 臂抓放
当前断点：      无 EVT_POSE 50Hz ────────────┐
                T7 无航点跟踪 ─────────────┤
                MOV_CRUISE_TO / ARM 未接 ──┘
（已消除）      Phase0 闭合；USB/CAN 台架；MOV_VEL 直调 T4
```

1. ~~**里程计缺 Plan 核心算法**~~：互补滤波 + 打滑门限 + **C5 尺量 1×1m 闭合** 已验收（2026-05-26）。
2. ~~**里程计指标**~~：C2 静止漂移、C4 `eps_v`、C5 闭合（尺量 Δx=2 cm / Δy=0.4 cm）**已达标**。
3. **协议执行未完成**：`MOV_VEL`/`STOP`/`E-STOP` 已同步调 T4；**缺** `EVT_POSE` 50Hz、`MOV_CRUISE_TO`、任务队列与 Pi 战术联调。
4. **Pi 侧能力不平衡**：`Hostcode/Comm` 成熟，**无** Vision/Planning。
5. **验证范围**：`can-emm-api` 证明 Emm 协议与 T2/T4 联调；**不能**替代 Phase0 闭合或 Phase1 巡航指标。

---

## 5. 下一步做什么（技术路线，按优先级）

> **2026-05-26 结论**：**C1–C5 标定已完成**（详见 [`CALIBRATION_LOG.md`](../Task/T3_Odometry/CALIBRATION_LOG.md)）。C5 尺量按 **相对 1 m 的偏差 cm** 记录：边长约 **101–105 cm**，闭合 **Δx=2 cm、Δy=0.4 cm**。下一步以 **Phase1 协议与航点** 为主。

### 5.0 阶段划分（当前位置）

```text
[已完成] CAN/Emm 台架 · IK/dir · 方形路径 RTT · 标定 C1–C5（含尺量 1×1m 闭合 PASS）
    ↓
[当前] Phase1 入口（§5.2）— MOV_VEL / EVT_POSE / T7 航点
```

### 5.1 标定阶段路线图 — ✅ 已完成（2026-05-26）

| 序 | 工作项 | 状态 | 摘要 |
| --- | --- | --- | --- |
| **C1** | 几何 R/L/W | ✅ | R=38.5 mm，轴距 241 mm，轮距 258 mm |
| **C2** | 静止漂移 | ✅ | Δθ=0.01°（180 s） |
| **C3** | IMU 陀螺标定 | ⏭ | 跳过（C2 已通过） |
| **C4** | `eps_v_mps` | ✅ | **0.044** m/s |
| **C5** | 尺量 1×1 m 闭合 | ✅ | 偏差 +1.3/+1.5/+5.1/+2.4 cm；闭合 2.0/0.4 cm；`T5_MPS_PER_RPM=0.00494`，`ODOM_TRACK_SCALE=4.094` |
| **C6** | `chassis-square-field` | 🟡 | 方形 RTT 已验收；Profile validate 可补跑 |
| **C7** | 标定记录 | ✅ | `CALIBRATION_LOG.md` + `Logkeeper/calib-c5.log` |

**说明**：方形路径验 **航向**；C5 验 **里程计 + 走法定时**，二者均已完成。

### 5.2 Phase 1 工作项总表

| #     | 工作项                                                                                    | 负责人 | 状态 / 验收                          |
| ----- | ----------------------------------------------------------------------------------------- | ------ | ----------------------------- |
| **1** | ~~四轮台架 workflow~~                                                                     | 底盘   | ✅ 2026-05-31                 |
| **2** | ~~小场地方形 RTT~~                                                                        | 底盘   | ✅ 转角 settled，残差 &lt;1°   |
| **3** | ~~标定 C1～C5~~                                                                            | 底盘   | ✅ 2026-05-26                 |
| **4** | `MOV_VEL`/`MOV_STOP`/`E-STOP` → T4                                                        | 通讯   | 🟡 代码已接；**待 Pi/USB 回归** |
| **5** | **`EVT_POSE` 50Hz**（T3→T5，0x60）                                                        | 通讯   | ✅ **2026-06-19 验收**         |
| **6** | T7 简化航点 + `MOV_CRUISE_TO` 占位                                                        | 规划   | 直线 0.5 m 可复现             |
| **7** | Profile `odom-fusion-field`（DAP RTT）                                                    | 集成   | 跟车复现 C2/C4                |
| **8** | `chassis-square-field` validate 补门禁                                                    | 集成   | 可选                          |
| **9** | **T8 HMI 串口屏驱动**（UART5 + TJC 协议 + 按键→QR→显示→确认）                             | 屏    | ✅ **2026-06-20 验收**        |
| **10**| **T6 Arm Ctrl 舵机/CAN 伺服初始化**（PWM 3 路 + CAN 0x05/0x06 位置模式）                  | 臂    | 🟡 代码就绪，待联调           |

日常固件：`.\workflow\scripts\build.ps1 -Preset Debug`（`GC_FOUR_WHEEL=ON`，`ODOM_TRACK_SCALE=4.094`）。**勿**日常开启 `GC_CHASSIS_SQUARE_PATH` / `CALIB_C4` / `CALIB_C5`。

标定复测：`.\workflow\scripts\calib-run.ps1 -Stage C5`（`chassis_calib.c` 统一 C4/C5）。

### 5.3 下一步做什么（建议顺序，本周）

| 顺序 | 做什么 | 命令 / 位置 | 完成标志 |
| --- | --- | --- | --- |
| **①** | **T6 Arm Ctrl PWM 舵机初化**（合爪/旋转/俯仰 3 路） | `BSP/bsp_servo.c` + `T6_Arm_Ctrl.c` 状态机 | RTT 舵机角度可调，实测爪开合 |
| **②** | **T6 CAN 伺服初化**（0x05 云台旋转 + 0x06 升降位置模式） | `bsp_can` + ZDT_V5 API + T6 循环 | CAN 探测有 rx 应答 |
| **③** | **T9 Watchdog**（IWDG 4s 超时 + 1Hz feed） | `T9_Watchdog.c` | 死循环测试自动复位 |
| **④** | **EVT_POSE 回归** + `MOV_VEL` 联调 | T5 周期任务读 `OdomState` → send | Pi/PC 脚本连续收到位姿，频率≈50Hz |
| **⑤** | **T7 最小航点** | `T7_Path_Exec` 消费目标点 → T4 闭环 | 直线 **0.5 m** 重复误差 &lt;5 cm |

**暂不做**：EKF 替换互补滤波、全图 A\*、云端 CI；C3 IMU 陀螺复标除非 C2 复测失败。

### P0 清单（更新后）

| 序号  | 工作项                              | 状态                                                                           |
| ----- | ----------------------------------- | ------------------------------------------------------------------------------ |
| P0-0  | `bsp_can` + `ZDT_Lib` + CMake       | ✅                                                                             |
| P0-0b | CAN 硬件冒烟 + 1050 模块结论        | ✅ 见 `CAN-DEBUG-REPORT-20260528.md`                                           |
| P0-0c | Emm API 矩阵（Response=Both，0x01） | ✅ **已结案** 2026-05-30；`bsp_can` AbortPendingTx；日常 `GC_EMM_API_TEST=OFF` |
| P0-1  | HWT101 + T1 + 软件零点              | ✅                                                                             |
| P0-2  | T2 `S_VEL` + `Queue_EncoderData`    | ✅（台架单轮 + 四轮）                                                          |
| P0-3  | T3 接轮速 + **互补滤波 + 闭合**     | ✅ **C1–C5 + C5 尺量闭合 PASS**（2026-05-26）                                  |
| P0-4  | T4 MMCL 麦轮 IK + 方形演示          | ✅ **IK/dir + square path RTT**（`5333121`）                                     |
| P0-4b | 小场地方形 workflow 门禁            | 🟡 Profile 已有；**validate 待跑通**                                             |
| P0-5  | dispatch `MOV_*` → T4               | 🟡 同步调用已实现；队列化可选                                                   |
| P0-6  | `EVT_POSE` 50Hz                     | ✅ **2026-06-19 验收**                                                         |
| P0-7  | Profile `odom-smoke`                | 🔴                                                                             |

### P1 — Phase 1 最小大循环（3–4 周）

| 序号  | 工作项                                           | Plan 依据   | 验收                       |
| ----- | ------------------------------------------------ | ----------- | -------------------------- |
| P1-1  | T4 麦轮 IK + 速度环；`MOV_VEL`/`MOV_STOP` 真执行 | 00、01      | 直线/横移 0.5m 可复现      |
| P1-2  | T7 接收航点队列 + Pure Pursuit 简化版            | 01          | `MOV_CRUISE_TO` 到点 ±50mm |
| P1-3a | VL53L0X **单颗**（`XSHUT_0`）驱动 + 读距 RTT     | 01 §1.3.4   | ✅ 10 cm 处读数 100–103 mm；RTT T7 实时打印 |
| P1-3b | 扩为 **四向** + 紧急减速                         | 01 §1.3.4   | 挡板 20cm 内减速           |
| P1-3c | T6：`Servo_F` 伸缩标定 + 0x05/0x06 回零          | 05 偏摆臂   | 伸缩/升降各走一次          |
| P1-4  | `Hostcode/Planning` 占位：发 3 个航点序列脚本    | 01、08 战术 | PC 脚本跑通一段路径        |
| P1-5  | GM65/任务码 → `DISP_TASKCODE` + T8               | Phase1      | ✅ **屏上可见任务码** + 屏幕确认 `55 AA FF` |

### P2 — Phase 2/3 抓放与视觉（并行于机械）

| 序号 | 工作项                               | Plan 依据            |
| ---- | ------------------------------------ | -------------------- |
| P2-1 | `Hostcode/Vision`：圆环/物料检测原型 | 02、03               |
| P2-2 | T6 臂状态机 + `ARM_*` 非 ACK         | 03、06-arm-extension |
| P2-3 | Pi IBVS 发 `MOV_SERVO_ERR` 闭环      | 01 §1.2 阶段2        |
| P2-4 | 动态转盘抓取联调                     | 02                   |
| P2-5 | 码垛三验证 + `EVT_BATCH_DONE`        | 03                   |

### 不建议现在做

- 上 EKF 替代互补滤波（Plan 标明后期升级）
- 全面 A\* 栅格在 Pi（先 Pure Pursuit + 少量航点）
- GitLab Shared Runner / 云端 CI（团队已决定不用）

---

## 6. 建议阅读与实施顺序（对齐 Plan README）

1. **本周**：按 **§5.3 ①→③**（`EVT_POSE` → `MOV_VEL` 回归 → T7 0.5m 直线）
2. **参考**：[`EMM_API_TEST.md`](../Task/T2_Encoder_Rx/QA/EMM_API_TEST.md)、[`BSP/README.md`](../BSP/README.md) §0
3. **勿重复投入**：Emm 单轮 API 矩阵已验收；除非换固件/Response 菜单再跑 `can-emm-api`
4. CAN 接线：[`CAN-HARDWARE-AND-SMOKE.md`](../Task/T2_Encoder_Rx/QA/CAN-HARDWARE-AND-SMOKE.md)

---

## 7. 进度可视化

```text
文档 Plan   ████████████████████  ~95%
工程骨架   ████████████████░░░░  ~80%  （+T10_GM65_Scan + T8_HMI；Servo/I2C/Button 待 P1 入 CMake）
通讯协议   ██████████████░░░░░░  ~70%  （`MOV_*` 已接 T4；`EVT_POSE` 50Hz 已验证；队列、CRUISE、ARM 待接）
底盘里程   █████████████████░░░  ~85%  （C1–C5 PASS；Phase1 巡航待 T7+EVT）
Emm/CAN    ██████████████░░░░░░  ~70%  （台架 0x01 API+轮询；四轮 MMCL 待验）
二维码+屏  ████████████████████  ~95%  （GM65 扫描 + T8 HMI 串口屏显示闭环验收）
路径规划   ██░░░░░░░░░░░░░░░░░░  ~15%  （VL53L0X 单颗测距验收；Pure Pursuit / 航点未开始）
视觉抓放   ░░░░░░░░░░░░░░░░░░░░  ~0%
机械臂     █░░░░░░░░░░░░░░░░░░░  ~5%   （T6 占位；bsp_servo 就绪；CAN servo 待联调）
赛规全流程 ░░░░░░░░░░░░░░░░░░░░  ~0%
```

---

## 8. 更新记录

| 日期       | 变更                                                                                                                                                                                                        |
| ---------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- ---- |
| 2026-06-20 | **T8 Display HMI 串口屏驱动验收**：UART5 TJC 协议完整实现（RX `0x55` 帧解码 + TX ASCII 指令 + `0xFF×3`）；按钮→QR 扫码→数字显示→屏幕确认 `55 AA FF` 闭环；上电握手 `0x00 0xFF×3` + 300ms + `bkcmd=3` + `sleep=0`；QR 队列 T10→T8 互通；`recmod` 配置后数字控件正常修改。工程骨架 → 80%；新增「二维码+屏」进度行、「机械臂」行；§3.4 T8/T10 更新；P1-5 ✅；§5.2 新增 ⑨⑩；§5.3 重排为 T6→T9→EVT_POSE→T7 |
| 2026-06-19 | **T7_Path_Exec VL53L0X 单颗测距验收**：GPIO bitbang I2C（PB6/PB7）+ Pololu 驱动移植；连续测距；`-20 mm` 固定偏移校正；10 cm 处读数 100–103 mm；T7 RTT Terminal 10 实时打印距离；§3.4、§3.1、§5.2 P1-3a、§7 路径规划进度更新 |
| 2026-06-19 | **T10_GM65_Scan 验收**：`+`→空格问题排查结束（根因：二维码生成端）；BSP 层新增 CRC-16/WriteZoneBit/SaveEEPROM/ResetToDefaults；T10 代码回退至原态（无需模块配置）；§3.4 加 T10 行；进度图加「二维码」行 |
| 2026-06-19 | **P0-6 EVT_POSE 50Hz 验收**：T5 主循环读 OdomState → `RPI_Proto_SendEvent(0x60)` → USB-CDC 异步发送；PC 实测 ~46Hz，序列号连续；§5.2 ⑤ 标记 ✅；进度图通讯协议行更新 |
| 2026-05-26 | **C5 尺量闭合验收**：边长偏差 +1.3～+5.1 cm（相对 1 m）；闭合 Δx=2 cm、Δy=0.4 cm；参数 `T5_MPS_PER_RPM=0.00494`、`ODOM_TRACK_SCALE=4.094`；**C1–C5 全部完成** → Phase1 |
| 2026-05-31 | **方形路径调优**：转弯细调+2°容差、leg PID 去冲击、段间 120ms；RTT `field-observe-20260531-084336.log` 四轮 `settled=1`；commit `5333121`；**下一步 §5.1 标定** |
| 2026-05-31 | **T4 重构**：`chassis_drive` / `chassis_bench`；台架迁出 T2；workflow `field-dap-rtt-observe` 烧录即采 RTT；**can-four-motor-probe / can-motor-drive / can-four-motor-mmcl PASS** |
| 2026-05-26 | 首版：对比 Plan vs gcLogisticCar 实施态，定义 P0–P2                                                                                                                                                         |
| 2026-05-26 | T5：USB-CDC 会话/DTR/LED 联调闭环；`pi-host-usb` 6/6 稳定；QA 归纳 `USB-CDC-LED-SESSION-LESSONS.md`；模块 04 完成度 35%→45%                                                                                 |
| 2026-05-26 | 执行器表：0x05 云台、0x06 升降、伸缩实车 Servo_F；VL53 先 1 后 4；无板载三 LED；§3.5 + §5 当前一周                                                                                                          |
| 2026-05-26 | HWT101CT 接 USART2；§5 拆轨 A(IMU)/B(CAN)；`BSP/README.md` §8 厂商资料                                                                                                                                      |
| 2026-05-26 | **轨 A**：T1 `bsp_imu` 双缓冲+软件零点（静止 Δ→20 帧，KEY_USR）；T3 100Hz FK 骨架；`imu-smoke` PASS                                                                                                         |
| 2026-05-26 | **轨 B**：`can.c` Start/Filter/RX IRQ；`bsp_can`+`X_V2`；T2 CAN 探测；`can-smoke` Profile；QA `CAN-HARDWARE-AND-SMOKE.md`                                                                                   |
| 2026-05-29 | **Emm 栈**：`X_V2`→`ZDT_Lib`；T2 `S_VEL/S_CPOS`+队列；T3 接轮速；T4 MMCL+`emm_api_test`；`can-emm-api` PASS；§5 重排为「四轮+闭合+EVT_POSE」                                                                |
| 2025-01-23 | **代码审查**：T2 轮速读取已完成；T3 FK 已接轮速；T4 MMCL 麦轮 IK 已实现（`Chassis_SetVelocity`/`Chassis_EStop`）；更新完成度：里程计 50%→55%，通信 45%→50%，底盘 50%→60%；P0 清单新增 P0-4（T4 MMCL）已完成 |

---

## 5.1 CAN 通信测试准备清单（实机）

> 详图与排障：[`Task/T2_Encoder_Rx/QA/CAN-HARDWARE-AND-SMOKE.md`](../Task/T2_Encoder_Rx/QA/CAN-HARDWARE-AND-SMOKE.md)

### 硬件

| 项       | 要求                                                          |
| -------- | ------------------------------------------------------------- |
| MCU 引脚 | **PD1=CAN1_TX**，**PD0=CAN1_RX** → 板载收发器                 |
| 总线     | CAN_H / CAN_L 双绞；与 Emm 驱动器、（可选）USB-CAN **共 GND** |
| 终端电阻 | 总线**两端**各 **120Ω**（H–L 之间）                           |
| 波特率   | **500 kbps**（CubeMX 与 Emm 默认一致）                        |
| 电机电源 | 驱动器 **24V**（按铭牌）；与 MCU 5V **不共正**，只共地        |
| 电机地址 | 首台建议拨码 **0x01**（与 `T2` 中 `CAN_PROBE_MOTOR_ID` 一致） |

### 工具

| 工具           | 用途                                                   |
| -------------- | ------------------------------------------------------ |
| J-Link         | 烧录 + RTT（`can-smoke` 默认 `Probe JLink`）           |
| USB-CAN 分析仪 | **强烈建议**：目视 ExtID **0x00000100** 发帧与电机应答 |
| PC             | PowerShell 跑 `workflow\scripts\validate.ps1`          |

### 固件与命令

```powershell
cd e:\Learning\Competition\GC_Competition\2027_GC_C\gcLogisticCar\gcLogisticCar
.\workflow\scripts\validate.ps1 -Profile can-smoke -Probe JLink
```

| 通过级别        | RTT 期望                                        | USB-CAN                                          |
| --------------- | ----------------------------------------------- | ------------------------------------------------ |
| **无电机**      | `[T2] CAN probe...`、`tx` 持续增加；`rx` 可为 0 | 约 1s 一帧 ExtID **0x00000100**，数据含 **0x24** |
| **有电机 0x01** | **`tx>=1` 且 `rx>=1`**，偶发 `[T2] rx id=0x01`  | 除查询帧外有**应答帧**                           |

无电机时 Profile 可能因 `required_any: rx=1` **FAIL**，但 **tx 增加 + 分析仪可见发帧** 即说明 MCU→总线发送正常。

仅烧录目视：`validate.ps1 -Profile can-smoke -Probe JLink -SkipRtt`

### 通过冒烟后的下一步（固件）

1. ~~T2 读 0x35 + 队列~~ → ✅
2. ~~T3 接轮速~~ → ✅
3. **四轮**：`T2_BENCH_SINGLE_MOTOR=0` + `can-motor-drive`
4. **闭合 + EVT_POSE + dispatch** → 见 §5

_下次更新时请修改 §2 阶段判定、§3 完成度百分比，并在 §8 追加一行。_
