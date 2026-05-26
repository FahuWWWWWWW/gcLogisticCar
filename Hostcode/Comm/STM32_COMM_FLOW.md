# STM32 端 USB 通讯运行说明

> 固件路径：`Task/T5_Comm/`、`USB_DEVICE/App/usbd_cdc_if.c`  
> 主机侧对照：`rpi_proto.py`、`rpi_usb_verify.py`

---

## 1. 上电后谁在工作？

```text
freertos.c
  ├─ T5_Comm_PlatformInit()     → 建流缓冲、创建 USB_RX / USB_TX 任务
  ├─ osThreadNew(T5_Comm)       → T5_Comm_Task（协议 Init + 等连接 + 空循环）
  └─ T9_Watchdog                → MX_USB_DEVICE_Init()（USB 协议栈）

USB 硬件收包 → CDC_Receive_FS (ISR) → g_cdc_rx_stream
  → T5_Comm_USB_RxTask → RPI_Proto_ProcessByte → RPI_Proto_Dispatch
  → RPI_Proto_SendFrame → USB_CDC_Send → g_cdc_tx_stream
  → T5_Comm_USB_TxTask → CDC_Transmit_FS → 主机
```

---

## 2. 三个任务分别做什么？

| 任务 | 文件 | 行为 |
|------|------|------|
| **T5_Comm_Task** | `T5_Comm.c` | `RPI_Proto_Init()`；等 `USB_CDC_IsConnected()`；之后 `osDelay(20)` **空循环**，不收发数据 |
| **T5_Comm_USB_RxTask** | `T5_Comm.c` | 阻塞在 `g_cdc_rx_stream`；有字节则状态机解包；满帧且 CRC 对 → **`RPI_Proto_Dispatch`** |
| **T5_Comm_USB_TxTask** | `T5_Comm.c` | 阻塞在 `g_cdc_tx_stream`；取出一包 → 等 TX 信号量 → **`CDC_Transmit_FS`** |

**结论**：不是「整个 USB 都在空转」。**RX/TX 在等数据**；`T5_Comm_Task` 仅占位。真正「有命令 → 解包 → 应答」在 **RX + Dispatch + SendFrame + TX**。

---

## 3. 当前业务深度

`pi_protocol_dispatch.c` 里多数命令仅：

1. `RTT_LogPrintf`（如 `[PI] RX CMD=0x10`）
2. `RPI_Proto_SendACK` 或 `SendFrame` 回包

**尚未**调用底盘/机械臂/路径任务（未往 `Queue_OdomCmd` 等投递真实动作）。  
因此当前是 **协议联调桩**：通讯层有应答，运动层未闭环。

---

## 4. 一条命令的数据流（PING 为例）

```text
主机: AA 55 02 10 00 [CRC]
  ↓ USB OUT
usbd_cdc_if.c: CDC_Receive_FS → xStreamBufferSendFromISR(g_cdc_rx_stream)
  ↓
USB_RX: ProcessByte → { cmd=0x10, seq=0 }
  ↓
Dispatch: case RPI_CMD_SYS_PING → pong { cmd=0x90, payload=版本号 }
  ↓
SendFrame → USB_CDC_Send → g_cdc_tx_stream
  ↓
USB_TX: CDC_Transmit_FS
  ↓ USB IN
主机收到: AA 55 04 90 00 01 00 [CRC]
```

---

## 5. 应答在哪里产生？改哪里？

| 想改什么 | 文件 | 说明 |
|----------|------|------|
| 命令业务 / 是否 ACK | **`pi_protocol_dispatch.c`** | `switch (frame->cmd)` 各 `case` |
| PING 专用回包（0x90） | 同上 `RPI_CMD_SYS_PING` | 用 `RPI_Proto_SendFrame` |
| 通用 ACK（CMD\|0x80 + status） | `pi_protocol.c` → `RPI_Proto_SendACK` | 改 status 或多字节需改 `SendFrame` |
| 主动上报事件 | `RPI_Proto_SendEvent` | `pi_protocol.h` 中 `RPI_EVT_*` |
| 帧格式 / CRC / LEN | `pi_protocol.c` `ProcessByte` | 须与主机 `rpi_proto.py` 一致 |
| 命令字定义 | `pi_protocol.h` | 新增 CMD 时同步主机 |
| LED / 主机会话 | `usb_cdc_interface.c`、`comm_led.c` | 与 Send 解耦；见 `Task/T5_Comm/QA/USB-CDC-LED-SESSION-LESSONS.md` |
| DTR 解析 | `usbd_cdc_if.c` `CDC_SET_CONTROL_LINE_STATE` | 须读 Setup **wValue** bit0 |
| 真驱动小车 | **`dispatch.c` 各 case 内** | 调 T3/T4/T6 或发队列（待实现） |

### 两种发送 API

```c
// 通用 ACK：应答 CMD = 请求 CMD | 0x80，payload 1 字节 status
RPI_Proto_SendACK(frame->cmd, frame->seq, 0);

// 任意帧（PING 用）：自行填 cmd / seq / payload
RPI_Proto_SendFrame(&pong);
```

---

## 6. 连接、LED 与发送

- **DTR**：`SET_CONTROL_LINE_STATE` 的 DTR 在 Setup **wValue** bit0（`wLength==0` 时不能读 `pbuf[0]`）。详见 `Task/T5_Comm/QA/USB-CDC-LED-SESSION-LESSONS.md`。
- **LED_USR**：DTR=1 / 开串口亮，DTR=0 / 拔 USB 灭；与协议应答路径解耦。
- **`USB_CDC_Send()`**：当前 **不** 因会话/LED 标志 return 0（避免 0/6 超时）；历史问题见 `Task/T5_Comm/QA/20260526-usb-host-session-blocks-cdc-send.md`。
- 串口助手联调请 **勾选 DTR**（XCOM 等）。

---

## 7. 相关源文件速查

| 文件 | 角色 |
|------|------|
| `Core/Src/freertos.c` | 创建 T5、调用 `PlatformInit` |
| `T5_Comm.c` | RX/TX 任务、T5 空循环 |
| `usb_cdc_interface.c` | 流缓冲、Send/Receive API |
| `usbd_cdc_if.c` | ST USB 回调、DTR |
| `pi_protocol.c` | 状态机、CRC、组帧 |
| `pi_protocol_dispatch.c` | **命令 → 应答（最常改）** |
| `pi_protocol.h` | 命令字、结构体 |

---

## 8. 延伸阅读

- T5 USB/LED 经验总览：[Task/T5_Comm/QA/USB-CDC-LED-SESSION-LESSONS.md](../../Task/T5_Comm/QA/USB-CDC-LED-SESSION-LESSONS.md)
- 帧格式与串口助手 HEX：[PROTOCOL_REFERENCE.md](./PROTOCOL_REFERENCE.md)
- CRC 原理与 Python：[CRC_GUIDE.md](./CRC_GUIDE.md)
- 手动验证步骤：[MANUAL_TEST.md](./MANUAL_TEST.md)
