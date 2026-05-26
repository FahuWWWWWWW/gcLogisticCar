# T5_Comm

USB-CDC 与树莓派二进制协议（[`Plan/docs/04-rtos-comm-protocol`](../../Plan/docs/04-rtos-comm-protocol/README.md)）。

---

## 目录与职责

| 文件 | 说明 |
|------|------|
| `T5_Comm.c` / `T5_Comm.h` | 主任务、`PlatformInit`、USB RX/TX 子任务 |
| `usb_cdc_interface.c` / `.h` | 流缓冲、主机会话、`USB_CDC_Send` |
| `comm_led.c` / `.h` | `LED_USR`：串口开闭 + 收帧闪烁 |
| `pi_protocol/` | 帧编解码、命令分发 |
| `USB_DEVICE/App/usbd_cdc_if.c` | CDC 控制请求（**DTR 必须读 wValue**） |
| **`QA/`** | 联调问题与经验（**必读** [`QA/USB-CDC-LED-SESSION-LESSONS.md`](QA/USB-CDC-LED-SESSION-LESSONS.md)） |

---

## LED_USR 行为（当前固件）

| 情况 | LED |
|------|-----|
| 上电 / 仅枚举 USB（2.5s 内） | 灭 |
| 打开串口（DTR=1 或延迟后的 Line Coding） | 常亮 |
| 收发协议帧 | 短闪后保持亮 |
| 关闭串口（DTR=0） | 灭 |
| 拔 USB | 灭 |

改 LED 逻辑前请读：**[`QA/USB-CDC-LED-SESSION-LESSONS.md`](QA/USB-CDC-LED-SESSION-LESSONS.md)**（含 DTR `wValue`、Line Coding、Send 解耦等坑）。

---

## 数据流（简图）

```text
CDC_Receive_FS → g_cdc_rx_stream → T5_Comm_USB_RxTask
    → RPI_Proto_ProcessByte → RPI_Proto_Dispatch → USB_CDC_Send
    → g_cdc_tx_stream → T5_Comm_USB_TxTask → CDC_Transmit_FS

CDC_Control_FS:
  SET_LINE_CODING  → USB_CDC_OnSetLineCoding()（上电 2.5s 内忽略）
  DTR in wValue    → SetConnected(1) / OnHostPortCloseRequest()
```

---

## 验证

| 类型 | 命令 |
|------|------|
| 自动化 | `.\workflow\scripts\validate.ps1 -Profile pi-host-usb -ComPort COMx` |
| 手测说明 | [`Hostcode/Comm/MANUAL_TEST.md`](../../Hostcode/Comm/MANUAL_TEST.md) |
| 协议流 | [`Hostcode/Comm/STM32_COMM_FLOW.md`](../../Hostcode/Comm/STM32_COMM_FLOW.md) |

验证 **PASS** 且曾排障 → 按 [`Task/QA_WORKFLOW.md`](../QA_WORKFLOW.md) 写入 `QA/`。

---

## QA 索引

见 [`QA/README.md`](QA/README.md)。经验总览：**[`QA/USB-CDC-LED-SESSION-LESSONS.md`](QA/USB-CDC-LED-SESSION-LESSONS.md)**。
