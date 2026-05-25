# CRC-16/CCITT 说明（与固件、Python 一致）

工程内 CRC 与 `Task/T5_Comm/pi_protocol/pi_protocol.c` 中 `RPI_CRC16_CCITT`、本目录 `rpi_proto.py` 中 `crc16_ccitt` **完全相同**。

可运行示例：`python crc_frame_demo.py`

---

## 1. CRC 在帧里的作用

```text
[AA 55][LEN][ CMD  SEQ  PAYLOAD... ][ CRC_L  CRC_H ]
              ↑___________________↑   ↑___________↑
              参与 CRC 计算（共 LEN 字节）   小端附在帧尾，不参与 LEN
```

- **LEN** = `CMD + SEQ + PAYLOAD` 字节数（**不含** CRC）。
- 从机收满帧后重算 CRC；不等则打 `[PI] CRC error`，**不 Dispatch、不应答**。

---

## 2. 算法参数

| 项 | 值 |
|----|-----|
| 宽度 | 16 bit |
| 多项式 | `0x1021` |
| 初始值 | `0xFFFF` |
| 反射 | 否（与当前 C/Python 实现一致） |
| 结果异或 | `0` |

---

## 3. Python 实现（与 C 逐行对应）

```python
def crc16_ccitt(data: bytes) -> int:
    """data = 从 CMD 开始、长度 = LEN 的字节段"""
    crc = 0xFFFF
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc
```

固件校验处（收帧）：

```c
calc_crc = RPI_CRC16_CCITT(&g_recv_buf[3], g_recv_len);
```

---

## 4. 例子：PING

```python
body = bytes([0x10, 0x00])   # CMD=PING, SEQ=0, LEN=2
crc  = crc16_ccitt(body)      # 0x1E7C
# 线上小端: 7C 1E
# 整帧: AA 55 02 10 00 7C 1E
```

---

## 5. 组帧 / 验帧

```python
import struct

def build_frame(cmd: int, seq: int = 0, payload: bytes = b'') -> bytes:
    body = bytes([cmd, seq]) + payload
    crc = crc16_ccitt(body)
    return bytes([0xAA, 0x55, len(body)]) + body + struct.pack('<H', crc)

def verify_frame(raw: bytes) -> bool:
    if len(raw) < 7 or raw[0] != 0xAA or raw[1] != 0x55:
        return False
    length = raw[2]
    body = raw[3:3 + length]
    recv_crc = struct.unpack('<H', raw[3 + length:3 + length + 2])[0]
    return crc16_ccitt(body) == recv_crc
```

---

## 6. 常见错误

| 错误 | 后果 |
|------|------|
| LEN 把 CRC 2 字节算进去 | 解析错位，CRC 失败 |
| CRC 覆盖 AA 55 或 LEN | 与固件不一致 |
| CRC 用大端发送 | 永远对不上 |
| 手算错一位 | 无应答或 CRC error |

---

## 7. 调试建议

1. 用 `crc_frame_demo.py` 打印 `build_frame` / `verify_frame`。
2. 串口助手发 `crc_frame_demo.py` 输出的 HEX。
3. 若主机脚本与固件一方改过 CRC，必须 **C 与 `rpi_proto.py` 同步改**。

更多现成 HEX 见 [PROTOCOL_REFERENCE.md](./PROTOCOL_REFERENCE.md)。
