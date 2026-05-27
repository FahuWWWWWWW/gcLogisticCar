# CAN 物理层快速排查（INAK=1 根因定位）

> 触发条件：BTR 已确认正确（0x001A0005，500k @ 85.7%），但 `g_error_trap_code=4` 且 `MSR.INAK=1` 持续。
> 此时唯一可能是 **PD0 引脚没收到 recessive idle 电平**。

---

## Step 1 · 测 PD0 idle 电平（决定性 1 分钟测试）

**断电** STM32，再上电但 **不烧录新固件**（让上一版固件运行即可），然后用万用表 DC 电压档：

```
红表笔：板子排针 PD0 孔（不是芯片脚，是你日常插杜邦的孔）
黑表笔：板子 GND
```

| 实测电压 | 含义 | 下一步 |
|---|---|---|
| **3.3V 左右** | PD0 收到 recessive，硬件 OK | 嫌疑转向位时序、ACK；继续 Step 2 |
| **0V** | PD0 浮空或 1050 RXD 输出 dominant | 检查 1050 VCC、STB；做 Step 3 |
| **跳变 / 不稳定** | 排针接触不良或 1050 异常 | 重插杜邦，换一根线 |

---

## Step 2 · 排针反标验证（确认硬件层映射）

万用表蜂鸣档（导通档）：

```
表笔 1：板子排针 PD0 孔
表笔 2：芯片 STM32F407VET6 的 PD0 脚（LQFP-100，pin 81）
```

- **响** = 排针 silk 与芯片真脚一致，标准接法应该工作
- **不响** = 排针反标。再测排针 PD0 ↔ 芯片 PD1 脚（pin 82），如果响则确认反标

如果反标：本工程**正确接线** = 模块 TXD → 板子排针标 `PD1` 的孔，模块 RXD → 板子排针标 `PD0` 的孔（看起来反，但因为板子反标，实际是接到芯片 PD0/PD1 上）。

> ⚠ 这就是你历史上"对调杜邦能 INAK=0"的原因，**当时的"对调接法"才是正确的**，后续以此为准并把它记到 `peripherals_index.md`。

---

## Step 3 · TJA1050 模块本身

| 测点 | 黑笔 | 红笔 | 期望 |
|---|---|---|---|
| 模块 VCC | GND | VCC pin | **5V**（多数 TJA1050 是 5V 供电；少数 SN65HVD230 才是 3.3V，看丝印） |
| 模块 RXD（idle） | GND | 模块 RXD 引脚 | **3.3V/5V 高电平**（取决于供电） |
| 模块 TXD（不发时） | GND | 模块 TXD 引脚 | **3.3V/5V 高电平** |
| 模块 STB（若有） | — | 测 STB 对 GND 阻值 | **0Ω 或下拉到 GND**（若浮空/上拉到 VCC，需手动拉低到 GND） |
| CANH-CANL 直阻（断 USBCAN） | — | — | **120Ω**（若模块带终端跳线 ON）或开路 |
| 上电后 CANH-CANL（接 USBCAN，V2.0pro 自带 120Ω） | — | — | **约 60Ω**（两端 120Ω 并联） |

如果 RXD idle 不是高，**TJA1050 没工作或没供电**，软件再怎么改都没用。

---

## Step 4 · ZDT_CANable V2.0pro 端（cangaroo）

打开 `cangaroo.exe`：

1. **Setup → Configure interface**
2. 选你的 CANable 设备
3. 设置：
   - Bitrate: **500000**
   - Sample Point: **87.5%**（或自定义 Tseg1=13, Tseg2=2, SJW=1）
   - Mode: **Normal**（⛔ 不要 Listen-only / Monitor-only）
   - Auto-restart on bus-off: **ON**
4. **Start measurement**

cangaroo 启动后窗口右下角应显示 `RUNNING`，再不动也应有"bus load 0%"等指示，无任何红色 error。

---

## 测完后请告诉我以下 4 个数据

```
[1] PD0 idle 电压       = ___ V
[2] 排针 PD0 ↔ 芯片 PD0 脚 导通 = 是 / 否
    若否：排针 PD0 ↔ 芯片 PD1 脚 导通 = 是 / 否
[3] TJA1050 模块 VCC     = ___ V，模块 RXD idle = ___ V
[4] cangaroo 当前 Mode = Normal / Listen-only
    cangaroo 当前 Sample Point = ___%
```

收到后我决定下一步动作（可能是改硬件接线、可能不需要改任何代码）。
