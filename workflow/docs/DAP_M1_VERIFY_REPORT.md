# 无线 DAP M1 验证报告（2026-05-31）

## 环境

| 项 | 值 |
|----|-----|
| OpenOCD | 0.12.0 (msys64) |
| 接口 | CMSIS-DAP FW 2.0.0，VID 04D8 PID 00DF |
| 串口 | COM26 @ 115200 |
| SWD | adapter speed **1000 kHz** |
| ELF | `build/Debug/gcLogisticCar.elf`，`_SEGGER_RTT` = **0x20007288** |

## 结果摘要

| 测试 | 结果 | 说明 |
|------|------|------|
| attach ×10 @ 1MHz | **10/10 PASS** | `openocd-dap-attach-test.ps1` |
| 烧录 CMSISDAP | **PASS** | verify OK |
| RTT-over-SWD (烧录后) | **PASS** | TCP 19021，~27KB/35s，含 `[T2]` `[BOOT]` |
| RTT 脚本 (修复后) | **PASS** | `openocd-dap-rtt-capture.ps1` 30s，23012 bytes，`hasT2=True` |
| COM26 串口 30s | **PASS** | 263 行，含 `[T2]` |

## 关键发现

1. **板上曾跑旧固件**：未烧录前 `mdw 0x20007288` 全 0，OpenOCD 报 `Up-channel 0 is not active`、TCP 无数据；**串口仍有日志**（USART1 镜像）。烧录当前 ELF 后控制块含 `SEGGER RTT` 魔数，RTT 正常。
2. **`rtt server start` 会阻塞**：其后 `-c resume` 不会执行；RTT 采集应 **不 reset halt**，仅 `init` + `rtt setup/start` + `server`（目标继续运行）。
3. **`reset init` + RTT**：会 halt 目标；若先连 TCP 再 resume，易出现 channel 0 not active。

## 日志文件

原始采集在 `Logkeeper/`（gitignore），典型文件名：

- `openocd-rtt-tcp-postflash-*.log` — 首次 RTT PASS
- `openocd-rtt-dap-20260531-060853.log` — 脚本复验
- `serial-dap-verify-postflash.log` — 串口对照

## 结论与下一步

- **M1 在近距台架条件下成立**：1 MHz attach 稳定，RTT 与 COM26 内容一致（RTT 含 Terminal 转义符，属正常）。
- **Field 默认仍保留 USART1 备份**；跟车 3 m 需单独复测 attach/RTT 失败率。
- **M2（已完成）**：`workflow/lib/Workflow.ps1` 支持 `backend: openocd-rtt`；`can-smoke-field` 近距台架 **PASS**（`Logkeeper/verify-can-smoke-field-20260531-062958.txt`）。
- **下一步清单**：见 [NEXT_STEPS.md](NEXT_STEPS.md)（跟车 3 m 复测 → MOV_VEL → M3 关 USART1）。
- **每次现场验证前**：`openocd-flash.ps1 -Interface CMSISDAP` 或确认 ELF 版本一致。
