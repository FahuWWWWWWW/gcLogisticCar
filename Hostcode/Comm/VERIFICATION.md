# Comm — USB 主机↔STM32 验证手段

> 本目录主机代码的**专用验证设计**。新增其它 `Hostcode/<目录>` 时请复制本结构改写。  
> 通用规范见：`../HOST_VERIFICATION_GUIDE.md`

---

## A. 从机职责

| 项目 | 内容 |
|------|------|
| MCU | STM32F407，固件工程 `gcLogisticCar` |
| 任务 | `T5_Comm`：USB CDC RX 任务 + `RPI_Proto_*` |
| 协议头文件 | `Task/T5_Comm/pi_protocol/pi_protocol.h` |
| 行为 | 解析主机帧 → `RPI_Proto_Dispatch` → 回 ACK / 事件 |

---

## B. 物理链路

```text
[树莓派 USB 口] —USB 线— [小车 STM32 USB-CDC 口]
联调阶段可用 [PC USB] 代替树莓派，协议相同。
```

- 波特率：115200（CDC 虚拟串口，实际走 USB 全速）  
- 不需要额外 USB-TTL 转换（直连板载 CDC）

---

## C. 主机端口识别

| 环境 | 自动检测规则 | 手动指定 |
|------|--------------|----------|
| Linux / 树莓派 | `/dev/serial/by-id/*` 含 STM32/0483 → `ttyACM0` | `--port /dev/ttyACM0` |
| Windows 联调 | 描述符含 STM32 / USB 串行 | `COM15` 或 argv |

列出端口：`python3 rpi_usb_verify.py --list-ports`

---

## D. 协议摘要

```text
[0xAA][0x55][LEN][CMD][SEQ][PAYLOAD...][CRC16 LE]
LEN = 1 + 1 + len(PAYLOAD)   # 不含 CRC
CRC16-CCITT: poly 0x1021, init 0xFFFF, 覆盖 CMD+SEQ+PAYLOAD
```

命令与 ACK 对应（主机用例覆盖部分）：

| 主机命令 | CMD | 期望响应 | 判定 |
|----------|-----|----------|------|
| PING | 0x10 | 0x90 | `resp.cmd == 0x90` |
| RESET_POSE | 0x11 | 0x91 | `resp.cmd & 0x80` |
| CRUISE_TO | 0x20 | 0xA0 | 同上 |
| VEL | 0x21 | 0xA1 | 同上 |
| ARM_GOTO | 0x30 | 0xB0 | 同上 |
| ESTOP | 0x23 | 0xA3 | 同上 |

---

## E. 时序

| 阶段 | 时间 | 说明 |
|------|------|------|
| 烧录后枚举 | 3 s | workflow `settle`，Profile 配置 |
| 脚本连接后 | 1 s | `rpi_usb_verify.py --settle` 默认 |
| 命令间隔 | 150 ms | 避免 CDC 缓冲粘连 |
| 单帧超时 | 1 s | 串口 read timeout |

---

## F. 主机冒烟用例（`rpi_usb_verify.py`）

顺序固定 6 项，**全部 PASS** 且进程 **exit 0** 为通过：

1. PING  
2. RESET_POSE (1.0, 0.5, 0°)  
3. CRUISE_TO (2.0, 1.5, 0°, v_max=0.5)  
4. VEL_CONTROL (0.3, 0.1, 0.2)  
5. ARM_GOTO (0.3, 0.2, 0.1, 0°)  
6. ESTOP  

日志格式：每步 `-> TX` / `<- RX` + Summary 表。

---

## G. RTT 终检（固件交叉验证）

与 `workflow/profiles/pi-host-usb.json` 中 `patterns` 一致：

**必须出现**

- `[T9] Watchdog task started`
- `[T5] Comm task started`
- `USB CDC RX Task started`
- `[PI] Protocol initialized`
- 至少一条：`[PI] RX CMD=0x10`（证明收到 PING）

**禁止出现**

- `[PI] CRC error`

** meta **：非空行 ≥ 8

采集方式：J-Link RTT，与主机测试并行约 12 s。

---

## H. 自动化准入命令

```powershell
# 开发 PC（J-Link + USB 到 STM32）
.\workflow\scripts\validate.ps1 -Profile pi-host-usb

# 仅主机脚本（不烧录）
python Hostcode/Comm/rpi_usb_verify.py COM15
```

报告：`Logkeeper/verify-pi-host-usb-*.txt`、`pi-host-usb-*.log`

---

## I. 树莓派现场复测

workflow 不在 Pi 上运行；烧录在 PC 完成后，将 `Hostcode/Comm/` 拷到 Pi：

```bash
pip3 install -r requirements.txt
python3 rpi_usb_verify.py
```

**通过标准与 PC 相同**：6/6 + exit 0。若 PC 已过而 Pi 不过，优先查端口权限（`dialout` 组）与线缆。

---

## J. 失败分流

| 现象 | 先查 |
|------|------|
| 找不到串口 | 线、`ls /dev/ttyACM*`、`--list-ports` |
| 超时无 RX | 固件是否跑起、CDC 是否枚举、是否误用 ST-Link 口 |
| CRC / 协议错 | LEN 是否含 CRC、两端 `rpi_proto.py` 与固件是否同版本 |
| 主机过 RTT 不过 | J-Link 连接、RTT 缓冲、patterns 是否少关键字 |
| workflow 烧录失败 | 探针线，不继续测协议 |

---

## K. 延伸阅读（本目录）

| 文档 | 内容 |
|------|------|
| [MANUAL_TEST.md](./MANUAL_TEST.md) | 手动验证步骤与数据流 |
| [STM32_COMM_FLOW.md](./STM32_COMM_FLOW.md) | 从机任务、应答修改位置 |
| [PROTOCOL_REFERENCE.md](./PROTOCOL_REFERENCE.md) | 串口助手 HEX |
| [CRC_GUIDE.md](./CRC_GUIDE.md) | CRC 原理 |
| [crc_frame_demo.py](./crc_frame_demo.py) | 组帧/CRC 演示脚本 |

---

## L. 变更记录

| 日期 | 说明 |
|------|------|
| 2026-05-26 | 初版：USB CDC 6/6 + pi-host-usb Profile |
| 2026-05-26 | 补充 Comm 技术文档索引 |
