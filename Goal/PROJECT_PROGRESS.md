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
