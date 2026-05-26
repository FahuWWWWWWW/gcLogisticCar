# J-Link RTT Viewer 多终端查看

## 打开方式

1. 连接板子，启动 RTT Viewer（或 J-Link RTT Logger）。
2. 菜单 **View → Terminal** 或底部标签栏选择 **Terminal 0 ~ 15**。
3. 各任务日志在独立 Terminal 页，不要只看 Terminal 0。

## 终端分配

| Terminal | 宏 | 内容 |
|----------|-----|------|
| 0 | `RTT_TERM_SHELL` | Letter Shell 命令行 |
| 1 | `RTT_TERM_LOG` | USB CDC 收发十六进制细节 |
| 2 | `RTT_TERM_EVENT` | 按键事件 |
| 4 | `RTT_TERM_T1` | IMU |
| 5 | `RTT_TERM_T2` | CAN / 编码器 |
| 6 | `RTT_TERM_T3` | 里程计 |
| 7 | `RTT_TERM_T4` | 底盘 |
| 8 | `RTT_TERM_T5` | 通信 / 树莓派协议 |
| 9~12 | T6~T9 | 机械臂 / 路径 / 屏幕 / 看门狗 |

## 浮点小数日志

使用 **`RTT_LOG_T1("yaw=%.2f\n", (double)yaw)`** 等宏（内部 `snprintf`，支持 `%f`）。

不要用 `RTT_LogPrintf` 打 `%f`（SEGGER 内建 printf 不支持浮点）。

示例：

```c
RTT_LOG_T3("[T3] x=%.3f m yaw=%.2f deg\n", (double)x, (double)yaw);
```
