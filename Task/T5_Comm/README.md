# T5_Comm

USB-CDC 与树莓派二进制协议（`Plan/docs/04-rtos-comm-protocol`）。

## 目录

| 文件 | 说明 |
|------|------|
| `T5_Comm.c` / `T5_Comm.h` | 主任务、`PlatformInit`、USB 子任务 |
| `usb_cdc_interface.c` / `.h` | 流缓冲与 CDC 发送链路 |
| `comm_led.c` / `.h` | `LED_USR`：USB 主机会话亮、关串口/超时灭、收帧闪 |
| `pi_protocol/` | 帧编解码、命令分发、`pi_protocol_test.py` |
| `QA/` | 联调问题归档（见 [`QA/README.md`](QA/README.md)） |
