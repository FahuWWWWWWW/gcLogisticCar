# 调试观测通道选型：J-Link+RTT vs DAPLink+USART1

> 适用工程：`gcLogisticCar`（STM32F407，T1~T9 分通道日志，USART1=PA9/10 接无线 DAP 桥接串口）  
> 调试场景：**小范围**（静止～10 cm）、**大范围**（10 cm～3 m 地图）

---

## 1. 三种物理通道（不要混为一谈）

| 通道 | 硬件 | 固件出口 | PC 端典型工具 | 是否占用「用户串口」 |
|------|------|----------|---------------|-------------------|
| **A. SWD + RTT** | 调试器 SWD（J-Link 或 CMSIS-DAP） | `SEGGER_RTT` 内存环 | J-Link RTT Viewer / RTTLogger / OpenOCD `rtt` | 否 |
| **B. USART1 日志桥** | 无线 DAP 的 USB-CDC（如 COM26） | `RTT_LogPrintfEx` 镜像到 `huart1` | 串口助手 / `serial_log.py` | **是**（占 1 个 COM） |
| **C. USB CDC** | 板载 USB OTG | `usbd_cdc` | Pi 协议 / `pi_protocol_test.py` | 占 USB 设备（可与 A/B 并存） |

当前实现：**A 仍在固件中（RTT 未关）**，**B 已用于 DAP 现场验证**（115200，与 RTT 内容重复）。

---

## 2. 按调试场景：用什么、为什么

### 2.1 小范围（静止～10 cm）

目标：漂移、噪声、`slip/fault`、四轮 `valid`、IMU 零点，**重复性**优先，车可固定在工作台。

| 维度 | 推荐 **J-Link + RTT** | 推荐 **DAPLink + 串口** |
|------|----------------------|-------------------------|
| 物理 | 车可固定，探针线短、稳定 | 无线 DAP 也可，但 SWD 无线延迟更大 |
| 日志 | **多 Terminal（T1/T2/T3…）**，和代码里 `RTT_LOG_Tx` 一一对应 | 单 COM 混排，无 Terminal 分页（除非自己做前缀过滤） |
| 自动化 | `validate.ps1 -Probe JLink` + `JLinkRTTLogger` + pattern 门禁 **已打通** | 需 `observability.serial`（待接 workflow） |
| 长时间 | RTT 采 5 min 静止漂移 **成熟** | 45s/5min `serial_log.py` 可行，注意 COM 独占 |
| 断点/单步 | 与 RTT 同一条 SWD，**Ozone/GDB 体验最好** | OpenOCD+GDB 可用 DAP，与串口日志并行 |

**结论（小范围）**

- **首选：J-Link + RTT** — 台架标定、静止漂移、`odom-fusion` 门禁、查 T2/T3 分通道。
- **DAPLink + 串口** — 仅当「车必须在无 J-Link 线束的姿态下」做同样标定；日志内容等价，分析体验略差。

### 2.2 大范围（10 cm～3 m）

目标：推车/自主运动、重复路线、和 Pi 战术协同，**人在现场、车会动**。

| 维度 | 推荐 **J-Link + RTT** | 推荐 **DAPLink + 串口** |
|------|----------------------|-------------------------|
| 线缆 | 拖线限制移动距离，**不适合跟车 3 m** | **无线 DAP + 笔记本 COM**，跟车友好 |
| 烧录 | 需近 PC 或长 SWD 线 | **OpenOCD CMSISDAP 已验证** |
| 日志 | 运动中 RTT 偶发掉线（**DAP↔PC 2.4G 抖动**，MCU 侧 SWD 有线不断） | **串口日志已验证**（T1/T2/T3 连续） |
| 协议 | Pi 常用板载 **USB CDC**，与 J-Link 物理口不同 | CDC 可给 Pi，**COM 专用于 MCU 日志** 需规划是否复用 |
| 闭环调试 | 适合在台架先调通 `MOV_VEL` | 适合 **field 复现** 整条 3 m 任务 |

**结论（大范围）**

- **首选：DAPLink 烧录 + USART1 串口日志** — 跟车、长时记录、现场复现。
- **J-Link + RTT** — 在台架先把 `MOV_VEL`、T3 积分、1 m/3 m 重复性调通，再带到 field 用串口。

### 2.3 一张表记在心里

| 你在做什么 | 建议通道 |
|------------|----------|
| 台架 / CI / `validate.ps1` 门禁 | J-Link + RTT |
| 静止 5 min、参数抠 `alpha`/`eps_v` | J-Link + RTT |
| T4 断点、单步、HardFault 查寄存器 | J-Link（或 DAP + GDB，次选） |
| 跟车走 0.5～3 m、记全程 | DAPLink + 串口 |
| 无线台上电冒烟、四轮 spin | DAP 烧录 + 串口（或台架 J-Link RTT） |
| Pi 发 `MOV_VEL` 联调 | 板载 USB CDC（与日志通道分开规划） |

---

## 3. 和自动化平台（Profile）的映射

| Profile 类型 | 烧录 `Probe` | 观测 | 场景 |
|--------------|--------------|------|------|
| `can-smoke`、`odom-fusion`（台架） | JLink | `rtt` + `backend: jlink` | 小范围 / CI |
| `can-smoke-field`（**已实现**） | DAPLink | `rtt` + `backend: openocd-rtt` | 现场 / 无线 DAP 台架 |
| `odom-fusion-field`（**待建**） | DAPLink | `openocd-rtt` 或 `serial` 备份 | 大范围跟车 |
| 开发调试（算法） | JLink | `rtt` | 小范围 |
| 赛前跟车长日志 | DAPLink | **串口为主** + RTT 为辅（见 [NEXT_STEPS.md](NEXT_STEPS.md)） | 3 m 需先 A1～A3 复测 |

命令：`.\workflow\scripts\validate.ps1 -Profile can-smoke-field -Probe DAPLink`

---

## 4. 未来方向：DAPLink 日志进 RTT Viewer，省出 USART1

### 4.1 目标

- 现场仍用 **无线 DAP**（烧录 + 调试一条 SWD）。
- 日志仍在 **RTT Viewer 多 Terminal** 里看（习惯不变）。
- **USART1 不再承载日志**，留给：备用调试口、外设、VOFA、与 Pi 共用的透传等。

### 4.2 推荐路线（按优先级）

**路线 1 — RTT over SWD（DAP 上直接读 RTT，不经过串口）【推荐】**

- 固件：只保留 `SEGGER_RTT`，关闭 `GC_LOG_USART1` 镜像。
- PC：OpenOCD ≥0.11 `rtt setup` / `rtt start` / `rtt server` → 本机端口；或 **J-Link RTT Viewer「Attach to Existing Session」** 在 OpenOCD/pyOCD GDB 已连接时挂 RTT。
- 优点：不重复带宽、无串口占用、Terminal 分页保留。
- 注意：无线 SWD 带宽/稳定性需实测；掉线时再用路线 2 作备份。

**路线 2 — PC 侧桥接（串口 → RTT Viewer）【过渡】**

- 固件短期仍镜像 USART1；PC 跑 `serial_rtt_bridge`（待写）：读 COM，按 `[T2]` 等前缀写入 RTT Viewer 可消费的通道（或 TCP 19021 类 RTT 协议）。
- 优点：不改 DAP 固件即可试验 Viewer 布局。
- 缺点：仍占 COM；桥接脚本要维护。

**路线 3 — 双 sink 可配置（现状）**

- `GC_LOG_USART1=1` 时镜像串口；`0` 时仅 RTT。
- 用于 A/B 对照，不是最终态。

### 4.3 实施里程碑（建议写进平台 backlog）

| 阶段 | 内容 | 验收 |
|------|------|------|
| M1 | OpenOCD + CMSISDAP 调通 `rtt server`，能看 T2/T3 | 与 COM26 内容一致 |
| M2 | workflow `backend: openocd-rtt` + `can-smoke-field` | **✓** `validate.ps1 -Profile can-smoke-field -Probe DAPLink`（近距台架 PASS） |
| M3 | 固件默认关 USART1 镜像，USART1 释放 | `can-smoke-field` 仍 PASS；field 串口作备份 |
| M4 | （可选）J-Link RTT Viewer attach 到 OpenOCD 会话 | 现场一个 Viewer 窗口 |

### 4.4 无线 DAP 架构（已确认）

| 项 | 结论 |
|----|------|
| 无线段 | **2.4G 私有协议**，PC 为 **USB 接收器**；非 Wi-Fi |
| SWD | **MCU↔DAP 有线**；抖动在 **DAP↔PC**，跟车时 SWD 线不断 |
| 串口桥 | 最高 **1 Mbps**，波特率可调；现场可升速减负（与 RTT 路线无关） |
| OpenOCD | 建议 **adapter speed 1000**（1 MHz）；接受偶发丢行 |
| RTT 控制块 | `arm-none-eabi-nm build/Debug/gcLogisticCar.elf` → **`_SEGGER_RTT` ≈ 0x20007288** |

**M1 验证顺序（脚本化）**

1. **先烧录当前 ELF**：`.\workflow\scripts\openocd-flash.ps1 -Interface CMSISDAP`（旧固件时 RTT 控制块为全 0，仅串口有日志）  
2. `.\workflow\scripts\openocd-dap-attach-test.ps1 -Attempts 10 -SpeedKHz 1000` — attach 稳定  
3. `.\workflow\scripts\openocd-dap-rtt-capture.ps1 -Seconds 45` — 目标**运行中** attach，TCP 19021，含 `[T2]`  
4. 与 COM26 串口对照；报告见 [`DAP_M1_VERIFY_REPORT.md`](DAP_M1_VERIFY_REPORT.md)  

**注意**：勿在 RTT 采集脚本中使用 `reset halt`；`rtt server start` 会阻塞。OpenOCD RTT 应先连 TCP，再在采集中 `settle`（与 J-Link 试转窗口对齐）。

跟车 field：**串口日志为主、RTT 为辅**；台架/近距可优先 RTT 多 Terminal。

### 4.5 OpenOCD RTT 参考命令（STM32F407）

```text
adapter speed 1000
init
reset init
rtt setup 0x20007288 0x20000 "SEGGER RTT"
rtt start
rtt polling_interval 20
resume
```

或 `rtt server start 19021 0` 后 RTT Viewer / telnet。地址以当前 ELF 的 `_SEGGER_RTT` 为准。

---

## 5. 当前工程配置备忘

- USART1：PA9 TX / PA10 RX，Cube 标签 `DAPLINK_TX/RX`，**115200**（`Core/Src/usart.c`）。
- 日志镜像：`Tool/RTT/rtt_log.c`，`GC_LOG_USART1`（默认 1）。
- 台架验证：`Logkeeper/serial-dap-verify-20260531.log`（COM26，45s，T1/T2/T3 正常）。

---

## 6. 修订记录

| 日期 | 说明 |
|------|------|
| 2026-05-31 | 初版：场景选型 + RTT-over-SWD 演进路线 |
| 2026-05-26 | 2.4G 无线 DAP 参数 + M1 脚本（attach / rtt capture） |
| 2026-05-31 | M2 完成；新增 [NEXT_STEPS.md](NEXT_STEPS.md) |
