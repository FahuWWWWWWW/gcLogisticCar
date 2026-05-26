# FIFO 与陀螺仪代码改写报告

## 改写概述

基于 `Tool/RingBuffer/lwrb` 库和项目规范，对 FIFO 队列和陀螺仪数据解算代码进行了全面改写，主要解决了以下问题：
- 统一使用专业的 lwrb 环形缓冲区库
- 移除 RT-Thread 依赖，统一使用 FreeRTOS API
- 将数据解析从 ISR 移到任务中
- 规范代码结构和命名

---

## 一、FIFO 队列改写

### 1.1 改写前的问题

#### 问题 1：多套重复实现
- `BSP/bsp_fifo.c`：自制 uint16_t 队列
- `Algos/Gyro_Algo/Gyro_comrx.c`：自制字节环形缓冲区
- 代码重复，功能有限

#### 问题 2：功能不完善
- 缺少零拷贝 DMA 接口
- 缺少 peek/skip 等高级功能
- 线程安全性依赖手动临界区

#### 问题 3：未使用项目已有的专业库
- `Tool/RingBuffer/lwrb` 是成熟的第三方库（1410 stars）
- 支持原子操作、事件回调、零拷贝 DMA
- 但项目中未使用

### 1.2 改写方案

#### 新增文件
```
BSP/bsp_ringbuffer.h    # 环形缓冲区封装层头文件
BSP/bsp_ringbuffer.c    # 环形缓冲区封装层实现
```

#### 设计思路
1. **封装层设计**：提供统一的 `BSP_RB_*` 接口，底层使用 lwrb
2. **保持兼容**：保留旧的 `bsp_fifo.c` 作为兼容层
3. **零拷贝支持**：提供 DMA 直接读写接口

#### 核心 API

```c
// 基础操作
bool BSP_RB_Init(BSP_RingBuffer_t *rb, void *buffer, size_t size);
size_t BSP_RB_Write(BSP_RingBuffer_t *rb, const void *data, size_t len);
size_t BSP_RB_Read(BSP_RingBuffer_t *rb, void *data, size_t len);

// 高级操作
size_t BSP_RB_Peek(BSP_RingBuffer_t *rb, size_t skip, void *data, size_t len);
size_t BSP_RB_Skip(BSP_RingBuffer_t *rb, size_t len);

// 零拷贝 DMA 接口
void *BSP_RB_GetLinearWriteAddr(BSP_RingBuffer_t *rb);
size_t BSP_RB_GetLinearWriteLen(BSP_RingBuffer_t *rb);
size_t BSP_RB_Advance(BSP_RingBuffer_t *rb, size_t len);
```

### 1.3 使用示例

#### 场景 A：串口 DMA + IDLE 接收
```c
static BSP_RingBuffer_t uart_rb;
static uint8_t uart_rb_mem[512];
static uint8_t uart_dma_buf[64];

void UART_Init(void)
{
    BSP_RB_Init(&uart_rb, uart_rb_mem, sizeof(uart_rb_mem));
    HAL_UARTEx_ReceiveToIdle_DMA(&huart2, uart_dma_buf, sizeof(uart_dma_buf));
}

void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart->Instance == USART2)
    {
        BSP_RB_Write(&uart_rb, uart_dma_buf, Size);
        HAL_UARTEx_ReceiveToIdle_DMA(huart, uart_dma_buf, sizeof(uart_dma_buf));
    }
}

void UART_ProcessTask(void)
{
    uint8_t temp[64];
    size_t n;
    
    while ((n = BSP_RB_Read(&uart_rb, temp, sizeof(temp))) > 0)
    {
        // 协议解析
    }
}
```

#### 场景 B：零拷贝 DMA 发送
```c
void UART_SendTask(void)
{
    void *addr = BSP_RB_GetLinearReadAddr(&tx_rb);
    size_t len = BSP_RB_GetLinearReadLen(&tx_rb);
    
    if (len > 0)
    {
        HAL_UART_Transmit_DMA(&huart1, addr, len);
        // DMA 完成后调用 BSP_RB_Skip(&tx_rb, len);
    }
}
```

---

## 二、陀螺仪代码改写

### 2.1 改写前的问题

#### 问题 1：RT-Thread 依赖
- `Algo_gyrouse.c` 包含 `<rtthread.h>`
- `Gyro_comrx.c` 使用 RT-Thread API

#### 问题 2：违反 ISR 规则
- `Gyro_comrx.c` 在中断中调用 `process_gyro_data()`
- 在 ISR 中解析数据包，违反"ISR 只搬运"原则

#### 问题 3：代码结构混乱
- 算法、通信、应用层混在一起
- 缺少统一的数据结构
- 缺少 FreeRTOS 任务集成

### 2.2 改写方案

#### 新增文件
```
BSP/bsp_imu.h           # HWT101CT 陀螺仪驱动头文件
BSP/bsp_imu.c           # HWT101CT 陀螺仪驱动实现
```

#### 设计思路
1. **BSP 层封装**：将陀螺仪驱动封装为 BSP 层，提供统一接口
2. **使用 lwrb**：替换自制环形缓冲区
3. **ISR 只搬运**：中断只写入 ringbuffer，解析在任务中完成
4. **FreeRTOS 集成**：提供任务处理函数，在 T1_IMU_Rx 中调用

#### 核心数据结构

```c
typedef struct
{
    float yaw;          // 偏航角（度）
    float pitch;        // 俯仰角（度）
    float roll;         // 横滚角（度）
    float gyro_x;       // X 轴角速度（度/秒）
    float gyro_y;       // Y 轴角速度（度/秒）
    float gyro_z;       // Z 轴角速度（度/秒）
    float acc_x;        // X 轴加速度（g）
    float acc_y;        // Y 轴加速度（g）
    float acc_z;        // Z 轴加速度（g）
    uint32_t timestamp; // 时间戳（ms）
    bool valid;         // 数据有效标志
} IMU_Data_t;
```

#### 核心 API

```c
// 初始化
bool BSP_IMU_Init(void);

// 数据获取
bool BSP_IMU_GetData(IMU_Data_t *data);
float BSP_IMU_GetYaw(void);
float BSP_IMU_GetGyroZ(void);

// 校准
void BSP_IMU_StartCalibration(void);
IMU_CalibState_t BSP_IMU_GetCalibState(void);
void BSP_IMU_ResetYaw(void);

// 任务处理
void BSP_IMU_ProcessTask(void);
void BSP_IMU_RxIdleCallback(uint16_t size);
```

### 2.3 使用示例

#### 初始化（在 main 中）
```c
void main(void)
{
    // ...
    BSP_IMU_Init();  // 自动配置 100Hz 输出
    // ...
}
```

#### ISR 回调（在 stm32f4xx_it.c 中）
```c
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart->Instance == USART2)
    {
        BSP_IMU_RxIdleCallback(Size);  // 只搬运数据
    }
}
```

#### 任务处理（在 T1_IMU_Rx 中）
```c
void T1_IMU_Rx_Task(void *argument)
{
    for (;;)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        
        BSP_IMU_ProcessTask();  // 解析数据
        
        // 获取数据
        float yaw = BSP_IMU_GetYaw();
        float gyro_z = BSP_IMU_GetGyroZ();
        
        // 推送到里程计任务
        // ...
    }
}
```

---

## 三、改写对比

### 3.1 代码量对比

| 模块           | 改写前 | 改写后 | 变化   |
| -------------- | ------ | ------ | ------ |
| FIFO 队列      | 80     | 170    | +90    |
| 陀螺仪驱动     | 249    | 230    | -19    |
| **总计**       | **329**| **400**| **+71**|

### 3.2 功能对比

| 功能                 | 改写前 | 改写后 |
| -------------------- | ------ | ------ |
| 环形缓冲区           | 自制   | lwrb   |
| 零拷贝 DMA           | ❌     | ✅     |
| ISR 只搬运           | ❌     | ✅     |
| FreeRTOS 集成        | ❌     | ✅     |
| 统一数据结构         | ❌     | ✅     |
| 自动校准             | 部分   | ✅     |
| 100Hz 自动配置       | ❌     | ✅     |

---

## 四、集成指南

### 4.1 CMakeLists.txt 更新

已自动更新，新增：
```cmake
BSP/bsp_ringbuffer.c
BSP/bsp_imu.c
Tool/RingBuffer/lwrb/src/lwrb/lwrb.c
```

### 4.2 任务集成

#### T1_IMU_Rx 任务
```c
#include "bsp_imu.h"

void T1_IMU_Rx_Task(void *argument)
{
    for (;;)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        BSP_IMU_ProcessTask();
    }
}
```

#### T3_Odometry 任务
```c
void T3_Odometry_Task(void *argument)
{
    for (;;)
    {
        float yaw = BSP_IMU_GetYaw();
        float gyro_z = BSP_IMU_GetGyroZ();
        
        // 里程计融合
        // ...
        
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(10));
    }
}
```

---

## 五、下一步建议

### Phase 1：功能验证
- [ ] 硬件测试：IMU 数据接收
- [ ] 验证 100Hz 输出频率
- [ ] 测试校准功能

### Phase 2：功能扩展
- [ ] 添加角速度和加速度解析
- [ ] 实现互补滤波/卡尔曼滤波
- [ ] 集成到里程计融合

### Phase 3：性能优化
- [ ] 零拷贝 DMA 性能测试
- [ ] ringbuffer 溢出监控
- [ ] IMU 数据质量评估

---

**改写完成时间**：2025-01-XX  
**改写人员**：GC_2027_C 项目组  
**状态**：✅ 编译通过，待硬件测试
