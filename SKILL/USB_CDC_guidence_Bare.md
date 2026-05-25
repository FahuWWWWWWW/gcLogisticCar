## 裸机方向指导文件

```markdown
# STM32 USB CDC 开发指导手册 —— 裸机 (Bare-Metal) 方向

> 作者：基于闲鱼AMAGI原始文档扩展整理  
> 适用芯片：STM32F1 / F4 / H7 / G4 等内置 USB 系列  
> 适用环境：CubeMX + Keil / IAR，裸机（无OS）

---

## 一、原理速览

| 概念     | 说明                           |
| -------- | ------------------------------ |
| CDC 类   | USB 2.0 子类，仿真串口通信设备 |
| VPC      | Virtual Port COM，即虚拟串口   |
| 传输方向 | PC ↔ STM32，全双工             |
| 轮询间隔 | 最小 1ms（主机主动轮询）       |
| 单包上限 | 64 字节有效负载                |
| 波特率   | PC 端随意设置，不影响通信      |

---

## 二、CubeMX 配置（必做）

### 2.1 USB 外设选择

| 芯片型号  | 可用选项                | 推荐选择                       |
| --------- | ----------------------- | ------------------------------ |
| STM32F4xx | USB_OTG_FS / USB_OTG_HS | USB_OTG_FS，Mode → Device_Only |
| STM32H7xx | USB_OTG_HS              | Internal FS Phy → Device_Only  |
| STM32F1xx | USB                     | Device_Only                    |

> ⚠️ USB_OTG_HS 同样可以配置为全速模式，选哪个都行。

### 2.2 中间件配置

Middleware → USB_DEVICE → Class → **Communication Device Class (Virtual Port COM)**

### 2.3 时钟配置（关键）

USB 时钟频率 **必须配置为 48 MHz**，否则设备管理器显示黄色感叹号。
```

RCC → USB Clock Source → 48 MHz

```

### 2.4 堆空间配置（常见踩坑）

USB 枚举时使用 `malloc` 申请内存，默认堆太小会导致枚举失败：

```

Project Manager → Advanced Settings → Linker Settings
Minimum Heap Size: 0x400 → 改为 0x800 或更大（推荐 0x1000）

````

---

## 三、核心 API 速查

文件路径：`USB_DEVICE/App/usbd_cdc_if.c`
头文件：`#include "usbd_cdc_if.h"`

### 3.1 发送函数

```c
// FS 版本（选了 USB_OTG_FS 时用）
uint8_t CDC_Transmit_FS(uint8_t *Buf, uint16_t Len);

// HS 版本（选了 USB_OTG_HS 时用）
uint8_t CDC_Transmit_HS(uint8_t *Buf, uint16_t Len);
````

返回值：`USBD_OK` / `USBD_BUSY` / `USBD_FAIL`

| 参数 Len        | 行为                  |
| --------------- | --------------------- |
| 0               | 发送空包（ZLP）       |
| 1~64            | 1 包                  |
| 65~128          | 自动拆包，约 2ms 发完 |
| > 64 的 64 倍数 | 末尾需手动追加空包    |

> ⚠️ 如果上一包未发完就再次调用，本次调用会被**直接丢弃**，无任何提示。

### 3.2 发送完成回调

```c
// usbd_cdc_if.c 中，初始为空，按需填充
static int8_t CDC_TransmitCplt_FS(uint8_t *Buf, uint32_t *Len, uint8_t epnum)
{
    // 整帧（包括拆包后的所有包）发完才进一次
    // 在此处触发下一帧发送，避免丢包且无需延时
    UNUSED(Buf);
    UNUSED(Len);
    UNUSED(epnum);
    return USBD_OK;
}
```

### 3.3 接收回调

```c
// usbd_cdc_if.c，每收到一包（≤64字节）触发一次
static int8_t CDC_Receive_FS(uint8_t *Buf, uint32_t *Len)
{
    // 注意：此处是中断上下文！仅做数据搬运，禁止耗时操作
    USBD_CDC_SetRxBuffer(&hUsbDeviceFS, &Buf[0]);
    USBD_CDC_ReceivePacket(&hUsbDeviceFS); // 必须调用，开启下一包接收
    return USBD_OK;
}
```

> ⚠️ 必须在回调末尾调用 `USBD_CDC_ReceivePacket`，否则后续数据不会再触发接收。

---

## 四、裸机进阶模式一：队列缓冲 + 主循环处理

适用场景：高频接收、需要粘包/拆包的场景。

### 4.1 环形缓冲区实现

```c
// ring_buffer.h
#define RB_SIZE 512

typedef struct {
    uint8_t  buf[RB_SIZE];
    uint16_t head;
    uint16_t tail;
} RingBuffer_t;

static inline void RB_Push(RingBuffer_t *rb, uint8_t *data, uint16_t len)
{
    for (uint16_t i = 0; i < len; i++) {
        rb->buf[rb->tail] = data[i];
        rb->tail = (rb->tail + 1) % RB_SIZE;
    }
}

static inline uint16_t RB_Pop(RingBuffer_t *rb, uint8_t *out, uint16_t max)
{
    uint16_t cnt = 0;
    while (rb->head != rb->tail && cnt < max) {
        out[cnt++] = rb->buf[rb->head];
        rb->head = (rb->head + 1) % RB_SIZE;
    }
    return cnt;
}
```

### 4.2 在接收回调中仅做搬运

```c
// usbd_cdc_if.c
extern RingBuffer_t cdc_rx_buf;

static int8_t CDC_Receive_FS(uint8_t *Buf, uint32_t *Len)
{
    RB_Push(&cdc_rx_buf, Buf, (uint16_t)*Len);   // 仅搬运，us级
    USBD_CDC_SetRxBuffer(&hUsbDeviceFS, &Buf[0]);
    USBD_CDC_ReceivePacket(&hUsbDeviceFS);
    return USBD_OK;
}
```

### 4.3 主循环中处理

```c
// main.c while(1) 中
uint8_t tmp[256];
uint16_t len = RB_Pop(&cdc_rx_buf, tmp, sizeof(tmp));
if (len > 0) {
    // 帧解析、命令处理等耗时逻辑放这里
    CDC_Transmit_FS(tmp, len);  // echo 回去
}
```

---

## 五、裸机进阶模式二：连续发送不丢包方案

### 方案 A：使用 TransmitCplt 回调链式触发（推荐）

```c
// 发送队列（简化示意）
typedef struct {
    uint8_t  data[64];
    uint16_t len;
    uint8_t  valid;
} TxSlot_t;

#define TX_QUEUE_DEPTH 8
TxSlot_t tx_queue[TX_QUEUE_DEPTH];
volatile uint8_t tx_head = 0, tx_tail = 0;

void CDC_PushTx(uint8_t *data, uint16_t len)
{
    uint8_t next = (tx_tail + 1) % TX_QUEUE_DEPTH;
    if (next == tx_head) return;  // 队列满，丢弃或等待
    memcpy(tx_queue[tx_tail].data, data, len);
    tx_queue[tx_tail].len   = len;
    tx_queue[tx_tail].valid = 1;
    tx_tail = next;

    // 若当前空闲则立即触发第一帧
    if (tx_head == (tx_tail - 1 + TX_QUEUE_DEPTH) % TX_QUEUE_DEPTH)
        CDC_Transmit_FS(tx_queue[tx_head].data, tx_queue[tx_head].len);
}

static int8_t CDC_TransmitCplt_FS(uint8_t *Buf, uint32_t *Len, uint8_t epnum)
{
    tx_queue[tx_head].valid = 0;
    tx_head = (tx_head + 1) % TX_QUEUE_DEPTH;
    if (tx_head != tx_tail)
        CDC_Transmit_FS(tx_queue[tx_head].data, tx_queue[tx_head].len);
    return USBD_OK;
}
```

### 方案 B：轮询 + 超时等待（简单场景）

```c
uint8_t CDC_TransmitSafe(uint8_t *buf, uint16_t len, uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick();
    while (CDC_Transmit_FS(buf, len) == USBD_BUSY) {
        if (HAL_GetTick() - start > timeout_ms) return USBD_FAIL;
    }
    return USBD_OK;
}
```

---

## 六、裸机进阶模式三：printf 重定向到 USB CDC

```c
// 在 usbd_cdc_if.c 或 main.c 中添加
#include <stdio.h>
#include "usbd_cdc_if.h"

int fputc(int ch, FILE *f)
{
    uint8_t c = (uint8_t)ch;
    uint32_t start = HAL_GetTick();
    while (CDC_Transmit_FS(&c, 1) == USBD_BUSY) {
        if (HAL_GetTick() - start > 10) break; // 超时保护
    }
    return ch;
}
```

Keil 工程设置：**Options → Target → Use MicroLIB** 勾选。

之后可直接使用 `printf("Value: %d\r\n", val);`

---

## 七、裸机进阶模式四：帧协议解析（命令行协议）

适用于上位机通过虚拟串口发送命令控制 STM32。

```c
// 简单 \r\n 结尾命令解析
#define CMD_MAX_LEN 128
static uint8_t cmd_buf[CMD_MAX_LEN];
static uint16_t cmd_idx = 0;

void CDC_ProcessByte(uint8_t byte)
{
    if (byte == '\r') return;  // 忽略 \r
    if (byte == '\n') {
        cmd_buf[cmd_idx] = '\0';
        CDC_HandleCommand((char *)cmd_buf);
        cmd_idx = 0;
        return;
    }
    if (cmd_idx < CMD_MAX_LEN - 1)
        cmd_buf[cmd_idx++] = byte;
}

void CDC_HandleCommand(char *cmd)
{
    if (strcmp(cmd, "LED_ON") == 0) {
        HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_SET);
        CDC_Transmit_FS((uint8_t *)"OK\r\n", 4);
    } else if (strcmp(cmd, "LED_OFF") == 0) {
        HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, GPIO_PIN_RESET);
        CDC_Transmit_FS((uint8_t *)"OK\r\n", 4);
    } else {
        CDC_Transmit_FS((uint8_t *)"ERR\r\n", 5);
    }
}
```

---

## 八、常见问题排查

| 现象                 | 原因                         | 解决方法                            |
| -------------------- | ---------------------------- | ----------------------------------- |
| 设备管理器黄色感叹号 | 堆空间不足 / 时钟未配 48MHz  | 增大 Heap，检查 USB 时钟            |
| 发送数据丢失         | 连续调用 CDC_Transmit 未等待 | 使用回调链式发送或加延时            |
| 接收多次回调         | 数据包 >64 字节正常拆包      | 加缓冲区合并逻辑                    |
| printf 无输出        | 未开 MicroLIB / fputc 未实现 | 勾选 MicroLIB，添加 fputc           |
| 上电后 USB 不枚举    | D+ 上拉未使能                | 检查 GPIO 或外部上拉电阻            |
| 大数据末尾丢失       | 末包正好 64 字节需发 ZLP     | 末尾追加 `CDC_Transmit_FS(NULL, 0)` |

---

## 九、裸机开发检查清单

- [ ] CubeMX USB 时钟配置为 48 MHz
- [ ] 堆空间 ≥ 0x800
- [ ] `CDC_Receive_FS` 末尾调用 `USBD_CDC_ReceivePacket`
- [ ] 接收回调内无耗时操作（仅做数据搬运）
- [ ] 连续发送使用回调链式方案，避免丢包
- [ ] 大于 64 字节末尾考虑 ZLP
- [ ] printf 重定向已配置 MicroLIB

```

---
```
