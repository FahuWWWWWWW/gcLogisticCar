# 协议速查与串口助手 HEX

帧格式与 `pi_protocol.h`、`rpi_proto.py` 一致。

---

## 1. 帧结构

```text
| SYNC1 | SYNC2 | LEN | CMD | SEQ | PAYLOAD... | CRC_L | CRC_H |
|  0xAA |  0x55 |  1  |  1  |  1  |  0~60      |   2 (LE)      |
```

- **LEN** = 1 + 1 + len(PAYLOAD)，**不含** CRC。

---

## 2. 命令与应答（当前固件）

| 主机 CMD | 名称 | 从机应答 CMD | 判定 |
|----------|------|--------------|------|
| `0x10` | PING | `0x90` | 必须等于 0x90 |
| `0x11` | RESET_POSE | `0x91` | `cmd & 0x80` |
| `0x20` | CRUISE_TO | `0xA0` | 同上 |
| `0x21` | VEL | `0xA1` | 同上 |
| `0x23` | ESTOP | `0xA3` | 同上 |
| `0x30` | ARM_GOTO | `0xB0` | 同上 |
| 未知 | — | `req\|0x80` | payload[0]=`0xFF` |

PING 应答 payload：固件版本 `RPI_FW_VERSION = 0x0001` → 字节 `01 00`（小端）。

---

## 3. 串口助手设置

| 项 | 值 |
|----|-----|
| 波特率 | 115200 |
| 发送模式 | **HEX / 十六进制**（勿用纯文本） |
| DTR | **建议开启**（否则可能不回包） |

---

## 4. 可直接粘贴的 HEX

### PING（推荐先试）

**发送（7 字节）：**

```text
AA 55 02 10 00 7C 1E
```

**期望应答（8 字节）：**

```text
AA 55 04 90 00 01 00 6E 71
```

### RESET_POSE (1.0, 0.5, 0.0)

**发送（18 字节）：**

```text
AA 55 0E 11 00 00 00 80 3F 00 00 00 3F 00 00 00 00 89 F5
```

**期望应答（7 字节，SEQ=0, status=0）：**

```text
AA 55 03 91 00 00 [CRC_L] [CRC_H]
```

（后两字节可用 `python crc_frame_demo.py` 或 `build_frame` 核对。）

---

## 5. 自行生成 HEX

```bash
cd Hostcode/Comm
python crc_frame_demo.py
python crc_frame_demo.py --cmd 0x10
```

或在 Python 中：

```python
from crc_frame_demo import build_frame
print(build_frame(0x10).hex(' '))
```

---

## 6. 与主机脚本关系

| 工具 | 用途 |
|------|------|
| 串口助手 + 上表 HEX | 单帧手测 |
| `rpi_usb_verify.py` | 自动 6/6 |
| `crc_frame_demo.py` | 算 CRC / 组帧 |

固件实现见 [STM32_COMM_FLOW.md](./STM32_COMM_FLOW.md)。
