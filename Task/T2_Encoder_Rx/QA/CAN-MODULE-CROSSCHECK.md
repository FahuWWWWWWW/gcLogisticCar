# CAN 模块替换前 · 5 分钟交叉验证清单

> 触发条件：MCU 端 Loopback 自测通过（tx=rx，fail=0，ESR=0），但 NORMAL 模式下 ESR 出现 `0x01000055`（LEC=5 Bit dominant Error）或类似，且 cangaroo 行为异常。
>
> 此时软件已 100% 排除，剩余故障必在以下硬件路径之一：
> 1. 1050 模块本身
> 2. MCU 排针 ↔ 1050 模块杜邦
> 3. 1050 ↔ USBCAN 总线（CANH/CANL/GND）
> 4. USBCAN 模块本身或 cangaroo 配置

---

## 验证 1 · 1050 STB（standby）引脚

| 测点 | 期望 | 实测 |
|---|---|---|
| 模块 STB / S / Rs 引脚 ↔ GND（断电、万用表蜂鸣档） | 通（0Ω）或 < 1kΩ | ___ |

**意义**：TJA1050 STB 高电平进 standby，RXD 不输出、TXD 不驱动总线。多数模块出厂已把 STB 焊到 GND，但少数模块把 STB 引出未拉低。

**修复**：若 STB 浮空或上拉到 VCC，**飞一根线把 STB 拉到 GND**。

---

## 验证 2 · 1050 VCC

| 测点 | 期望 | 实测 |
|---|---|---|
| 模块 VCC ↔ GND（上电、DC 电压档） | **5.0V ± 0.25V**（看丝印，少数 3.3V） | ___ |

**意义**：VCC 低于 4.5V 时输出驱动不足，CANH/CANL 回读异常。

---

## 验证 3 · CANH/CANL 静态电平（recessive idle）

| 测点 | 期望 | 实测 |
|---|---|---|
| 上电（无帧发送）CANH ↔ GND | **≈ 2.5V** | ___ |
| 上电（无帧发送）CANL ↔ GND | **≈ 2.5V** | ___ |
| CANH - CANL 差值 | ≈ 0V | ___ |

**意义**：1050 在 recessive 状态下把 CANH/CANL 偏置到 ~2.5V。若都是 0V → 模块未启动；都是 5V/3.3V → 接错或损坏。

---

## 验证 4 · 终端电阻

| 测点 | 期望 | 实测 |
|---|---|---|
| CANH ↔ CANL（断电、断 USBCAN） | 120Ω 或 ∞ | ___ |
| CANH ↔ CANL（断电、接 USBCAN） | **60Ω**（两端 120Ω 并联） | ___ |

**意义**：500k 必须双端各 120Ω，否则反射干扰，cangaroo 看到帧但 MCU 持续 LEC=5。

---

## 验证 5 · MCU 端 PD0/PD1 上电电压（应是 recessive idle）

按 silk 标注接好 RX、断开 USBCAN（让总线上只有 MCU + 1050），上电不发送时：

| 测点 | 期望 | 实测 |
|---|---|---|
| MCU 排针 PD0（CAN_RX 输入） | **≈ 3.3V**（来自 1050 RXD 输出） | ___ |
| MCU 排针 PD1（CAN_TX 输出） | **≈ 3.3V**（recessive idle） | ___ |

**意义**：若 PD0 ≠ 3.3V，1050 RXD 没正确输出 → 模块/接线问题。

---

## 验证 6 · 替换 1050 模块

如果验证 1-5 全部正常但 NORMAL 仍 LEC=5：**换一台 1050 模块**。这是确定性的终止条件。

> 推荐板载 TJA1050 / SN65HVD230 / TJA1051 任选其一；优先选自带 STB 已焊 GND 的版本。

---

## 验证 7 · 排除 USBCAN 端问题

将 1050 + STM32 的 CANH/CANL 完全断开，让 cangaroo 单独打开 ZDT_CANable V2.0pro，发送 0x100 帧给自己。

- 若 cangaroo 自身也无法正常发收 → V2.0pro 或驱动问题
- 若自身正常 → 问题不在 USBCAN

---

## 验证记录建议

```
日期：___
固件版本（git commit）：___
验证 1 STB↔GND       = ___
验证 2 VCC           = ___ V
验证 3 CANH idle     = ___ V，CANL idle = ___ V
验证 4 总线直阻      = ___ Ω
验证 5 PD0/PD1 idle  = ___ V / ___ V
验证 6 模块替换结果  = 通过 / 仍失败
验证 7 USBCAN 自测   = 通过 / 失败
```

---

## 附录：Loopback 自测如何复现（5 分钟）

```c
// Core/Src/can.c
hcan1.Init.Mode = CAN_MODE_LOOPBACK;  // 临时改，验证完恢复 CAN_MODE_NORMAL
```

```powershell
cmake --build build/Debug
.\workflow\scripts\can-jlink-monitor.ps1 -RunSeconds 10
```

通过判据：`tx_ok` 与 `rx_frames` 同步递增，`fail=0`，`bus_off=0`，`ESR=0`，RTT 出现 `[T2] rx id=0x01 ext=0x00100 dlc=2 b0=0x24`。

通过 = MCU 软件全栈正确 → 剩余问题 100% 在硬件路径。
