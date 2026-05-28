# CAN 硬件连接与自动化验证

## 1. 小车板 CAN 引脚（STM32F407）

| MCU 引脚 | 功能 | 说明 |
|----------|------|------|
| **PD1** | CAN1_TX | 接 CAN 收发器 TXD |
| **PD0** | CAN1_RX | 接 CAN 收发器 RXD |

- 波特率：**500 kbps**（CubeMX 已配置，与 Emm_V5 默认一致）
- 帧类型：**扩展帧** 29-bit（Emm 协议 `ExtID = 电机地址<<8 | 包序号`）

若核心板已集成 **TJA1050 / SN65HVD230** 等收发器，只需把 **CAN_H / CAN_L** 接到总线；无需再飞线 PD0/PD1，除非调试收发器芯片本身。

> **已确认故障（2026-05-28）**：某颗外置 TJA1050 在 **RX、TX 同时接 MCU** 时，PC 端 USB-CAN **看不到 MCU 发出的总线帧**；Loopback 证明 **固件无问题**。请 **更换模块** 或改用板载 CAN 座。详见 [`CAN-DEBUG-REPORT-20260528.md`](CAN-DEBUG-REPORT-20260528.md) §4.0。

---

## 2. 推荐测试拓扑

```text
                    ┌─────────────────┐
  24V 电源 ────────►│ Emm 驱动器 0x01 │──┐
                    │  (麦轮电机)      │  │
                    └─────────────────┘  │
                                         │  CAN_H
  ┌──────────────┐    CAN_H ─────────────┼────────────── CAN 总线（双绞/短线）
  │ 物流车主控板  │─── CAN_L ─────────────┤
  │ STM32+收发器 │    GND ──────────────┤
  └──────────────┘                       │
         ▲                               │
         │ J-Link + RTT                  │
         │                               │
  ┌──────────────┐                       │
  │ USB-CAN 模块  │── CAN_H / CAN_L / GND ┘  （PC 上看报文，可选但强烈建议）
  └──────────────┘
```

### 接线表

| 信号 | 主控板 | USB-CAN 模块 | Emm 电机驱动器 |
|------|--------|--------------|----------------|
| CAN_H | CANH | CANH | CANH |
| CAN_L | CANL | CANL | CANL |
| GND | GND | GND | GND（与主控共地） |

### 终端电阻

- 总线 **两端** 各接 **120Ω**（CAN_H 与 CAN_L 之间）。
- 仅「主控 + USB-CAN」两节点短测时：两端各 120Ω 仍建议保留，否则波形易反射、偶发收不到。

### 电源

- **电机 / 驱动器**：按设备要求 **24V**（或你实物铭牌），与 MCU 5V **不要混用**，只共 **GND**。
- **主控板**：USB 或独立 5V 供电；烧录调试时 J-Link 供电即可。

### USB-CAN 模块设置

- 波特率：**500 kbit/s**
- 模式：正常（非只听 silent 为主控发帧时）
- 过滤器：先 **全收** 或扩展帧全收，便于看到 `0x00000100` 一类 ID

---

## 3. 自动化验证步骤

### 3.1 仅主控 + USB-CAN（无电机）

验证 **MCU 能发帧**、PC 能看到报文。

```powershell
cd e:\Learning\Competition\GC_Competition\2027_GC_C\gcLogisticCar\gcLogisticCar
.\workflow\scripts\validate.ps1 -Profile can-smoke -Probe JLink
```

**通过标准（本档）：**

| 检查项 | 期望 |
|--------|------|
| RTT | `[T2] CAN probe started`、`[CAN] tx=` 持续增加 |
| RTT `rx` | 可为 0（总线上无应答节点） |
| USB-CAN | 约 1s 一帧，**ExtID ≈ 0x00000100**，数据含 `0x24`（读电压命令） |

Workflow 若因 `required_any: rx=1` 失败，属正常；见下节「无电机 Profile」。

### 3.2 主控 + USB-CAN + 至少一台 Emm（地址 0x01）

```powershell
.\workflow\scripts\validate.ps1 -Profile can-smoke -Probe JLink
```

**通过标准：**

| 检查项 | 期望 |
|--------|------|
| RTT | `tx>=1` 且 **`rx>=1`** |
| RTT | 偶发 `[CAN] rx id=0x01 ext=0x...` |
| USB-CAN | 除主控查询帧外，有 **电机应答帧** |

确认驱动器拨码地址为 **1**（对应 0x01）。若地址为 2，需改 `T2_Encoder_Rx.c` 中 `CAN_PROBE_MOTOR_ID` 或接 0x02 那台。

### 3.3 手动辅助（可选）

- 转动 / 上电电机后看 RTT 中 `rx` 是否增加。
- 用 USB-CAN 发送一帧扩展 ID `0x00000100` 观察主控 `rx` 是否增加（交叉验证收发器方向）。

---

## 4. 固件行为说明

- **T2** 每 1s 对 **0x01** 发 `X_V2_Read_Sys_Params(S_VBUS)`（功能码 0x24）。
- **bsp_can** 在 RX 中断里累计 `rx_frames`，在 `can_SendCmd` 里累计 `tx_ok`。
- RTT 每 500ms：`[CAN] tx=... rx=... last_ext=...`

---

## 5. 常见问题

| 现象 | 可能原因 |
|------|----------|
| tx 增、rx 始终 0 | 无电机、地址不对、H/L 反接、缺 GND、波特率不是 500k |
| tx 不增 | CAN 未 Start、调试时 CAN 被 DBG 停住、收发器未供电 |
| USB-CAN 看不到 | 未共地、终端电阻/布线过长、PC 工具波特率错误 |
| rx 乱增 | 总线上其它节点、过滤器未开 |
| `INAK=1` / `trap=4` | PD0/PD1 接错或排针反标；见 [`CAN-DEBUG-REPORT-20260528.md`](CAN-DEBUG-REPORT-20260528.md) |
| Cangaroo Trace 全空 | CANH/CANL 未到 CANable、Listen only、勿用 RX–TX 短接代替总线 |

### 外置 TJA1050 数字线（模块丝印已确认正确时）

- **标准电气**：模块 TX → **PD1（CAN1_TX）**，模块 RX → **PD0（CAN1_RX）**（芯片 1脚 TXD→丝印 TX，4脚 RXD→丝印 RX）。
- **若 USB-CAN 仍完全无 MCU 帧**，且 Loopback 已通过：优先 **更换外置 1050 模块**（已证实「RX+TX 同时接入」时该模块会导致 PC 抓不到总线帧）。
- 排障时勿长期只接一根数字线（无法收电机应答）。

### J-Link 诊断

```powershell
.\workflow\scripts\can-jlink-monitor.ps1
```

`g_error_trap_code`：0 正常；2 Init；3 Filter；4 Start 失败。

---

## 6. 无电机时 Workflow 说明

`can-smoke.json` 含 `required_any: rx=1`。无应答节点时可能 **FAIL**，但 **`tx=1` + 分析仪可见发帧** 即说明 CAN 发送链路正常。

无电机验收可执行：

```powershell
.\workflow\scripts\validate.ps1 -Profile can-smoke -Probe JLink -SkipRtt
# 仅编译烧录，再用 USB-CAN 目视确认
```

或临时把 Profile 里 `required_any` 去掉（仅本地调试）。
