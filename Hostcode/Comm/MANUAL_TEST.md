# 手动验证步骤与数据流

不跑 `validate.ps1` 也可按本文逐步验收。默认 **Windows + USB 接 STM32 CDC**；树莓派将 COM 换成 `/dev/ttyACM0` 即可。

---

## 总览：验证两条链路

| 链路 | 验证什么 |
|------|----------|
| **USB 协议** | 主机发帧 → STM32 回 ACK |
| **RTT（可选）** | MCU 内任务启动、收到 PING 的日志 |

```text
[PC/Pi] rpi_usb_verify.py  ──USB CDC──►  STM32 USB_RX → Dispatch → USB_TX ──► 主机
                                              │
                                         J-Link RTT（可选，不经 COM）
```

---

## 步骤 1：编译（可选）

```powershell
.\workflow\scripts\build.ps1 -Preset Debug
```

| 结果 | 原因 |
|------|------|
| 有 `build\Debug\gcLogisticCar.elf` | 后续烧录输入 |

**数据流**：源码 → ELF，与 USB 无关。

---

## 步骤 2：烧录

```powershell
.\workflow\scripts\flash.ps1 -ElfPath build/Debug/gcLogisticCar.elf
```

| 结果 | 原因 |
|------|------|
| J-Link `O.K.` | 从机程序已在 Flash 运行 |

**数据流**：PC → J-Link → SWD → Flash → 复位 → FreeRTOS 起任务。

**失败**：不继续测协议，先查 J-Link/供电。

---

## 步骤 3：确认 COM 口

```powershell
python Hostcode\Comm\rpi_usb_verify.py --list-ports
```

| 结果 | 原因 |
|------|------|
| 出现 COMx（STM32/USB 串行） | CDC 枚举成功 |

**数据流**：STM32 USB → 驱动 → 虚拟串口。

烧录后 **等 2～3 秒** 再测。

---

## 步骤 4：主机协议 6/6（核心）

```powershell
python Hostcode\Comm\rpi_usb_verify.py COM15
```

| 结果 | 原因 |
|------|------|
| `6/6` + exit 0 | 六条命令均收到合法 ACK |

**单步数据流（任一条）**：

```text
rpi_proto 组帧 → COM 写 → USB → CDC_Receive_FS → rx_stream
  → ProcessByte → Dispatch → SendFrame → tx_stream → COM 读 → 主机解析
```

**失败对照**：

| 现象 | 断点 |
|------|------|
| 无 COM | USB 枚举 |
| 有 TX 无 RX | 固件/口/DTR |
| RX CMD 错 | dispatch 或协议版本 |

---

## 步骤 5：串口助手单帧（可选）

见 [PROTOCOL_REFERENCE.md](./PROTOCOL_REFERENCE.md)：

- 发 `AA 55 02 10 00 7C 1E`
- 应回 `AA 55 04 90 00 01 00 6E 71`

与步骤 4 的 PING 是同一协议路径，用于排除脚本问题。

---

## 步骤 6：RTT 终检（可选）

```powershell
.\workflow\scripts\rtt-capture.ps1 -TimeoutSeconds 12
```

期间可再跑步骤 4。

| 应看到 | 原因 |
|--------|------|
| `[T5] Comm task started` | T5 任务起来 |
| `USB CDC RX Task started` | RX 任务起来 |
| `[PI] Protocol initialized` | 协议 Init |
| `[PI] RX CMD=0x10` | 收到过 PING |

**数据流**：固件 `RTT_LogPrintf` → J-Link → 日志文件（**不经过 COM**）。

---

## 步骤 7：一键自动化（可选）

```powershell
.\workflow\scripts\validate.ps1 -Profile pi-host-usb
```

报告：`Logkeeper\verify-pi-host-usb-*.txt`

| 门禁 | 对应手动步骤 |
|------|----------------|
| flash | 2 |
| host_test | 4 |
| rtt | 6 |

---

## 最低通过标准

- 步骤 **2 + 3 + 4** 成功（或步骤 5 单帧 PING 通 + 4 通）。

---

## 树莓派

```bash
cd Hostcode/Comm
pip3 install -r requirements.txt
python3 rpi_usb_verify.py
```

通过标准与 PC 相同；不过 workflow。

---

## 相关文档

| 文档 | 内容 |
|------|------|
| [VERIFICATION.md](./VERIFICATION.md) | 准入标准、RTT patterns |
| [STM32_COMM_FLOW.md](./STM32_COMM_FLOW.md) | 从机任务与改应答位置 |
| [CRC_GUIDE.md](./CRC_GUIDE.md) | CRC 原理 |
| [PROTOCOL_REFERENCE.md](./PROTOCOL_REFERENCE.md) | HEX 速查 |
