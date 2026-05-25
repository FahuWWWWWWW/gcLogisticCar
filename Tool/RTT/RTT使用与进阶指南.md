# SEGGER RTT 使用与进阶指南（STM32F407VET6 + VSCode/EIDE）

## 1. 先说结论
你当前工程已经完成 RTT 基础接入，但还没有真正输出日志。

已完成：
- 已包含头文件 SEGGER_RTT.h。
- 已在 main 里调用 SEGGER_RTT_Init()。

未完成：
- 还没有调用 SEGGER_RTT_WriteString() 或 SEGGER_RTT_printf() 输出内容。
- 还没有把标准 printf 重定向到 RTT（可选）。

## 2. 你的工程现状（基于代码分析）
- RTT 头文件包含：Core/Src/main.c
- RTT 初始化调用：Core/Src/main.c
- RTT 配置：tool/RTT/SEGGER_RTT_Conf.h
  - 上行通道数：3
  - 下行通道数：3
  - 上行默认缓冲区：1024 字节
  - 下行默认缓冲区：16 字节
  - 默认模式：SEGGER_RTT_MODE_NO_BLOCK_SKIP（非阻塞，满了就丢）

这套配置对电赛调试是合理的，优先保证实时性，不会因为日志卡死主循环。

## 3. 最小可用（5分钟跑通）

### 3.1 目标侧代码
在 main.c 里加最小测试输出（建议放在 USER CODE BEGIN 2 和 while 循环内）：

```c
#include "SEGGER_RTT.h"

int main(void)
{
    HAL_Init();
    SEGGER_RTT_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_USART1_UART_Init();

    SEGGER_RTT_WriteString(0, "RTT online\r\n");

    while (1)
    {
        SEGGER_RTT_printf(0, "tick=%lu\r\n", HAL_GetTick());
        HAL_Delay(500);
    }
}
```

### 3.2 主机侧工具（J-Link RTT Viewer）
1. 打开 J-Link RTT Viewer。
2. 连接参数建议：
   - Device: STM32F407VE
   - Target Interface: SWD
   - Speed: 8000 kHz（与你当前 J-Link 命令一致）
3. Start 后看 Channel 0 窗口。

如果无输出，先复位目标，再重新 Start。

## 4. API 该怎么选

### 4.1 最常用
- SEGGER_RTT_WriteString(0, "text\r\n")
  - 最轻量，适合固定字符串。
- SEGGER_RTT_printf(0, "v=%d\r\n", v)
  - 带格式化，方便但开销略大。

### 4.2 输入交互（主机 -> 单片机）
- SEGGER_RTT_HasKey()
- SEGGER_RTT_GetKey()
- SEGGER_RTT_Read()

可以做一个“调参命令口”，例如在运行中接收字符切换 PID 参数组。

## 5. 推荐日志分层（电赛实战）

建议你把日志分三类：
- Channel 0：普通运行日志（info）
- Channel 1：高频数据流（波形/采样值，给 RTT Logger）
- Channel 2：错误和告警（error）

优点：
- 避免所有信息挤在一个终端。
- 高频数据不干扰普通日志阅读。

## 6. 进阶用法

### 6.1 多通道配置
默认只有 0 通道开箱即用，1/2 通道建议手动配置：

```c
static char up1[2048];
static char down1[64];

SEGGER_RTT_ConfigUpBuffer(1, "Data", up1, sizeof(up1), SEGGER_RTT_MODE_NO_BLOCK_TRIM);
SEGGER_RTT_ConfigDownBuffer(1, "Cmd", down1, sizeof(down1), SEGGER_RTT_MODE_NO_BLOCK_SKIP);
```

说明：
- NO_BLOCK_TRIM：缓冲区不足时尽量写入可写部分。
- NO_BLOCK_SKIP：缓冲区不足时整包丢弃。

### 6.2 虚拟终端（一个通道分多个窗口）
在 Channel 0 上可用终端 ID 0~9：

```c
SEGGER_RTT_TerminalOut(0, "[INFO] init ok\r\n");
SEGGER_RTT_TerminalOut(1, "[WARN] adc drift\r\n");
SEGGER_RTT_TerminalOut(2, "[ERR ] over current\r\n");
```

### 6.3 彩色日志

```c
SEGGER_RTT_printf(0, RTT_CTRL_TEXT_BRIGHT_GREEN "[OK] motor ready\r\n" RTT_CTRL_RESET);
SEGGER_RTT_printf(0, RTT_CTRL_TEXT_BRIGHT_RED   "[ERR] sensor timeout\r\n" RTT_CTRL_RESET);
```

### 6.4 printf 重定向到 RTT（可选）
你现在并没有做 printf 重定向。若你希望保留 printf 习惯，可在工程中新增 retarget 文件，将底层输出导向 SEGGER_RTT_Write。

注意：
- 你当前工具链是 ARM Compiler 5。
- 不同库（microlib/标准库）重定向函数名不同，常见是 fputc 或 _write。
- 建议优先直接用 SEGGER_RTT_printf，最省心。

### 6.5 性能优化建议
- 高频日志尽量用 Write/WriteString，少用复杂格式化。
- 批量发送优于单字符发送。
- 采样类数据建议独立通道 + RTT Logger 写文件。
- 缓冲区大小按峰值吞吐调整（1KB 常常偏小，高速采样可 2KB~8KB）。

### 6.6 RTT Viewer 的电赛信号题进阶技巧

RTT Viewer 不只是“看串口日志”，在信号题里更适合当成一个低扰动的观测台和调参台。

#### 6.6.1 通道分工要固定

建议你把通道职责固定下来，后续调试会省很多时间：

- Channel 0：人能直接读的运行日志、状态切换、错误提示。
- Channel 1：高频采样摘要、FFT 结果、峰值、幅值、频点信息。
- Channel 2：错误码、故障原因、保护触发记录。

这样做的好处是：

- 不同信息不会互相淹没。
- 高频数据可以单独开关，不影响主日志阅读。
- 出故障时可以快速切换到错误通道排查。

#### 6.6.2 虚拟终端适合做状态分层

如果你在 Channel 0 上输出多类信息，建议用虚拟终端区分：

- 终端 0：普通信息。
- 终端 1：告警。
- 终端 2：严重错误。

在比赛现场，这比把所有内容堆在一个窗口里更容易看出问题。

#### 6.6.3 高频数据不要直接刷原始数组

电赛信号题里最容易把 RTT 搞卡的写法，是把 ADC 原始数组一帧一帧全部打印出来。

更合理的做法是只输出摘要：

- 峰值。
- 均值。
- RMS。
- 频点。
- 判定结果。

如果确实要看波形，建议：

- 每隔 N 帧打印一次。
- 只打印关键采样点。
- 先写入 Channel 1，再用 RTT Logger 保存成文件做离线分析。

#### 6.6.4 用 RTT Logger 做离线分析

当你需要分析 FFT、扫频结果或控制环稳定性时，RTT Viewer 可以直接配合 RTT Logger 把 Channel 1 数据落盘。

推荐流程：

1. 在程序里固定输出一行一帧的摘要数据。
2. RTT Viewer 负责实时看状态。
3. RTT Logger 负责把 Channel 1 数据存成文件。
4. 后续用 Excel、Python 或 MATLAB 做离线画图。

这样比“现场边跑边猜”更稳定。

#### 6.6.5 在线调参时只改小范围参数

RTT Viewer 的输入通道适合做调参，但不要一上来就允许修改所有大变量。

更稳妥的做法是只开放这些参数：

- 滤波系数。
- 阈值。
- 扫频步进。
- 控制环开关。
- 采样窗口长度。

不建议直接在线改：

- 大数组。
- 中断里使用的全局结构体。
- 正在被 DMA 读写的数据缓冲。

#### 6.6.6 连接方式优先选 Attach，而不是重启式连接

如果你已经在跑控制逻辑，尽量使用“附加到现有 J-Link 会话”的方式查看 RTT。

这样可以减少：

- 对控制环的干扰。
- 重新下载造成的状态丢失。
- 调试窗口打开后程序重新初始化带来的偶发问题。

#### 6.6.7 看到日志但感觉有延迟时的处理顺序

如果 RTT Viewer 有日志，但你觉得节拍慢、抖动大，按这个顺序排查：

1. 看回调里是不是打印太多。
2. 看是不是用了阻塞模式。
3. 看 Channel 1 缓冲区是不是太小。
4. 看是否同时开了多个读取 RTT 的主机程序。
5. 看主循环里是不是没有及时调用 multiTimerYield()。

## 7. 常见问题排查（非常关键）

### 7.1 RTT Viewer 看不到输出
按顺序检查：
1. 是否真正调用了输出函数，而不是只 Init。
2. 设备名是否正确（STM32F407VE）。
3. 接口和速度是否匹配（SWD/8000）。
4. 是否有多个主机程序同时读取 RTT（会互相“抢数据”）。
5. 低功耗模式是否导致调试访问异常。

### 7.2 程序运行正常但日志偶尔丢
这是默认非阻塞策略的预期行为。

可选改法：
- 提大 BUFFER_SIZE_UP。
- 换 SEGGER_RTT_MODE_NO_BLOCK_TRIM。
- 关键日志单独放低频通道。
- 不建议把关键控制路径改为 BLOCK 模式，避免实时性退化。

### 7.3 自动识别 RTT 控制块失败
可在 J-Link 侧手动指定搜索范围或地址：
- SetRTTSearchRanges
- SetRTTAddr

适用于：
- 特殊链接脚本
- 控制块放在非常规 RAM 区
- 自动搜索范围不覆盖

## 8. 适合你当前模板的建议落地顺序
1. 先跑通 Channel 0 文本日志。
2. 增加 Channel 1 做高频数据输出，配 RTT Logger。
3. 增加 Down 通道做在线参数命令（如 kp/ki 切换）。
4. 再决定是否做 printf 全局重定向。

## 9. 官方资料（建议收藏）
- SEGGER RTT 技术总览：
  https://www.segger.com/products/debug-probes/j-link/technology/about-real-time-transfer/
- SEGGER RTT 知识库（API/排障最全）：
  https://kb.segger.com/RTT
- RTT 源码仓库：
  https://github.com/SEGGERMicro/RTT

## 10. 给电赛的实战建议
- 把 RTT 当成“开发期主日志口”，USART 当成“对外通信口”。
- 控制环内不要频繁 printf，建议定时抽样上报。
- 错误日志要有编号，便于赛场快速定位。
- 关键参数支持 RTT 下行在线修改，调参效率会明显提升。
