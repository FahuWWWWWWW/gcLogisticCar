# RingBuffer库选型与移植使用指南（lwrb）

## 1. 选型结论

本工程引入的 RingBuffer 库为 **LwRB (MaJerle/lwrb)**。

- 仓库地址: [MaJerle/lwrb](https://github.com/MaJerle/lwrb)

- 许可证: MIT License

- GitHub 热度（查询时间 2026-03-27）:

  - stars: 1410
  - forks: 326

- 适用性:

  - 纯 C 实现，嵌入式友好
  - 无动态内存分配要求（可使用静态数组）
  - 提供线性块接口，天然适合 DMA 收发搬运
  - 文档和测试用例完善，长期维护版本稳定

## 2. 已放入本工程的文件

目录: `tool/RingBuffer/lwrb`

- `src/include/lwrb/lwrb.h`
- `src/lwrb/lwrb.c`
- `LICENSE`

说明:

- 已在 `lwrb.h` 中增加 AC5 友好处理：

  - 当检测到 ARM Compiler 5（`__CC_ARM`）时，默认关闭 C11 原子路径（`LWRB_DISABLE_ATOMIC`）
  - 这样可避免 AC5 缺少 `<stdatomic.h>` 导致的编译失败

## 3. 接入工程（EIDE）

### 3.1 头文件路径

在工程 include path 增加:

- `tool/RingBuffer/lwrb/src/include`

### 3.2 源文件

在工程源文件列表增加:

- `tool/RingBuffer/lwrb/src/lwrb/lwrb.c`

### 3.3 可选编译宏

如果你的工具链支持 C11 原子，也可不定义。
如果想强制统一关闭原子路径，可加宏:

- `LWRB_DISABLE_ATOMIC`

## 4. 基础使用

```c
#include "lwrb/lwrb.h"

static lwrb_t s_rb;
static uint8_t s_rb_mem[1024];

void RB_Init(void)
{
    lwrb_init(&s_rb, s_rb_mem, sizeof(s_rb_mem));
}

void RB_WriteBytes(const uint8_t *data, size_t len)
{
    lwrb_write(&s_rb, data, len);
}

size_t RB_ReadBytes(uint8_t *out, size_t max_len)
{
    return lwrb_read(&s_rb, out, max_len);
}
```

## 5. 电赛常用场景模板

---

### 场景A: 串口 DMA + IDLE 接收 + RingBuffer

用途: 连续接收上位机/模块数据（如 VOFA、协议帧）并解耦解析逻辑。

```c
// DMA接收到临时缓冲（例如256字节）
static uint8_t uart_dma_chunk[256];

// IDLE中断里拿到本次新增字节数 rx_len 后:
void Uart_RxIdleCallback(size_t rx_len)
{
    size_t wrote = lwrb_write(&s_rb, uart_dma_chunk, rx_len);

    // wrote < rx_len 表示发生拥塞，需做丢包统计或扩容
    if (wrote < rx_len) {
        // TODO: overflow counter++
    }
}

// 主循环解析
void Uart_ParseTask(void)
{
    uint8_t temp[64];
    size_t n;

    while ((n = lwrb_read(&s_rb, temp, sizeof(temp))) > 0) {
        // TODO: 协议解析
    }
}
```

建议:

- DMA 缓冲用于“搬运”；RingBuffer 用于“排队”。
- 解析放在主循环/任务，不要放在中断里做重活。

---

### 场景B: ADC DMA 半传输/全传输回调 + RingBuffer

用途: 将连续采样流异步搬运到处理层（滤波/FFT/判决）。

```c
static lwrb_t s_adc_rb;
static uint8_t s_adc_rb_mem[4096];

// 示例: ADC DMA缓冲是 uint16_t adc_dma_buf[1024]
extern uint16_t adc_dma_buf[1024];

void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
    const uint8_t *p = (const uint8_t *)&adc_dma_buf[0];
    size_t bytes = (1024 / 2) * sizeof(uint16_t);
    (void)lwrb_write(&s_adc_rb, p, bytes);
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    const uint8_t *p = (const uint8_t *)&adc_dma_buf[1024 / 2];
    size_t bytes = (1024 / 2) * sizeof(uint16_t);
    (void)lwrb_write(&s_adc_rb, p, bytes);
}

void Adc_ProcessTask(void)
{
    uint16_t block[128];
    size_t want = sizeof(block);
    size_t got;

    // 按整块读，便于后续DSP处理
    while ((got = lwrb_read(&s_adc_rb, block, want)) == want) {
        // TODO: 滤波、FFT、频率估计、送VOFA显示
    }
}
```

建议:

- 采样写入与算法读取尽量保持单写单读模型。
- 算法处理速度要大于平均输入速率，否则任何缓冲最终都会满。

## 6. 关键注意事项（移植必看）

### 6.1 容量认知

- LwRB 内部机制决定可用容量约为 `size - 1`，请不要按满容量估算。

### 6.2 并发模型

- 最稳妥模型: 单写者 + 单读者。
- 若存在多写者或多读者，需要在外层加锁（临界区/互斥量）。

### 6.3 中断与主循环

- 可以 ISR 写、主循环读。
- 但不要在 ISR 里执行复杂解析，只做写入和状态标记。

### 6.4 溢出策略

- 当 `lwrb_write` 返回值小于请求写入长度，说明缓冲不够。
- 必须制定策略：丢新数据，或丢旧数据（先读/skip再写），或扩大环形缓冲容量。

### 6.5 DMA高效接口

- 进阶可用 `lwrb_get_linear_block_write_address` + `lwrb_advance`，减少二次拷贝。
- 读侧可用 `lwrb_get_linear_block_read_address` + `lwrb_skip`。

### 6.6 工具链兼容

- AC5 默认不支持 `<stdatomic.h>`，本工程已在头文件中做默认关闭原子路径处理。
- 若改为 AC6/GCC，可按需恢复原子能力（不定义 `LWRB_DISABLE_ATOMIC`）。

## 7. 与当前工程结合建议

- 串口接收链路:
  - USART1 DMA/中断 -> LwRB -> 协议解析（Shell/自定义命令/VOFA控制）

- ADC采样链路:
  - ADC DMA -> LwRB -> DSP处理 -> VOFA输出（串口）

- 与你现有模块衔接:
  - 5ms调度可继续由 `app_timer` 驱动
  - Shell 保持 RTT 通道0
  - 波形显示优先走串口 VOFA，避免 RTT 与 shell 相互影响

## 8. 版权与合规

本目录中的 LwRB 源码来自原仓库并遵循 MIT License，许可证文件已包含在:

- `tool/RingBuffer/lwrb/LICENSE`

如果你后续二次分发本项目，请保留原版权和 MIT 许可文本。
