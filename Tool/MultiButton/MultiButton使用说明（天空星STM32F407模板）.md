# MultiButton 使用说明（天空星STM32F407模板）

## 1. 结论先说

你当前工程已经具备使用 MultiButton 的基础条件：

- 库文件已存在：`tool/MultiButton/multi_button.c`、`tool/MultiButton/multi_button.h`
- 板载按键引脚已配置：`sky_key_Pin`（PA0）
- 你已有主循环调度框架（含 app_timer），很适合接入按键状态机

MultiButton 的核心思路是：

1. 每 5ms 调一次 `button_ticks()`
2. 它在内部做去抖和状态机
3. 触发事件回调（单击、双击、长按等）

## 2. 这个库能识别哪些按键事件

根据你工程里的 `multi_button.h`，可用事件有：

- `BTN_PRESS_DOWN`：按下瞬间
- `BTN_PRESS_UP`：抬起瞬间
- `BTN_PRESS_REPEAT`：重复按下序列（用于三击及以上）
- `BTN_SINGLE_CLICK`：单击完成
- `BTN_DOUBLE_CLICK`：双击完成
- `BTN_LONG_PRESS_START`：长按起点（触发一次）
- `BTN_LONG_PRESS_HOLD`：长按保持（每个 tick 都触发）

## 3. 你的工程里要怎么接

建议接入顺序：

1. 在合适模块（推荐新建 key 模块）里定义 `Button` 实例。
2. 实现 GPIO 电平读取函数。
3. `button_init()` 初始化。
4. `button_attach()` 绑定事件回调。
5. `button_start()` 启动按键状态机。
6. 每 5ms 调 `button_ticks()`。

## 4. 最小可用示例（基于你的 PA0 按键）

下面示例可以直接改造成你的工程代码：

```c
#include "multi_button.h"
#include "main.h"
#include "SEGGER_RTT.h"

static Button g_skyKey;

static uint8_t SkyKey_ReadLevel(uint8_t button_id)
{
    (void)button_id;
    return (uint8_t)HAL_GPIO_ReadPin(sky_key_GPIO_Port, sky_key_Pin);
}

static void OnSingleClick(Button *btn, void *user_data)
{
    (void)btn;
    (void)user_data;
    SEGGER_RTT_WriteString(0, "[KEY] single click\r\n");
}

static void OnLongStart(Button *btn, void *user_data)
{
    (void)btn;
    (void)user_data;
    SEGGER_RTT_WriteString(0, "[KEY] long press start\r\n");
}

void Key_Init(void)
{
    // active_level 需要按硬件实际调整：
    // 常见是按下为低电平 -> active_level = 0
    button_init(&g_skyKey, SkyKey_ReadLevel, 0, 0);

    button_attach(&g_skyKey, BTN_SINGLE_CLICK, OnSingleClick, NULL);
    button_attach(&g_skyKey, BTN_LONG_PRESS_START, OnLongStart, NULL);

    (void)button_start(&g_skyKey);
}

void Key_Poll5ms(void)
{
    button_ticks();
}
```

## 5. 每 5ms 调 button_ticks 的建议做法

你当前有 app_timer 中间件，推荐把 `button_ticks()` 绑定到一个 5ms 的周期任务。

两种可行方式：

- 方式 A（推荐）：在 app_timer 增加一个 5ms 定时回调，只调用 `button_ticks()`。
- 方式 B：在主循环中用软计数每 5ms 调一次 `button_ticks()`。

注意：

- 不要漏调；漏调会让单双击、长按阈值不准。
- 调用间隔尽量稳定在 5ms 左右。

## 6. 关键配置参数（在 multi_button.h）

当前默认值：

- `TICKS_INTERVAL = 5` ms
- `DEBOUNCE_TICKS = 3`
- `SHORT_TICKS = 300 / 5`
- `LONG_TICKS = 1000 / 5`

含义：

- 去抖时间约 15ms
- 单双击判定窗口约 300ms
- 长按起点约 1000ms

如果你把调用周期改成 10ms，必须同步修改 `TICKS_INTERVAL`，否则判定时间会偏差。

## 7. 常见坑（第一次用最容易踩）

1. `active_level` 写反

    - 症状：按下没反应，松手触发事件。
    - 处理：把 `button_init(..., active_level, ...)` 的 active_level 在 0/1 之间切换验证。

2. `button_ticks()` 没有稳定 5ms 调用

    - 症状：单双击乱判、长按不稳定。
    - 处理：固定节拍调用，不要被大段阻塞代码打断。

3. 在 `BTN_LONG_PRESS_HOLD` 回调里做重活

    - 这个事件每个 tick 都触发，默认 5ms 一次（200Hz）。
    - 处理：回调里节流，或只置位标志到主循环处理。

4. 中断里做太多操作

    - 如果 `button_ticks()` 在中断里调用，回调也在中断上下文执行。
    - 处理：回调中只置位事件，业务在主循环做。

## 8. 电赛实战建议（按键管理）

### 8.1 用按键做“模式切换”而非“直接控制细节”

建议映射：

- 单击：切换显示页面
- 双击：切换工作模式（采样/识别/校准）
- 长按开始：执行危险动作确认（复位参数、开始扫频）

### 8.2 回调里只改状态，不直接做耗时算法

例如回调里只做：

- `g_mode = MODE_CALIB;`
- `g_event |= EVT_START_SWEEP;`

不要在回调里直接做 FFT、扫频全流程、Flash 写入。

### 8.3 三击及以上用 repeat 计数

库原生只直接给单击/双击事件。

要识别三击：

- 用 `BTN_PRESS_REPEAT` 回调
- 配合 `button_get_repeat_count()` 判断是否为 3

### 8.4 与 RTT 联动调试

建议在按键回调中通过 RTT 输出简短日志：

- `[KEY] single`
- `[KEY] double`
- `[KEY] long`

这样能快速验证时序和判定是否正确。

## 9. 针对你当前工程的落地清单

1. 新建 `key_app.c/.h`（或放入现有 app 模块）。
2. 实现 `Key_Init()`，完成 `button_init/attach/start`。
3. 在系统初始化后调用 `Key_Init()`。
4. 在固定 5ms 节拍里调用 `button_ticks()`。
5. RTT 观察单击、双击、长按输出是否符合预期。

## 10. 参考

- 官方仓库（API 与状态机说明）：
    [https://github.com/0x1abin/MultiButton](https://github.com/0x1abin/MultiButton)
- 本工程内源码：
  - `tool/MultiButton/multi_button.h`
  - `tool/MultiButton/multi_button.c`
  - `Core/Inc/main.h`
  - `Core/Src/gpio.c`
