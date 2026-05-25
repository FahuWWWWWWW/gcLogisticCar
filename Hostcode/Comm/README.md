# Comm — 树莓派 USB 通讯主机代码

与 STM32 固件 `Task/T5_Comm/pi_protocol` 配套，在**树莓派**（或联调 PC）上通过 USB-CDC 验证从机协议响应。

---

## 文档索引

| 文档 | 内容 |
|------|------|
| **本 README** | 安装、运行命令、workflow、排错 |
| **[VERIFICATION.md](./VERIFICATION.md)** | 验证手段、RTT 门禁、自动化准入 |
| **[MANUAL_TEST.md](./MANUAL_TEST.md)** | 手动验证步骤、每步结果含义与数据流 |
| **[STM32_COMM_FLOW.md](./STM32_COMM_FLOW.md)** | STM32 端任务分工、应答在何处改 |
| **[PROTOCOL_REFERENCE.md](./PROTOCOL_REFERENCE.md)** | 帧格式、命令表、串口助手 HEX |
| **[CRC_GUIDE.md](./CRC_GUIDE.md)** | CRC-16/CCITT 原理与 Python 对照 |
| **[../HOST_VERIFICATION_GUIDE.md](../HOST_VERIFICATION_GUIDE.md)** | 新增其它 Hostcode 子目录前必读 |

### 可执行示例

| 文件 | 用途 |
|------|------|
| `rpi_usb_verify.py` | 6/6 自动测试 |
| `crc_frame_demo.py` | 组帧 / 验 CRC / 打印串口助手 HEX |

```bash
python crc_frame_demo.py
python crc_frame_demo.py --verify AA550210007C1E
```

---

## 目录代码文件

| 文件 | 说明 |
|------|------|
| `rpi_proto.py` | 协议编解码（与固件一致） |
| `rpi_usb_verify.py` | 树莓派/PC 主机冒烟测试 |
| `requirements.txt` | `pyserial` |

---

## 环境准备

### 树莓派

```bash
cd Hostcode/Comm
pip3 install -r requirements.txt
sudo usermod -aG dialout $USER   # 重新登录
```

### 联调 PC

```powershell
pip install pyserial
```

---

## 快速运行

```bash
python3 rpi_usb_verify.py --list-ports
python3 rpi_usb_verify.py
python3 rpi_usb_verify.py --port /dev/ttyACM0   # 树莓派
```

```powershell
python Hostcode\Comm\rpi_usb_verify.py COM15    # Windows
```

**通过**：`6/6`，退出码 `0`。

---

## 接线

```text
树莓派或 PC USB ──── STM32 USB-CDC 口
烧录：J-Link SWD（与 CDC 是两条线）
```

---

## PC 自动化

```powershell
.\workflow\scripts\validate.ps1 -Profile pi-host-usb
```

报告：`Logkeeper/verify-pi-host-usb-*.txt`

---

## 测试项（6/6）

| # | 命令 | 从机 ACK |
|---|------|----------|
| 1 | PING `0x10` | `0x90` |
| 2 | RESET_POSE `0x11` | `0x91` |
| 3 | CRUISE_TO `0x20` | `0xA0` |
| 4 | VEL `0x21` | `0xA1` |
| 5 | ARM_GOTO `0x30` | `0xB0` |
| 6 | ESTOP `0x23` | `0xA3` |

细节见 [PROTOCOL_REFERENCE.md](./PROTOCOL_REFERENCE.md)、[STM32_COMM_FLOW.md](./STM32_COMM_FLOW.md)。

---

## 与 `pi_protocol_test.py` 的区别

| | PC `Task/.../pi_protocol_test.py` | `Hostcode/Comm` |
|---|-----------------------------------|-----------------|
| 部署 | 开发 PC | **树莓派正式脚本** |
| Profile | `pi-usb-protocol` | `pi-host-usb` |

---

## 故障排查

| 问题 | 处理 |
|------|------|
| 无 COM | 线、上电、`--list-ports` |
| 全超时 | 固件、CDC 口、**串口助手开 DTR** |
| CRC 错 | [CRC_GUIDE.md](./CRC_GUIDE.md)、`crc_frame_demo.py` |
| 脚本过 RTT 不过 | J-Link、Profile patterns |

---

## 扩展本目录

1. 更新 [VERIFICATION.md](./VERIFICATION.md)  
2. 改 Python / 固件 `pi_protocol_dispatch.c`（见 [STM32_COMM_FLOW.md](./STM32_COMM_FLOW.md)）  
3. 同步 `workflow/profiles/*.json`  
4. `validate.ps1` PASS 后再上树莓派  
