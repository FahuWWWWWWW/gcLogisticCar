# 外设驱动索引 (Peripherals Index)
# 版本：已按用户确认配置 + 原理图 GC-2026-SKY-0310 双重校验
# 最后更新：2027_GC_C 项目

---

## 🗺️ 完整引脚分配总表

| 功能模块 | 外设实例 | STM32引脚 | 说明 |
|----------|----------|-----------|------|
| Emm_V5×6 步进电机 | **CAN1** | PD0(RX) / PD1(TX) | 板载TJA1050，无需外接 |
| HWT101CT 陀螺仪 | **USART2** + DMA+IDLE | PA2(TX) / PA3(RX) | 100Hz，需配置输出频率 |
| 陶晶驰串口屏 | **USART5** | PC12(TX) / PD2(RX) | 已在PCB预留连接器 |
| GM65 二维码模块 | **USART3** | PB10(TX) / PB11(RX) | 4-pin PCB连接器 |
| 树莓派通信 | **USB_OTG_FS** CDC | PA11(DM) / PA12(DP) | `/dev/ttyACM0` |
| VL53L0X×4 测距 | **I2C1** 400kHz | PB6(SCL) / PB7(SDA) | Fast Mode，XSHUT×4 |
| 麦轮步进 STEP 信号 | **TIM1** PWM | PE9/PE11/PE13/PE14 | AF1 remap，4通道 |
| 手爪舵机 | **TIM12** CH1 | PB14 | 50Hz，500-2500μs |
| 旋转底座舵机 | **TIM13** CH1 | PA6 | 50Hz，±90° |
| 偏摆臂舵机 | **TIM14** CH1 | PA7 | 50Hz，±90° |
| 步进电机1 DIR/EN | GPIO | PE0 / PE1 | 高有效/低有效按驱动器定 |
| 步进电机2 DIR/EN | GPIO | PE2 / PE3 | |
| 步进电机3 DIR/EN | GPIO | PE4 / PE5 | |
| 步进电机4 DIR/EN | GPIO | PE6 / PE7 | |
| 步进电机5 DIR/EN | GPIO | PE9已被TIM1，EN单独 | 确认EN引脚 |
| 步进电机6 DIR/EN | GPIO | PE13已被TIM1，EN单独 | 确认EN引脚 |
| 全局步进使能 | GPIO | PA0 / PA1 | 原理图 共享EN信号 |
| 一键启动按键 | GPIO_EXTI | PD8 | 下降沿中断，10k上拉 |
| 备用按键 | GPIO_IN | PD9 / PD10 / PD11 | 10k上拉，低有效 |
| 蜂鸣器 | GPIO_OUT | PC4 | via S8050 NPN |

---

## ⚠️ 定时器分配总表

| 定时器 | 位宽 | 引脚 | 用途 | 频率 |
|--------|------|------|------|------|
| **TIM1** | 16位高级 | PE9(CH1)/PE11(CH2)/PE13(CH3)/PE14(CH4) | 步进STEP PWM | 可变（速度相关） |
| **TIM12** | 16位 | PB14(CH1) | 手爪舵机 PWM | 50Hz |
| **TIM13** | 16位 | PA6(CH1) | 旋转底座舵机 PWM | 50Hz |
| **TIM14** | 16位 | PA7(CH1) | 偏摆臂舵机 PWM | 50Hz |
| TIM6 | 16位 | 无引脚 | 软件定时器 1kHz | — |
| TIM2/TIM5 | **32位** | 备用 | 编码器接口（如后续需要） | — |

---

## P01 · CAN1 → Emm_V5 × 6 步进电机

引脚：**PD0(CAN1_RX)，PD1(CAN1_TX)** — 板载TJA1050，直接接CANH/CANL

### CubeMX 配置

```
CAN1 → Normal Mode
Prescaler: 6
Time Quanta BS1: 6 Tq
Time Quanta BS2: 7 Tq
→ 实际波特率 = 42MHz / (6×(1+6+7)) = 500kbps ✓
FIFO0 Message Pending Interrupt: Enable
```

### 关键函数

```c
// 初始化过滤器（接收全部帧）
CAN_FilterTypeDef f = {0};
f.FilterMode       = CAN_FILTERMODE_IDMASK;
f.FilterScale      = CAN_FILTERSCALE_32BIT;
f.FilterActivation = ENABLE;
f.FilterFIFOAssignment = CAN_RX_FIFO0;
HAL_CAN_ConfigFilter(&hcan1, &f);
HAL_CAN_Start(&hcan1);
HAL_CAN_ActivateNotification(&hcan1, CAN_IT_RX_FIFO0_MSG_PENDING);

// ISR内：把收到帧推队列，不做任何解析
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan) {
    CAN_RxHeaderTypeDef hdr;
    uint8_t data[8];
    HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, &hdr, data);
    CanFrame_t f = {hdr.StdId, hdr.DLC};
    memcpy(f.data, data, 8);
    xQueueSendFromISR(g_can_rx_q, &f, &hp);
}
```

### Emm_V5 速度指令（0x64 功能码）

```c
// 速度模式：ID=电机编号(1-6), rpm, accel(0-255), en=1
void Emm_V5_Speed(uint8_t id, int16_t rpm, uint8_t accel) {
    uint8_t dir  = (rpm >= 0) ? 0 : 1;
    uint16_t spd = abs(rpm);
    uint8_t d[8] = {0xF6, dir|(spd>>8&0x0F), spd&0xFF, accel, 0, 0, 0, 0x6B};
    CAN_Send(id, d, 8);
}
```

### ⚠️ 禁止用 Emm_V5_Get_Nowlocate 阻塞 while(1) 等待CAN

---

## P02 · USART2 + DMA + IDLE → HWT101CT 陀螺仪

引脚：**PA2(TX → 陀螺仪RX)，PA3(RX ← 陀螺仪TX)**

### CubeMX 配置

```
USART2 → Asynchronous
Baud Rate: 115200
DMA RX: 循环模式(Circular)，缓冲64字节
NVIC: USART2 global interrupt Enable
     DMA1 Stream5 global interrupt Enable
HAL_UARTEx_ReceiveToIdle_DMA 模式
```

### 关键代码

```c
// 启动
HAL_UARTEx_ReceiveToIdle_DMA(&huart2, g_imu_dma_buf, 64);

// IDLE回调（ISR内，只做push+notify）
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size) {
    if (huart->Instance == USART2) {
        FIFO_Push(&g_imu_fifo, g_imu_dma_buf, Size);
        BaseType_t hp = pdFALSE;
        vTaskNotifyGiveFromISR(g_task_imu, &hp);
        portYIELD_FROM_ISR(hp);
        HAL_UARTEx_ReceiveToIdle_DMA(huart, g_imu_dma_buf, 64);
    }
}

// T1_IMU_Rx任务（100Hz）
void Task_IMU_Rx(void *arg) {
    uint8_t pkt[11];
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        while (FIFO_TryReadFrame(&g_imu_fifo, 0x55, 0x53, pkt, 11)) {
            int16_t raw_yaw = (int16_t)((pkt[7]<<8)|pkt[6]);
            int16_t raw_wz  = (int16_t)((pkt[5]<<8)|pkt[4]);
            float yaw_deg = raw_yaw * 180.0f / 32768.0f;
            float wz_dps  = raw_wz  * 2000.0f / 32768.0f;
            imu_double_buf_write(yaw_deg, wz_dps);
        }
    }
}
```

### ⚠️ 必须配置HWT101CT输出频率为100Hz

发送以下16进制指令到HWT101CT：
```
FF AA 03 08 00   → 设置输出频率100Hz（默认10Hz需改）
FF AA 00 00 00   → 保存设置
```

---

## P03 · USART5 → 陶晶驰串口屏

引脚：**PC12(TX → 屏RX)，PD2(RX ← 屏TX)** — 已在PCB 4-pin连接器

### CubeMX 配置

```
UART5 → Asynchronous，115200
TX DMA（可选）
```

### 陶晶驰协议要点

```c
// 发送指令：字符串 + 3字节结尾 0xFF 0xFF 0xFF
void HMI_Send(const char *cmd) {
    HAL_UART_Transmit(&huart5, (uint8_t*)cmd, strlen(cmd), 10);
    uint8_t end[3] = {0xFF, 0xFF, 0xFF};
    HAL_UART_Transmit(&huart5, end, 3, 10);
}

// 示例：显示任务码
HMI_Send("t0.txt=\"156+123+516+231\"");

// 示例：显示抓取计数
char buf[32];
snprintf(buf, sizeof(buf), "n0.val=%d", picked_count);
HMI_Send(buf);
```

---

## P04 · USART3 → GM65 二维码模块

引脚：**PB10(TX → GM65 RX)，PB11(RX ← GM65 TX)**

### CubeMX 配置

```
USART3 → Asynchronous，115200
RX中断使能
```

### 解析流程

```c
// 中断接收到'\n'结束
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart) {
    if (huart->Instance == USART3) {
        // 解析任务码格式: "156+123+516+231\r\n"
        sscanf(qr_buf, "%3s+%3s+%3s+%3s",
               task.batch1_color, task.batch1_pos,
               task.batch2_color, task.batch2_pos);
        xEventGroupSetBits(g_event, EV_QR_DONE);
    }
}
```

---

## P05 · USB_OTG_FS → 树莓派通信

引脚：**PA11(USB_DM)，PA12(USB_DP)**

### CubeMX 配置

```
USB_OTG_FS → Device Only
Class: CDC (Communication Device Class)
缓冲区: APP_TX_DATA_SIZE = 512
```

### 关键函数

```c
// 发送（T5_Comm任务，优先级5）
CDC_Transmit_FS(tx_buf, len);

// 接收（CDC_Receive_FS回调，推队列）
static int8_t CDC_Receive_FS(uint8_t* Buf, uint32_t *Len) {
    FIFO_Push(&g_pi_fifo, Buf, *Len);
    BaseType_t hp = pdFALSE;
    vTaskNotifyGiveFromISR(g_task_comm, &hp);
    CDC_ReceiveToIdle_FS(UserRxBufferFS, APP_RX_DATA_SIZE);
    return USBD_OK;
}
```

### 树莓派端

```python
import serial
ser = serial.Serial('/dev/ttyACM0', timeout=0.1)  # 无需指定波特率
```

### 帧协议（M04 comm_protocol）

```
0xAA 0x55 LEN CMD SEQ PAYLOAD CRC16
```

关键命令：0x20 CRUISE_TO，0x24 SERVO_ERR，0x31 ARM_GRASP，0x60 EVT_POSE(50Hz推送)

---

## P06 · I2C1 → VL53L0X × 4 测距传感器

引脚：**PB6(I2C1_SCL)，PB7(I2C1_SDA)**
XSHUT引脚（逐个初始化地址用）：PC0, PC1, PC2, PC3（建议，需确认可用性）

### CubeMX 配置

```
I2C1 → Fast Mode，400kHz
Speed Frequency: 400kHz
Rise Time: 100 ns
Fall Time: 10 ns
```

### 4地址初始化流程

```c
// XSHUT全低 → 全部复位
HAL_GPIO_WritePin(GPIOC, GPIO_PIN_0|GPIO_PIN_1|GPIO_PIN_2|GPIO_PIN_3, 0);
HAL_Delay(10);

// 逐个拉高+改地址
uint8_t addrs[4] = {0x30, 0x31, 0x32, 0x33};
GPIO_TypeDef* ports[4] = {GPIOC, GPIOC, GPIOC, GPIOC};
uint16_t pins[4] = {GPIO_PIN_0, GPIO_PIN_1, GPIO_PIN_2, GPIO_PIN_3};

for (int i = 0; i < 4; i++) {
    HAL_GPIO_WritePin(ports[i], pins[i], 1);
    HAL_Delay(5);
    VL53L0X_SetDeviceAddress(&vl53[i], addrs[i]);
    VL53L0X_Init(&vl53[i]);
}
```

### 防碰撞逻辑

```c
// 50Hz轮询（T_Obstacle任务，prio=5）
for (int i = 0; i < 4; i++) {
    uint16_t dist_mm;
    VL53L0X_ReadDistance(&vl53[i], &dist_mm);
    if (dist_mm < 100) {
        // 触发紧急停
        xEventGroupSetBits(g_event, EV_OBSTACLE);
        Chassis_EStop();  // 直接调，不等Pi
    }
}
```

---

## P07 · TIM1 → 步进电机 STEP PWM（麦克纳姆轮系）

引脚：**PE9(CH1)，PE11(CH2)，PE13(CH3)，PE14(CH4)** — TIM1 AF1 remap

对应关系（按原理图步进电机编号）：
```
TIM1_CH1 → PE9  → 步进电机5 STEP
TIM1_CH2 → PE11 → 步进电机5/6 STEP（待确认）
TIM1_CH3 → PE13 → 步进电机6 STEP
TIM1_CH4 → PE14 → 步进电机6 STEP（待确认）
```

### CubeMX 配置

```
TIM1 → PWM Generation CH1~CH4
Clock Source: Internal Clock (168MHz / APB2×2)
Prescaler: 167  → 1MHz计数频率（1tick=1μs）
Period: 动态调整  → 控制步进频率
PWM Mode: PWM mode 1
Pulse: Period/2  → 50%占空比（STEP驱动器要求）
```

### 速度→频率换算

```c
// 目标线速度v(m/s) → STEP频率
// N_ppr=3200步/圈(Emm_V5默认), R=0.05m
// 转速(rps) = v / (2πR) = v / 0.3142
// STEP频率(Hz) = rps × 3200

float v_mps = 0.3f;  // 目标速度
float step_freq = v_mps / (2.0f * M_PI * 0.05f) * 3200.0f;
// v=0.3 m/s → ~3056 Hz → Period=327

uint32_t period = (uint32_t)(1000000.0f / step_freq) - 1;
__HAL_TIM_SET_AUTORELOAD(&htim1, period);
__HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, period/2);  // 50%
```

### ⚠️ TIM1是高级定时器，需调用 HAL_TIM_PWM_Start，不是普通TIM

```c
HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_2);
HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_3);
HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_4);
// 高级定时器还需要：
__HAL_TIM_MOE_ENABLE(&htim1);  // 主输出使能，否则PWM不输出！
```

---

## P08 · TIM12/TIM13/TIM14 → 舵机 PWM（50Hz）

| 舵机 | 定时器 | 引脚 | 功能 |
|------|--------|------|------|
| 手爪 | **TIM12_CH1** | **PB14** | 开合：500μs(0°)~2500μs(90°) |
| 旋转底座 | **TIM13_CH1** | **PA6** | Yaw：500μs(-90°)~1500μs(0°)~2500μs(+90°) |
| 偏摆臂 | **TIM14_CH1** | **PA7** | 伸缩/偏摆 |

### CubeMX 配置（三个定时器相同）

```
TIM12/13/14 → PWM Generation CH1
Clock: APB1×2 = 84MHz
Prescaler: 83  → 1MHz，1tick=1μs
Period: 19999  → 20ms = 50Hz
Pulse: 1500    → 初始1500μs(中间位)
```

### 角度→Compare换算

```c
// angle_deg: -90 ~ +90 → compare: 500 ~ 2500
uint32_t servo_cmp(float angle_deg) {
    return (uint32_t)(1500.0f + angle_deg * (1000.0f / 90.0f));
}

// 手爪 open/close
void Gripper_Open(void)  { __HAL_TIM_SET_COMPARE(&htim12, TIM_CHANNEL_1, 2200); }
void Gripper_Close(void) { __HAL_TIM_SET_COMPARE(&htim12, TIM_CHANNEL_1, 700);  }

// 旋转底座
void Base_SetAngle(float deg) {
    __HAL_TIM_SET_COMPARE(&htim13, TIM_CHANNEL_1, servo_cmp(deg));
}
```

---

## P09 · GPIO → LED / 按键 / 蜂鸣器

### 按键

| 引脚 | 功能 | 触发 |
|------|------|------|
| **PD8** | **一键启动（赛规必须）** | 下降沿EXTI，10k上拉 |
| PD9 | 调试按键A | 下降沿EXTI |
| PD10 | 调试按键B | 下降沿EXTI |
| PD11 | 紧急停止 | 下降沿EXTI |

```c
// PD8一键启动中断
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    if (GPIO_Pin == GPIO_PIN_8) {
        xEventGroupSetBits(g_event, EV_START);
    }
    if (GPIO_Pin == GPIO_PIN_11) {
        Chassis_EStop();  // 紧急停
    }
}
```

### 蜂鸣器

```c
// PC4, HIGH有效（via S8050 NPN）
void Beep(uint16_t ms) {
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_4, GPIO_PIN_SET);
    vTaskDelay(pdMS_TO_TICKS(ms));
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_4, GPIO_PIN_RESET);
}
```

### 步进电机 DIR/EN（GPIO）

```c
// 电机1方向：PE1（DIR），PE0（EN）
// 启动前先置EN有效
#define MOTOR1_EN_PIN   GPIO_PIN_0
#define MOTOR1_DIR_PIN  GPIO_PIN_1
// ... 依此类推到 MOTOR4 = PE6/PE7
```
