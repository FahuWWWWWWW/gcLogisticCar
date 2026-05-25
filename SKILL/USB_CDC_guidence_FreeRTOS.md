好的，文档内容已完整读取。这是一份关于 STM32 USB CDC 虚拟串口的入门教程，涵盖 CubeMX 配置、发送/接收机制及注意事项。现在我来为你生成两份完整的进阶指导文件。

---

## FreeRTOS 方向指导文件

```markdown
# STM32 USB CDC 开发指导手册 —— FreeRTOS 方向

> 作者：基于闲鱼AMAGI原始文档扩展整理  
> 适用芯片：STM32F1 / F4 / H7 / G4 等内置 USB 系列  
> 适用环境：CubeMX + Keil / IAR + FreeRTOS（CMSIS-RTOS v1/v2）

---

## 一、FreeRTOS + USB CDC 架构总览
```

┌─────────────────────────────────────────────────────┐
│ USB 中断 (硬件层) │
│ CDC_Receive_FS() ←──── USB 硬件触发 │
└──────────────┬──────────────────────────────────────┘
│ xQueueSendFromISR / xStreamBufferSendFromISR
▼
┌─────────────────────────┐ ┌─────────────────────────┐
│ CDC RX Task │ │ CDC TX Task │
│ （阻塞等待队列数据） │ │ （阻塞等待发送队列） │
│ → 业务逻辑处理 │ │ → 调用 CDC_Transmit │
└─────────────────────────┘ └─────────────────────────┘

```

核心思路：**中断只负责搬运数据到队列/流缓冲，任务负责处理和发送。**

---

## 二、CubeMX 配置（FreeRTOS 专项）

### 2.1 在裸机配置基础上额外配置

1. **Middleware → FreeRTOS** → 启用，接口选 **CMSIS_V2**（推荐）
2. **USB 中断优先级**：FreeRTOS 要求调用 FromISR API 的中断优先级 **数值 ≥ configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY（通常为 5）**

```

NVIC → USB interrupt priority: 5（或更高数值，即更低优先级）

````

> ⚠️ H7 系列注意：USB_OTG_HS_IRQn 优先级同样需要设置在 FreeRTOS 安全范围内。

3. **堆空间**：FreeRTOS 有自己的堆（`configTOTAL_HEAP_SIZE`），C Heap 可适当减小。建议 FreeRTOS 堆 ≥ 8KB。

---

## 三、核心数据结构：流缓冲区（推荐）

FreeRTOS 10.x+ 提供 **Stream Buffer**，天然适合字节流型 USB CDC 数据。

### 3.1 创建流缓冲区

```c
// cdc_interface.c
#include "stream_buffer.h"

#define CDC_RX_STREAM_SIZE  512
#define CDC_TX_STREAM_SIZE  512
#define CDC_TRIGGER_LEVEL   1   // 收到任意1字节即唤醒任务

StreamBufferHandle_t cdc_rx_stream;
StreamBufferHandle_t cdc_tx_stream;

void CDC_Interface_Init(void)
{
    cdc_rx_stream = xStreamBufferCreate(CDC_RX_STREAM_SIZE, CDC_TRIGGER_LEVEL);
    cdc_tx_stream = xStreamBufferCreate(CDC_TX_STREAM_SIZE, CDC_TRIGGER_LEVEL);
    configASSERT(cdc_rx_stream != NULL);
    configASSERT(cdc_tx_stream != NULL);
}
````

### 3.2 接收回调：从 ISR 写入流缓冲

```c
// usbd_cdc_if.c
extern StreamBufferHandle_t cdc_rx_stream;

static int8_t CDC_Receive_FS(uint8_t *Buf, uint32_t *Len)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    xStreamBufferSendFromISR(cdc_rx_stream,
                             Buf,
                             (size_t)*Len,
                             &xHigherPriorityTaskWoken);

    USBD_CDC_SetRxBuffer(&hUsbDeviceFS, &Buf[0]);
    USBD_CDC_ReceivePacket(&hUsbDeviceFS);

    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);  // 立即调度高优先级任务
    return USBD_OK;
}
```

---

## 四、FreeRTOS 进阶模式一：RX / TX 解耦双任务

### 4.1 RX 处理任务

```c
void vCDC_RxTask(void *pvParameters)
{
    uint8_t rxBuf[256];
    size_t  rxLen;

    for (;;) {
        // 阻塞等待数据，最长 portMAX_DELAY
        rxLen = xStreamBufferReceive(cdc_rx_stream,
                                     rxBuf,
                                     sizeof(rxBuf),
                                     portMAX_DELAY);
        if (rxLen > 0) {
            // 在这里做任何耗时处理：LCD、Flash、协议解析等
            CDC_ProcessData(rxBuf, rxLen);
        }
    }
}
```

### 4.2 TX 发送任务（解决连续发送丢包问题）

```c
// 发送信号量，由 TransmitCplt 回调释放
SemaphoreHandle_t cdc_tx_sem;

void vCDC_TxTask(void *pvParameters)
{
    uint8_t txBuf[256];
    size_t  txLen;

    cdc_tx_sem = xSemaphoreCreateBinary();
    xSemaphoreGive(cdc_tx_sem);  // 初始释放，允许第一次发送

    for (;;) {
        txLen = xStreamBufferReceive(cdc_tx_stream,
                                     txBuf,
                                     sizeof(txBuf),
                                     portMAX_DELAY);
        if (txLen > 0) {
            xSemaphoreTake(cdc_tx_sem, portMAX_DELAY);  // 等待上一帧发完
            CDC_Transmit_FS(txBuf, (uint16_t)txLen);
        }
    }
}

// usbd_cdc_if.c — TransmitCplt 释放信号量
extern SemaphoreHandle_t cdc_tx_sem;

static int8_t CDC_TransmitCplt_FS(uint8_t *Buf, uint32_t *Len, uint8_t epnum)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xSemaphoreGiveFromISR(cdc_tx_sem, &xHigherPriorityTaskWoken);
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    return USBD_OK;
}
```

### 4.3 对外提供线程安全的发送接口

```c
// 任何任务均可调用，线程安全
BaseType_t CDC_Send(const uint8_t *data, size_t len)
{
    if (cdc_tx_stream == NULL) return pdFAIL;
    size_t sent = xStreamBufferSend(cdc_tx_stream, data, len, pdMS_TO_TICKS(100));
    return (sent == len) ? pdPASS : pdFAIL;
}

// ISR 中调用
BaseType_t CDC_SendFromISR(const uint8_t *data, size_t len)
{
    BaseType_t xHPTW = pdFALSE;
    xStreamBufferSendFromISR(cdc_tx_stream, data, len, &xHPTW);
    portYIELD_FROM_ISR(xHPTW);
    return pdPASS;
}
```

---

## 五、FreeRTOS 进阶模式二：消息队列协议解析

适用于上位机通过 CDC 发送结构化命令包。

### 5.1 定义命令结构

```c
// protocol.h
#define CMD_HEADER  0xAA
#define CMD_TAIL    0x55

typedef struct {
    uint8_t  cmd;
    uint8_t  len;
    uint8_t  data[32];
    uint8_t  checksum;
} CmdPacket_t;

// 解析结果枚举
typedef enum { PARSE_OK, PARSE_NEED_MORE, PARSE_ERROR } ParseResult_t;
```

### 5.2 状态机解析器（RX 任务内调用）

```c
ParseResult_t CDC_ParseFrame(uint8_t byte, CmdPacket_t *out)
{
    static enum { S_HEADER, S_CMD, S_LEN, S_DATA, S_CHECKSUM, S_TAIL } state = S_HEADER;
    static CmdPacket_t pkt;
    static uint8_t data_idx = 0;
    static uint8_t checksum = 0;

    switch (state) {
        case S_HEADER:
            if (byte == CMD_HEADER) { state = S_CMD; checksum = 0; }
            break;
        case S_CMD:
            pkt.cmd = byte; checksum ^= byte; state = S_LEN; break;
        case S_LEN:
            pkt.len = byte; checksum ^= byte; data_idx = 0;
            state = (byte > 0) ? S_DATA : S_CHECKSUM; break;
        case S_DATA:
            pkt.data[data_idx++] = byte; checksum ^= byte;
            if (data_idx >= pkt.len) state = S_CHECKSUM; break;
        case S_CHECKSUM:
            pkt.checksum = byte;
            state = (byte == checksum) ? S_TAIL : S_HEADER; break;
        case S_TAIL:
            state = S_HEADER;
            if (byte == CMD_TAIL) { *out = pkt; return PARSE_OK; }
            return PARSE_ERROR;
    }
    return PARSE_NEED_MORE;
}
```

### 5.3 解析任务 + 命令分发队列

```c
QueueHandle_t cmd_queue;

void vCDC_ParseTask(void *pvParameters)
{
    uint8_t byte;
    CmdPacket_t pkt;
    cmd_queue = xQueueCreate(10, sizeof(CmdPacket_t));

    for (;;) {
        // 逐字节从 RX 流缓冲读取
        if (xStreamBufferReceive(cdc_rx_stream, &byte, 1, portMAX_DELAY) == 1) {
            if (CDC_ParseFrame(byte, &pkt) == PARSE_OK) {
                xQueueSend(cmd_queue, &pkt, 0);  // 非阻塞投递
            }
        }
    }
}

void vCDC_CmdDispatchTask(void *pvParameters)
{
    CmdPacket_t pkt;
    for (;;) {
        if (xQueueReceive(cmd_queue, &pkt, portMAX_DELAY) == pdTRUE) {
            switch (pkt.cmd) {
                case 0x01: /* LED 控制 */ break;
                case 0x02: /* 读取传感器 */ break;
                default: break;
            }
        }
    }
}
```

---

## 六、FreeRTOS 进阶模式三：线程安全 printf

```c
// cdc_printf.c
#include <stdarg.h>
#include <stdio.h>

static MutexHandle_t print_mutex = NULL;

void CDC_Printf_Init(void)
{
    print_mutex = xSemaphoreCreateMutex();
}

void CDC_Printf(const char *fmt, ...)
{
    static char buf[256];
    va_list args;

    if (xSemaphoreTake(print_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        va_start(args, fmt);
        int len = vsnprintf(buf, sizeof(buf), fmt, args);
        va_end(args);

        if (len > 0)
            CDC_Send((uint8_t *)buf, (size_t)len);

        xSemaphoreGive(print_mutex);
    }
}
```

用法：

```c
CDC_Printf("Task: %s, Heap: %u\r\n", pcTaskGetName(NULL), xPortGetFreeHeapSize());
```

---

## 七、FreeRTOS 进阶模式四：USB 连接状态检测

```c
// 在任务中检测 USB 是否真正连接到主机
#include "usbd_core.h"

bool CDC_IsConnected(void)
{
    extern USBD_HandleTypeDef hUsbDeviceFS;
    return (hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED);
}

// 等待 USB 枚举完成再开始发送
void vYourTask(void *pvParameters)
{
    // 等待 USB 连接
    while (!CDC_IsConnected()) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    CDC_Printf("USB CDC Ready!\r\n");

    for (;;) {
        // 正常业务逻辑
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
```

---

## 八、FreeRTOS 任务优先级建议

| 任务                    | 优先级 | 说明                         |
| ----------------------- | ------ | ---------------------------- |
| vCDC_TxTask             | 3      | 专职发送，优先级稍高保证及时 |
| vCDC_RxTask / ParseTask | 3      | 与 TX 同级，相互不阻塞       |
| vCDC_CmdDispatchTask    | 2      | 业务处理，优先级可稍低       |
| 其他业务任务            | 1~2    | 按需分配                     |
| IDLE 任务               | 0      | FreeRTOS 系统保留            |

---

## 九、常见 FreeRTOS + USB 坑点

| 问题                          | 原因                               | 解决                                      |
| ----------------------------- | ---------------------------------- | ----------------------------------------- |
| 调用 xQueueSend 在 ISR 中崩溃 | 使用了非 FromISR 版本              | 改用 xQueueSendFromISR                    |
| USB 中断优先级设置报 assert   | 优先级数值 < configMAX*SYSCALL*... | USB 中断优先级数值调大（如设为5）         |
| 流缓冲满了新数据丢失          | 任务处理不及时或缓冲太小           | 增大 Stream Buffer，提高 RX 任务优先级    |
| 多任务同时 CDC_Send 数据乱序  | 无互斥保护                         | 使用 Mutex 或统一经 Stream Buffer         |
| vTaskDelay 后 USB 枚举失败    | Systick 被 FreeRTOS 接管           | 正常现象，FreeRTOS 的 Tick 已接管 Systick |

---

## 十、FreeRTOS 开发检查清单

- [ ] USB 中断优先级 ≥ configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY（数值上）
- [ ] ISR 中全部使用 `FromISR` 版 API
- [ ] ISR 末尾调用 `portYIELD_FROM_ISR`
- [ ] `CDC_Receive_FS` 末尾调用 `USBD_CDC_ReceivePacket`
- [ ] Stream Buffer / Queue 在使用前已完成初始化
- [ ] 发送有 Semaphore 保护，避免 USBD_BUSY
- [ ] printf/CDC_Send 有 Mutex 保护（多任务场景）
- [ ] FreeRTOS Heap ≥ 8KB（configTOTAL_HEAP_SIZE）
- [ ] 上电后等待 USB 枚举完成（dev_state == CONFIGURED）再发送
