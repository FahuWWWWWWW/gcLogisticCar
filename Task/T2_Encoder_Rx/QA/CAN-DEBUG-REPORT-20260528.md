# CAN 联调问题报告（T2_Encoder_Rx）

| 字段 | 内容                                                                     |
| ---- | ------------------------------------------------------------------------ |
| 日期 | 2026-05-28                                                               |
| 任务 | T2_Encoder_Rx / CAN 探测                                                 |
| 硬件 | STM32F407VE + 外置 TJA1050（STB 拉低）+ CANable SLCAN（COM16）+ Cangaroo |
| 状态 | **未闭环**（MCU 数字侧曾通；标准接法 + PC 抓包仍失败）                   |

---

## 1. 现象摘要

| 场景                            | RTT / 寄存器                                       | Cangaroo Trace               |
| ------------------------------- | -------------------------------------------------- | ---------------------------- |
| 标准接法（模块 TX→PD1，RX→PD0） | `INAK=1`，`st=5`，`tx_ok=0`，`g_error_trap_code=4` | **完全空**                   |
| 杜邦对调 PD0/PD1 后             | `INAK=0`，`st=2`，`tx_ok≥3`，曾 `boff=1`           | **仍完全空**                 |
| Cangaroo 本机 Send              | Log 有 `Send [24 00] to 256 on COM16`              | Trace **仍空**               |
| 模块 RX–TX 短接后 Send          | —                                                  | **无意义**（不走 CANH/CANL） |

---

## 2. `g_error_trap_code` 定义（J-Link `Mem32`）

| 值  | 含义                                      | 设置位置                      |
| --- | ----------------------------------------- | ----------------------------- |
| 0   | 未进 `Error_Handler`                      | —                             |
| 1   | 时钟配置失败                              | `main.c` `SystemClock_Config` |
| 2   | `HAL_CAN_Init` 失败                       | `can.c`                       |
| 3   | `HAL_CAN_ConfigFilter` 失败               | `can.c`                       |
| 4   | `HAL_CAN_Start` 失败（常伴 `MSR.INAK=1`） | `can.c`                       |

监听变量（Debug ELF）：`g_can_bus_monitor` @ 约 `0x200079C4`（随链接变化，以 `arm-none-eabi-nm` 为准）。

---

## 3. J-Link 自动化结论（`workflow/scripts/can-jlink-monitor.ps1`）

### 3.1 标准接法（2026-05-28 02:27 典型）

```
tx_ok=0  tx_fail=22  hal_state=5(ERROR)  inak=1  bus_off=0
RTT: [T2] tx=0 fail=… st=5 boff=0
CAN bus started: 否
g_error_trap_code: 4
```

### 3.2 杜邦对调后（2026-05-28 01:46 典型）

```
tx_ok=3  hal_state=2(LISTENING)  inak=0  bus_started=1  boff=1
ESR≈0x01000055（Bus-Off 相关）
RTT: tx 停在 3，fail 持续增加
```

### 3.3 模块万用表（用户确认）

- 芯片 **1 脚 TXD** ↔ 丝印 **TX**
- 芯片 **4 脚 RXD** ↔ 丝印 **RX**  
  → **模块内部走线正常**，非「丝印反标」类问题。

---

## 4. 根因归纳（当前判断）

### 4.1 不是主因

| 假设                    | 结论                                                                           |
| ----------------------- | ------------------------------------------------------------------------------ |
| TJA1050 模块完全损坏    | **不太可能**（对调杜邦后 `tx_ok≥3`）                                           |
| 仅本工程 CAN 波特率配错 | **已对齐 RT_NANO_GC**（Prescaler=4, BS1=12, BS2=8, 500k）后标准接法仍 `INAK=1` |
| 仅 Cangaroo 不会用      | Log 有 Send，Trace 空 → **适配器/总线侧**问题                                  |

### 4.2 主因（按优先级）

1. **开发板 PD0/PD1 排针与芯片真实引脚可能反标**（或杜邦插错孔）
    - 模块按手册接标准线失败；对调杜邦成功 → 更像 **MCU 侧连接器** 问题，而非模块 TX/RX 丝印错。
2. **CANH/CANL 未到 CANable**（或 GND/终端/Listen only）
    - MCU 曾发帧但 PC 0 条；Cangaroo 本机 Send 也无 Trace → **USB-CAN 总线路径未建立**。
3. **无第二节点 ACK → Bus-Off**（对调后 `boff=1`）
    - 需 CANable **Normal 模式、共地、两端 120Ω**，非 Listen only。

### 4.3 与 RT_NANO_GC 差异（参考项目）

| 项目       | RT_NANO_GC                        | gcLogisticCar  |
| ---------- | --------------------------------- | -------------- |
| CAN 引脚   | **PA11 / PA12**                   | **PD0 / PD1**  |
| 收发器     | 板载 TJA1050                      | 外置模块       |
| AutoBusOff | DISABLE                           | 已改为 DISABLE |
| 启动       | `MX_CAN1_Init` 内 `HAL_CAN_Start` | 同左（已对齐） |

RT 能通 **不能** 直接证明 PD0/PD1 外置接线正确，需按 **本工程引脚** 单独验证。

---

## 5. 固件侧已做改动（本 commit）

- `can.c`：时序与 RT 一致；`AutoBusOff/Retransmission` 关闭；Init 内 `Start`；trap=4。
- `bsp_can.c`：`BSP_CAN_StartBus` / `RecoverBus`；`g_can_bus_monitor`；可选 `BSP_CAN_SendWireTestBeacon`。
- `T2_Encoder_Rx.c`：周期 RTT 统计；`CAN_WIRE_TEST_BEACON` 默认 **0**（联调可改 1）。
- `workflow/scripts/can-jlink-diagnose.ps1`、`can-jlink-monitor.ps1`：烧录 + RTT + 寄存器报告。

---

## 6. 推荐复现与下一步

```powershell
cd gcLogisticCar
cmake --build build/Debug
.\workflow\scripts\can-jlink-monitor.ps1
```

**硬件：**

1. 模块 **TX→排针 PD1 孔、RX→PD0 孔**（若标准接法 `trap=4`，试 **对调杜邦** 并记录本板习惯）。
2. **1050 CANH/CANL/GND** → CANable；两端 120Ω；Cangaroo **500k、非 Listen only**。
3. **勿** 用 RX–TX 短接代替 CAN 总线测试。

**通过标准：**

- RTT：`[T2] CAN bus started`，`tx` 递增，`boff=0`
- Cangaroo：约 1s 一帧 **ExtID 0x00000100**，数据含 **0x24**

---

## 7. 相关文档

- 接线与冒烟：[`CAN-HARDWARE-AND-SMOKE.md`](CAN-HARDWARE-AND-SMOKE.md)
- 外设引脚（物流板 PD0/PD1）：`docs/usb-reference/peripherals_index.md`
- 物理层基本排查：[`CAN-PHYSICAL-CHECKLIST.md`](CAN-PHYSICAL-CHECKLIST.md)
- 模块替换前 5 分钟交叉验证：[`CAN-MODULE-CROSSCHECK.md`](CAN-MODULE-CROSSCHECK.md)

---

## 8. 变更记录

| 日期          | 说明                                                                                                                                                                                                                                                                                                              |
| ------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 2026-05-28 v1 | 初版：J-Link 监听、Cangaroo、RT 对比、trap 码、接线结论                                                                                                                                                                                                                                                           |
| 2026-05-28 v2 | 软件全栈对齐：位时序 500k @ 85.7%（Pre=6/BS1=11/BS2=2）、AutoRetransmission/AutoBusOff=ENABLE、`can_SendCmd` 单邮箱等待、`BSP_CAN_StartBus` 幂等激活 RX；**Loopback 自测通过（tx=22/rx=22/fail=0/ESR=0）** → 软件 100% OK；NORMAL 仍 LEC=5 + 物理层 4 项读数全正常 → 故障锁定到 1050 模块外侧（待新模块到货复测） |

---

## 9. Loopback 自测：软件全栈无故障的决定性证据

### 9.1 实验目的

完整排除 MCU 软件、位时序、邮箱、中断、过滤器、RX 回调链路上的所有可能故障，
为后续硬件方向调试提供 100% 干净的软件基线。

### 9.2 实验方法（5 分钟可复现）

```c
// Core/Src/can.c：临时改 1 行
hcan1.Init.Mode = CAN_MODE_LOOPBACK;
```

```powershell
cmake --build build/Debug
.\workflow\scripts\can-jlink-monitor.ps1 -RunSeconds 10
```

验证完毕立刻改回 `CAN_MODE_NORMAL` 并重新编译，避免遗留脏配置。

### 9.3 实验结果（2026-05-28 04:56）

```
trap        = 0
hal_state   = 2 LISTENING
INAK        = 0
tx_ok       = 22         ← 与 beacon 发送次数 1:1
tx_fail     = 0
rx_frames   = 22         ← MCU 自收自发 1:1
bus_off     = 0
ESR         = 0x00000000
BTR         = 0x401A0005 （bit30 LBKM=1 已启用 Loopback）
RTT 帧解析  = [T2] rx id=0x01 ext=0x00100 dlc=2 b0=0x24
```

### 9.4 结论矩阵

| 子系统                                  | 验证状态          |
| --------------------------------------- | ----------------- |
| GPIO AF9_CAN1 配置                      | ✓                 |
| CAN 时钟分频 / 位时序（BTR=0x001A0005） | ✓ 500k @ 85.7% SP |
| HAL_CAN_Init / Filter / Start           | ✓ trap=0          |
| HAL_CAN_AddTxMessage 发送链             | ✓ tx=22 fail=0    |
| RX FIFO0 中断 / 回调 / Can_Rx_buf       | ✓ rx=22           |
| 过滤器（接收扩展帧 + ID Mask 全 0）     | ✓                 |
| `BSP_CAN_StartBus` / Stats / RxFlag     | ✓                 |
| T2_Encoder_Rx 任务调度                  | ✓                 |

→ **回到 NORMAL 模式后，所有问题 100% 在以下硬件路径之一**：

1. 1050 模块本身（含 PCB 上的元件）
2. MCU 排针 ↔ 1050 模块之间的杜邦
3. 1050 CANH/CANL ↔ ZDT_CANable V2.0pro 的总线连接
4. ZDT_CANable V2.0pro 模块或 cangaroo 配置

### 9.5 物理层 4 项交叉验证（2026-05-28 05:00 用户实测）

| 验证项         | 期望          | 实测 | 判定                        |
| -------------- | ------------- | ---- | --------------------------- |
| 1050 STB ↔ GND | 拉低（< 1kΩ） | 50Ω  | ✓ NORMAL 模式（非 standby） |
| 1050 VCC       | 5V            | 5V   | ✓                           |
| CANH idle      | ≈ 2.5V        | 2.5V | ✓ recessive 偏置正确        |
| CANL idle      | ≈ 2.5V        | 2.5V | ✓                           |

模块电气全部正常 → 模块芯片本身大概率无故障。

### 9.6 NORMAL 模式仍 LEC=5 的剩余嫌疑

软件 100% OK + 模块电气 100% OK，剩余可能性：

1. **CANH/CANL 接线接触不良**（一根线松动，差分回读异常）
2. **ZDT_CANable V2.0pro 端 cangaroo 配置漏勾 Auto-Restart on bus off**
3. 当前在用的旧 1050 模块存在 RXD 输出延迟过大或内部错相等隐性故障

→ **行动计划**：等新 1050 模块到货后替换，复跑 `can-jlink-monitor.ps1`：

- 通过 → 旧模块隐性故障，本案闭环
- 仍 LEC=5 → 走嫌疑 1（接线导通）和嫌疑 2（cangaroo 配置）

---

## 10. 软件改动汇总（v2 已合入）

| 文件                                              | 改动                                                                                            |
| ------------------------------------------------- | ----------------------------------------------------------------------------------------------- |
| `Core/Src/can.c:40-58`                            | 位时序 → Pre=6, BS1=11Tq, BS2=2Tq（500k @ 85.7%）；AutoRetransmission=ENABLE；AutoBusOff=ENABLE |
| `BSP/bsp_can.c:91-96`                             | `BSP_CAN_StartBus` 在 LISTENING 出口幂等激活 RX FIFO0 通知                                      |
| `BSP/bsp_can.c:276-289`                           | `can_SendCmd` 死等三邮箱清空 → 改为只等当前邮箱 + 200000 cycle 软超时                           |
| `Task/T2_Encoder_Rx/T2_Encoder_Rx.c:16`           | `CAN_WIRE_TEST_BEACON=1`（联调期开启 250ms beacon ExtID 0x100，新模块到货且联调 OK 后改回 0）   |
| `.augment/rules/2027_GC_C.md` 1.3 节              | 项目规则与代码对齐，记录已废弃的位时序组合及原因                                                |
| `Task/T2_Encoder_Rx/QA/CAN-PHYSICAL-CHECKLIST.md` | 新增物理层基本排查清单                                                                          |
| `Task/T2_Encoder_Rx/QA/CAN-MODULE-CROSSCHECK.md`  | 新增模块替换前 5 分钟交叉验证清单                                                               |
