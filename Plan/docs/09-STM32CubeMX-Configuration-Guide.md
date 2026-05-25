# 09 · STM32CubeMX完整配置指南（CMake版）

> **项目**：gcLogisticCar - 2027工训赛智能搬运
> **目标**：从零开始创建STM32F407VET6 + FreeRTOS + CMake工程
> **特别说明**：首次使用CMake，包含详细的CMake配置和编译步骤

---

## 📋 配置清单总览

- [ ] 1. 项目创建与基础配置
- [ ] 2. 时钟树配置（168MHz）
- [ ] 3. FreeRTOS配置（9个任务）
- [ ] 4. 外设配置（CAN/USART/USB/I2C/TIM/GPIO）
- [ ] 5. CMake工程生成与编译
- [ ] 6. 调试器配置（ST-Link + OpenOCD）

---

## 1. 项目创建与基础配置

### 1.1 启动CubeMX并创建项目

**步骤**：
- [ ] 打开STM32CubeMX（建议版本≥6.9.0）
- [ ] 点击 `File → New Project`
- [ ] 在芯片选择界面搜索 `STM32F407VET6`
- [ ] 选择 `STM32F407VETx` → 点击 `Start Project`

**截图位置**：主界面 → MCU/MPU Selector

### 1.2 项目基本设置

**位置**：`Project Manager` 标签页

**配置项**：

| 参数 | 值 | 说明 |
| --- | --- | --- |
| Project Name | `gcLogisticCar` | 项目名称 |
| Project Location | `e:/Learning/Competition/GC_Competition/2027_GC_C/gcLogisticCar` | 项目路径 |
| Toolchain/IDE | `CMake` | ⭐关键：选择CMake而非Keil |
| Firmware Package | `STM32Cube FW_F4 V1.27.1` | 固件库版本 |

**⚠️ 注意**：
- 项目路径不要包含中文或空格
- 选择CMake后，CubeMX会生成`CMakeLists.txt`而非Keil的`.uvprojx`

**截图位置**：`Project Manager → Project` 标签页

### 1.3 代码生成设置

**位置**：`Project Manager → Code Generator` 标签页

**配置项**：
- [x] Copy only the necessary library files
- [x] Generate peripheral initialization as a pair of '.c/.h' files per peripheral
- [x] Keep User Code when re-generating
- [x] Delete previously generated files when not re-generated

**截图位置**：`Project Manager → Code Generator`

---

## 2. 时钟树配置（目标168MHz）

### 2.1 时钟源配置

**位置**：`Pinout & Configuration → System Core → RCC`

**配置项**：

| 参数 | 值 | 说明 |
| --- | --- | --- |
| High Speed Clock (HSE) | `Crystal/Ceramic Resonator` | 外部晶振 |
| Low Speed Clock (LSE) | `Disable` | 不使用LSE |

**截图位置**：`Pinout & Configuration → System Core → RCC`

### 2.2 时钟树参数计算

**位置**：`Clock Configuration` 标签页

**目标**：
- SYSCLK = 168MHz
- APB1 = 42MHz（CAN/USART最大频率）
- APB2 = 84MHz（TIM/ADC最大频率）

**配置步骤**：

**步骤1：输入HSE频率**
- [ ] 在 `Input frequency` 输入 `8` MHz（假设你的开发板用8MHz晶振）
- [ ] 如果你的板子是25MHz晶振，输入 `25`

**步骤2：配置PLL**
- [ ] 勾选 `PLL Source Mux` → 选择 `HSE`
- [ ] 配置PLL参数（以8MHz晶振为例）：

| 参数 | 值 | 计算公式 |
| --- | --- | --- |
| /M (PLLM) | 8 | HSE / M = 8MHz / 8 = 1MHz（PLL输入） |
| ×N (PLLN) | 336 | 1MHz × 336 = 336MHz（VCO频率） |
| /P (PLLP) | 2 | 336MHz / 2 = 168MHz（SYSCLK） |
| /Q (PLLQ) | 7 | 336MHz / 7 = 48MHz（USB时钟） |

**⚠️ 如果你的晶振是25MHz**：
- /M = 25（25MHz / 25 = 1MHz）
- ×N = 336（1MHz × 336 = 336MHz）
- /P = 2（336MHz / 2 = 168MHz）
- /Q = 7（336MHz / 7 = 48MHz）

**步骤3：配置总线分频**
- [ ] AHB Prescaler: `/1` → HCLK = 168MHz
- [ ] APB1 Prescaler: `/4` → PCLK1 = 42MHz
- [ ] APB2 Prescaler: `/2` → PCLK2 = 84MHz

**步骤4：验证**
- [ ] 检查右上角 `HCLK` 显示 `168 MHz`
- [ ] 检查 `APB1 Timer clocks` 显示 `84 MHz`（自动×2）
- [ ] 检查 `APB2 Timer clocks` 显示 `168 MHz`（自动×2）
- [ ] 检查 `USB OTG FS` 显示 `48 MHz`

**截图位置**：`Clock Configuration` 标签页

---

## 3. FreeRTOS配置

### 3.1 启用FreeRTOS

**位置**：`Pinout & Configuration → Middleware → FREERTOS`

**配置项**：
- [ ] Interface: 选择 `CMSIS_V2`（推荐，API更现代）
- [ ] 勾选 `Enabled`

**⚠️ CMSIS_V1 vs CMSIS_V2**：
- CMSIS_V1：传统API（`osThreadDef`、`osThreadCreate`）
- CMSIS_V2：新API（`osThreadNew`、`osThreadAttr_t`）
- **推荐V2**：代码更清晰，支持更多特性

**截图位置**：`Middleware → FREERTOS → Mode`

### 3.2 内核参数配置

**位置**：`Middleware → FREERTOS → Configuration → Config parameters`

**关键参数**：

| 参数 | 推荐值 | 说明 |
| --- | --- | --- |
| TOTAL_HEAP_SIZE | `40960` | 40KB堆（字节单位） |
| MAX_PRIORITIES | `56` | 最大优先级数 |
| MINIMAL_STACK_SIZE | `128` | 最小栈大小（字） |
| MAX_TASK_NAME_LEN | `16` | 任务名最大长度 |
| USE_TIMERS | `Enabled` | 启用软件定时器 |
| USE_MUTEXES | `Enabled` | 启用互斥锁 |
| USE_COUNTING_SEMAPHORES | `Enabled` | 启用计数信号量 |
| USE_QUEUE_SETS | `Enabled` | 启用队列集 |

**截图位置**：`Middleware → FREERTOS → Configuration → Config parameters`

### 3.3 创建9个任务

**位置**：`Middleware → FREERTOS → Configuration → Tasks and Queues`

**点击 `Add` 按钮，逐个创建以下任务**：

#### 任务1：T1_IMU_Rx

| 参数 | 值 | 说明 |
| --- | --- | --- |
| Task Name | `T1_IMU_Rx` | 任务名称 |
| Priority | `osPriorityHigh` (24) | 优先级5（CMSIS_V2映射） |
| Stack Size (Words) | `256` | 1KB栈 |
| Entry Function | `Task_IMU_Rx` | 入口函数名 |
| Code Generation Option | `As weak` | 生成弱函数 |

#### 任务2：T2_Encoder_Rx

| 参数 | 值 |
| --- | --- |
| Task Name | `T2_Encoder_Rx` |
| Priority | `osPriorityHigh` (24) |
| Stack Size (Words) | `256` |
| Entry Function | `Task_Encoder_Rx` |

#### 任务3：T3_Odometry

| 参数 | 值 |
| --- | --- |
| Task Name | `T3_Odometry` |
| Priority | `osPriorityAboveNormal` (16) |
| Stack Size (Words) | `512` |
| Entry Function | `Task_Odometry` |

#### 任务4：T4_Chassis_Ctrl

| 参数 | 值 |
| --- | --- |
| Task Name | `T4_Chassis_Ctrl` |
| Priority | `osPriorityNormal` (8) |
| Stack Size (Words) | `512` |
| Entry Function | `Task_Chassis_Ctrl` |

#### 任务5：T5_Comm

| 参数 | 值 |
| --- | --- |
| Task Name | `T5_Comm` |
| Priority | `osPriorityHigh` (24) |
| Stack Size (Words) | `1024` |
| Entry Function | `Task_Comm` |

#### 任务6：T6_Arm_Ctrl

| 参数 | 值 |
| --- | --- |
| Task Name | `T6_Arm_Ctrl` |
| Priority | `osPriorityNormal` (8) |
| Stack Size (Words) | `512` |
| Entry Function | `Task_Arm_Ctrl` |

#### 任务7：T7_Path_Exec

| 参数 | 值 |
| --- | --- |
| Task Name | `T7_Path_Exec` |
| Priority | `osPriorityBelowNormal` (4) |
| Stack Size (Words) | `512` |
| Entry Function | `Task_Path_Exec` |

#### 任务8：T8_Display

| 参数 | 值 |
| --- | --- |
| Task Name | `T8_Display` |
| Priority | `osPriorityLow` (1) |
| Stack Size (Words) | `256` |
| Entry Function | `Task_Display` |

#### 任务9：T9_Watchdog

| 参数 | 值 |
| --- | --- |
| Task Name | `T9_Watchdog` |
| Priority | `osPriorityRealtime` (48) |
| Stack Size (Words) | `128` |
| Entry Function | `Task_Watchdog` |

**截图位置**：`Middleware → FREERTOS → Configuration → Tasks and Queues`

---

## 4. 外设配置（按优先级）

### 4.1 CAN1配置（步进电机通信）⭐已根据原理图验证

**位置**：`Pinout & Configuration → Connectivity → CAN1`

**引脚分配**（⚠️ 根据原理图GC-2026-SKY-0310）：
- [ ] CAN1_RX: `PD0` ← ⭐实际硬件引脚
- [ ] CAN1_TX: `PD1` ← ⭐实际硬件引脚

**⚠️ 重要说明**：
- 硬件板载TJA1050 CAN收发器
- 引脚已固定为PD0/PD1，不能使用PA11/PA12或PB8/PB9
- PA11/PA12已分配给USB_OTG_FS，无冲突

**参数配置**：

| 参数 | 值 | 说明 |
| --- | --- | --- |
| Prescaler | `6` | 波特率分频 |
| Time Quanta in Bit Segment 1 | `6` | BS1时间量子 |
| Time Quanta in Bit Segment 2 | `7` | BS2时间量子 |
| Baud Rate | `500000` bps | 计算：42MHz/(6×(1+6+7))=500kbps ✓ |
| Operating Mode | `Normal` | 正常模式 |

**中断配置**：
- [ ] 启用 `CAN1 RX0 interrupts`
- [ ] NVIC优先级：Preemption=5, Sub=0

**截图位置**：`Connectivity → CAN1 → Parameter Settings`

### 4.2 USART2配置（HWT101CT陀螺仪）

**位置**：`Pinout & Configuration → Connectivity → USART2`

**引脚分配**：
- [ ] USART2_TX: `PA2`
- [ ] USART2_RX: `PA3`

**参数配置**：

| 参数 | 值 |
| --- | --- |
| Baud Rate | `115200` Bits/s |
| Word Length | `8 Bits` |
| Parity | `None` |
| Stop Bits | `1` |
| Data Direction | `Receive and Transmit` |

**DMA配置**（关键）：

**位置**：`USART2 → DMA Settings → Add`

| 参数 | 值 | 说明 |
| --- | --- | --- |
| DMA Request | `USART2_RX` | 接收DMA |
| Stream | `DMA1 Stream 5` | 自动分配 |
| Direction | `Peripheral To Memory` | 外设到内存 |
| Priority | `High` | 高优先级 |
| Mode | `Circular` | ⭐循环模式（关键） |
| Increment Address | `Memory` | 内存地址递增 |
| Data Width | `Byte` | 字节宽度 |

**中断配置**：
- [ ] 启用 `USART2 global interrupt`
- [ ] NVIC优先级：Preemption=5, Sub=0

**⚠️ 关键**：
- 必须使用 `Circular` 模式实现循环接收
- 需要在代码中手动启用IDLE中断：
  ```c
  __HAL_UART_ENABLE_IT(&huart2, UART_IT_IDLE);
  ```

**截图位置**：`Connectivity → USART2 → DMA Settings`

### 4.3 UART5配置（串口屏）

**位置**：`Pinout & Configuration → Connectivity → UART5`

**引脚分配**：
- [ ] UART5_TX: `PC12`
- [ ] UART5_RX: `PD2`

**参数配置**：

| 参数 | 值 |
| --- | --- |
| Baud Rate | `115200` Bits/s |
| Word Length | `8 Bits` |
| Parity | `None` |
| Stop Bits | `1` |

**中断配置**：
- [ ] 启用 `UART5 global interrupt`
- [ ] NVIC优先级：Preemption=6, Sub=0

**截图位置**：`Connectivity → UART5`

### 4.4 USART3配置（GM65二维码模块）⭐已根据原理图验证

**位置**：`Pinout & Configuration → Connectivity → USART3`

**引脚分配**（⚠️ 根据原理图GC-2026-SKY-0310）：
- [ ] USART3_TX: `PB10` ← ⭐实际硬件引脚
- [ ] USART3_RX: `PB11` ← ⭐实际硬件引脚

**⚠️ 重要说明**：
- 用于GM65二维码扫描模块
- 4-pin PCB连接器（VCC/GND/TX/RX）
- 扫描任务码格式："156+123+516+231"

**参数配置**：

| 参数 | 值 |
| --- | --- |
| Baud Rate | `115200` Bits/s |
| Word Length | `8 Bits` |
| Parity | `None` |
| Stop Bits | `1` |

**中断配置**：
- [ ] 启用 `USART3 global interrupt`
- [ ] NVIC优先级：Preemption=6, Sub=0

**接收处理**：
```c
// 中断接收到'\n'结束
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart) {
    if (huart->Instance == USART3) {
        // 解析任务码: "156+123+516+231\r\n"
        sscanf(qr_buf, "%3s+%3s+%3s+%3s",
               task.batch1_color, task.batch1_pos,
               task.batch2_color, task.batch2_pos);
        xEventGroupSetBits(g_event, EV_QR_DONE);
    }
}
```

**截图位置**：`Connectivity → USART3`

### 4.5 USB_OTG_FS配置（树莓派通信）⭐已根据原理图验证

**位置**：`Pinout & Configuration → Connectivity → USB_OTG_FS`

**引脚分配**（⚠️ 根据原理图GC-2026-SKY-0310）：
- USB_OTG_FS_DM: `PA11` ← ⭐实际硬件引脚
- USB_OTG_FS_DP: `PA12` ← ⭐实际硬件引脚

**⚠️ 重要说明**：
- ✅ 无引脚冲突：CAN1使用PD0/PD1，USB使用PA11/PA12
- 树莓派端识别为 `/dev/ttyACM0`
- 主通信链路，优先级高于UART备份

**模式选择**：
- [ ] Mode: `Device_Only`

**USB中间件配置**：

**位置**：`Middleware → USB_DEVICE`

- [ ] Class For FS IP: `Communication Device Class (Virtual Port Com)`

**参数配置**：

| 参数 | 值 |
| --- | --- |
| VID (Vendor ID) | `0x0483` |
| PID (Product ID) | `0x5740` |
| Product String | `gcLogisticCar CDC` |
| Manufacturer String | `STMicroelectronics` |

**中断配置**：
- [ ] 启用 `USB OTG FS global interrupt`
- [ ] NVIC优先级：Preemption=5, Sub=0

**截图位置**：`Middleware → USB_DEVICE`

### 4.5 I2C1配置（VL53L0X测距传感器）

**位置**：`Pinout & Configuration → Connectivity → I2C1`

**引脚分配**：
- [ ] I2C1_SCL: `PB6`
- [ ] I2C1_SDA: `PB7`

**参数配置**：

| 参数 | 值 | 说明 |
| --- | --- | --- |
| I2C Speed Mode | `Fast Mode` | 400kHz |
| I2C Clock Speed | `400000` Hz | 快速模式 |
| Rise Time | `100` ns | 上升时间 |
| Fall Time | `10` ns | 下降时间 |

**4个VL53L0X的XSHUT控制引脚**：

**位置**：`Pinout & Configuration → System Core → GPIO`

- [ ] PC0: `GPIO_Output` → 标签 `VL53L0X_XSHUT1`
- [ ] PC1: `GPIO_Output` → 标签 `VL53L0X_XSHUT2`
- [ ] PC2: `GPIO_Output` → 标签 `VL53L0X_XSHUT3`
- [ ] PC3: `GPIO_Output` → 标签 `VL53L0X_XSHUT4`

**地址分配策略**：
```
VL53L0X_1 (前): 0x29 (默认地址)
VL53L0X_2 (后): 0x2A (修改后)
VL53L0X_3 (左): 0x2B (修改后)
VL53L0X_4 (右): 0x2C (修改后)
```

**截图位置**：`Connectivity → I2C1`

### 4.6 TIM1配置（步进电机PWM）

**位置**：`Pinout & Configuration → Timers → TIM1`

**通道配置**：
- [ ] Channel1: `PWM Generation CH1`
- [ ] Channel2: `PWM Generation CH2`
- [ ] Channel3: `PWM Generation CH3`
- [ ] Channel4: `PWM Generation CH4`

**引脚分配**：
- TIM1_CH1: `PE9` → 步进电机1
- TIM1_CH2: `PE11` → 步进电机2
- TIM1_CH3: `PE13` → 步进电机3
- TIM1_CH4: `PE14` → 步进电机4

**参数配置**：

| 参数 | 值 | 说明 |
| --- | --- | --- |
| Prescaler | `167` | 168MHz/(167+1)=1MHz |
| Counter Mode | `Up` | 向上计数 |
| Counter Period (ARR) | `999` | 1MHz/1000=1kHz PWM |
| Pulse (CCR) | `500` | 50%占空比 |
| auto-reload preload | `Enable` | 使能预装载 |

**PWM频率计算**：
```
PWM频率 = TIM时钟 / ((Prescaler+1) × (ARR+1))
        = 168MHz / (168 × 1000)
        = 1 kHz
```

**截图位置**：`Timers → TIM1 → Parameter Settings`

### 4.7 TIM12/TIM13/TIM14配置（舵机PWM）

**舵机要求**：50Hz PWM，脉宽0.5ms-2.5ms

**TIM12配置**（手爪舵机）：

**位置**：`Timers → TIM12`

- [ ] Channel1: `PWM Generation CH1`
- [ ] Channel2: `PWM Generation CH2`

**引脚分配**：
- TIM12_CH1: `PB14` → 手爪舵机1
- TIM12_CH2: `PB15` → 手爪舵机2

**参数配置**：

| 参数 | 值 | 说明 |
| --- | --- | --- |
| Prescaler | `83` | 84MHz/(83+1)=1MHz |
| Counter Period (ARR) | `19999` | 1MHz/20000=50Hz |
| Pulse (CCR) | `1500` | 1.5ms中位 |

**TIM13配置**（旋转底座舵机）：

**位置**：`Timers → TIM13`

- [ ] Channel1: `PWM Generation CH1`

**引脚分配**：
- TIM13_CH1: `PA6` → 旋转底座舵机

**参数配置**：同TIM12

**TIM14配置**（备用）：

**位置**：`Timers → TIM14`

- [ ] Channel1: `PWM Generation CH1`

**引脚分配**：
- TIM14_CH1: `PA7` → 备用舵机

**参数配置**：同TIM12

**舵机控制角度计算**：
```
0°   → CCR = 500  (0.5ms)
90°  → CCR = 1500 (1.5ms)
180° → CCR = 2500 (2.5ms)
```

**截图位置**：`Timers → TIM12/TIM13/TIM14`

### 4.8 GPIO配置（LED/按键/步进电机控制）⭐已根据原理图验证

**位置**：`Pinout & Configuration → System Core → GPIO`

**步进电机DIR/EN引脚**（⚠️ 根据原理图GC-2026-SKY-0310）：

| 引脚 | 模式 | 标签 | 功能 | 初始电平 |
| --- | --- | --- | --- | --- |
| **PE0** | GPIO_Output | `MOTOR1_EN` | 麦轮1使能 | Low（禁用） |
| **PE1** | GPIO_Output | `MOTOR1_DIR` | 麦轮1方向 | Low |
| **PE2** | GPIO_Output | `MOTOR2_EN` | 麦轮2使能 | Low（禁用） |
| **PE3** | GPIO_Output | `MOTOR2_DIR` | 麦轮2方向 | Low |
| **PE4** | GPIO_Output | `MOTOR3_EN` | 麦轮3使能 | Low（禁用） |
| **PE5** | GPIO_Output | `MOTOR3_DIR` | 麦轮3方向 | Low |
| **PE6** | GPIO_Output | `MOTOR4_EN` | 麦轮4使能 | Low（禁用） |
| **PE7** | GPIO_Output | `MOTOR4_DIR` | 麦轮4方向 | Low |

**⚠️ 注意**：
- EN引脚低有效（Low=使能，High=禁用）
- DIR引脚高有效（High=正转，Low=反转）
- 每个电机独立控制，无全局使能信号

**LED配置**：

| 引脚 | 模式 | 标签 | 功能 |
| --- | --- | --- | --- |
| **PB2** | GPIO_Output | `LED_USR` | 用户LED |

**按键配置**：

| 引脚 | 模式 | 标签 | 功能 | 上拉 |
| --- | --- | --- | --- | --- |
| **PD8** | GPIO_EXTI8 | `KEY_START` | ⭐一键启动（赛规必须） | Pull-up |
| **PD9** | GPIO_Input | `KEY_DEBUG_A` | 调试按键A | Pull-up |
| **PD10** | GPIO_Input | `KEY_DEBUG_B` | 调试按键B | Pull-up |
| **PD11** | GPIO_EXTI11 | `KEY_ESTOP` | 紧急停止 | Pull-up |

**EXTI配置**：
- [ ] PD8: EXTI line 8, 下降沿触发
- [ ] PD11: EXTI line 11, 下降沿触发
- [ ] NVIC优先级：Preemption=6, Sub=0

**蜂鸣器配置**：

| 引脚 | 模式 | 标签 | 功能 |
| --- | --- | --- | --- |
| **PC4** | GPIO_Output | `BUZZER` | 蜂鸣器（via S8050 NPN） |

**VL53L0X XSHUT配置**（已在4.5节说明）：

| 引脚 | 模式 | 标签 | 功能 |
| --- | --- | --- | --- |
| **PC0** | GPIO_Output | `VL53L0X_XSHUT1` | 前方测距传感器 |
| **PC1** | GPIO_Output | `VL53L0X_XSHUT2` | 后方测距传感器 |
| **PC2** | GPIO_Output | `VL53L0X_XSHUT3` | 左侧测距传感器 |
| **PC3** | GPIO_Output | `VL53L0X_XSHUT4` | 右侧测距传感器 |

**截图位置**：`System Core → GPIO`

---

## 5. CMake工程生成与编译（⭐重点）

### 5.1 生成代码

**步骤**：
- [ ] 点击右上角 `GENERATE CODE` 按钮
- [ ] 等待代码生成完成（约10-30秒）
- [ ] 查看生成的文件结构

**生成的目录结构**：

```
gcLogisticCar/
├── CMakeLists.txt                    ← 主CMake配置文件
├── cmake/
│   └── stm32cubemx/
│       ├── CMakeLists.txt            ← CubeMX生成的外设初始化
│       └── *.cmake                   ← 工具链配置
├── Core/
│   ├── Src/
│   │   ├── main.c                    ← 主函数
│   │   ├── freertos.c                ← FreeRTOS任务定义
│   │   ├── stm32f4xx_it.c            ← 中断处理
│   │   ├── stm32f4xx_hal_msp.c       ← HAL MSP初始化
│   │   ├── stm32f4xx_hal_timebase_tim.c
│   │   ├── syscalls.c                ← 系统调用
│   │   └── sysmem.c                  ← 内存管理
│   └── Inc/
│       ├── main.h
│       ├── FreeRTOSConfig.h          ← FreeRTOS配置
│       ├── stm32f4xx_it.h
│       └── stm32f4xx_hal_conf.h      ← HAL配置
├── Drivers/
│   ├── STM32F4xx_HAL_Driver/         ← HAL库
│   └── CMSIS/                        ← CMSIS库
├── Middlewares/
│   ├── Third_Party/
│   │   └── FreeRTOS/                 ← FreeRTOS源码
│   └── ST/
│       └── STM32_USB_Device_Library/ ← USB库
├── USB_DEVICE/
│   ├── App/
│   │   ├── usb_device.c
│   │   └── usbd_cdc_if.c             ← CDC接口
│   └── Target/
│       └── usbd_conf.c
└── STM32F407VETX_FLASH.ld            ← 链接脚本
```

### 5.2 CMakeLists.txt关键配置

**查看主CMakeLists.txt**：

```cmake
cmake_minimum_required(VERSION 3.22)

# 工具链配置
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_VERSION 1)
set(CMAKE_C_COMPILER arm-none-eabi-gcc)
set(CMAKE_CXX_COMPILER arm-none-eabi-g++)
set(CMAKE_ASM_COMPILER arm-none-eabi-gcc)
set(CMAKE_AR arm-none-eabi-ar)
set(CMAKE_OBJCOPY arm-none-eabi-objcopy)
set(CMAKE_OBJDUMP arm-none-eabi-objdump)
set(SIZE arm-none-eabi-size)

# 项目名称
project(gcLogisticCar C CXX ASM)

# C标准
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

# 编译选项
add_compile_options(-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard)
add_compile_options(-fdata-sections -ffunction-sections -Wall)

# 链接选项
add_link_options(-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard)
add_link_options(-specs=nano.specs -lc -lm -lnosys)
add_link_options(-Wl,-gc-sections,--print-memory-usage)
add_link_options(-T ${CMAKE_SOURCE_DIR}/STM32F407VETX_FLASH.ld)

# 包含CubeMX生成的配置
add_subdirectory(cmake/stm32cubemx)
```

**⚠️ 关键点**：
- 工具链必须是 `arm-none-eabi-gcc`（需要提前安装）
- `-mfpu=fpv4-sp-d16 -mfloat-abi=hard` 启用硬件浮点
- `-specs=nano.specs` 使用newlib-nano（节省Flash）

### 5.3 安装CMake和工具链

**Windows系统**：

**步骤1：安装CMake**
- [ ] 下载CMake：https://cmake.org/download/
- [ ] 安装时勾选 `Add CMake to system PATH`
- [ ] 验证安装：打开PowerShell，输入 `cmake --version`

**步骤2：安装arm-none-eabi-gcc**
- [ ] 下载：https://developer.arm.com/downloads/-/gnu-rm
- [ ] 选择 `gcc-arm-none-eabi-10.3-2021.10-win32.exe`
- [ ] 安装时勾选 `Add path to environment variable`
- [ ] 验证安装：输入 `arm-none-eabi-gcc --version`

**步骤3：安装Ninja（可选，加速编译）**
- [ ] 下载：https://github.com/ninja-build/ninja/releases
- [ ] 解压到 `C:\Program Files\ninja\`
- [ ] 添加到PATH环境变量
- [ ] 验证安装：输入 `ninja --version`

### 5.4 使用CMake编译项目

**方法1：命令行编译（推荐）**

**步骤**：

```powershell
# 1. 进入项目目录
cd e:\Learning\Competition\GC_Competition\2027_GC_C\gcLogisticCar

# 2. 创建build目录
mkdir build
cd build

# 3. 配置CMake（生成Makefile）
cmake -G "Ninja" -DCMAKE_BUILD_TYPE=Debug ..

# 或者使用MinGW Makefiles（如果没有Ninja）
cmake -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug ..

# 4. 编译
cmake --build .

# 5. 查看生成的文件
ls *.elf *.bin *.hex
```

**输出文件**：
- `gcLogisticCar.elf` ← 可执行文件（用于调试）
- `gcLogisticCar.bin` ← 二进制文件（用于烧录）
- `gcLogisticCar.hex` ← HEX文件（用于烧录）

**方法2：使用CLion IDE（推荐）**

**步骤**：
- [ ] 打开CLion
- [ ] `File → Open` → 选择 `gcLogisticCar` 目录
- [ ] CLion自动识别CMakeLists.txt
- [ ] 点击右上角 `Build` 按钮（锤子图标）

**方法3：使用VSCode + CMake插件**

**步骤**：
- [ ] 安装VSCode插件：`CMake Tools`
- [ ] 打开项目目录
- [ ] 按 `Ctrl+Shift+P` → 输入 `CMake: Configure`
- [ ] 按 `F7` 编译

### 5.5 常见编译错误与解决

**错误1：找不到arm-none-eabi-gcc**

```
CMake Error: CMAKE_C_COMPILER not set
```

**解决**：
- 检查arm-none-eabi-gcc是否在PATH中
- 手动指定路径：
  ```powershell
  cmake -DCMAKE_C_COMPILER="C:/Program Files (x86)/GNU Arm Embedded Toolchain/10 2021.10/bin/arm-none-eabi-gcc.exe" ..
  ```

**错误2：链接脚本找不到**

```
cannot open linker script file STM32F407VETX_FLASH.ld
```

**解决**：
- 检查链接脚本是否在项目根目录
- 检查CMakeLists.txt中的路径是否正确

**错误3：FreeRTOS编译错误**

```
undefined reference to `vPortSVCHandler'
```

**解决**：
- 检查FreeRTOSConfig.h中的配置
- 确保 `configUSE_PREEMPTION` 为 `1`

---

## 6. 调试器配置（ST-Link + OpenOCD）

### 6.1 安装OpenOCD

**Windows系统**：

**步骤**：
- [ ] 下载：https://github.com/xpack-dev-tools/openocd-xpack/releases
- [ ] 解压到 `C:\Program Files\openocd\`
- [ ] 添加到PATH环境变量
- [ ] 验证安装：`openocd --version`

### 6.2 创建OpenOCD配置文件

**在项目根目录创建 `openocd.cfg`**：

```cfg
# OpenOCD配置文件 - STM32F407VET6 + ST-Link V2

# 调试器接口
source [find interface/stlink.cfg]

# 传输协议
transport select hla_swd

# 目标芯片
source [find target/stm32f4x.cfg]

# 复位配置
reset_config srst_only

# 初始化
init

# 停止目标
halt

# 烧录后复位
reset halt
```

### 6.3 使用OpenOCD烧录固件

**命令行烧录**：

```powershell
# 进入build目录
cd build

# 烧录.elf文件
openocd -f ../openocd.cfg -c "program gcLogisticCar.elf verify reset exit"

# 或烧录.bin文件
openocd -f ../openocd.cfg -c "program gcLogisticCar.bin 0x08000000 verify reset exit"
```

### 6.4 使用GDB调试

**启动OpenOCD服务器**：

```powershell
# 终端1：启动OpenOCD
openocd -f openocd.cfg
```

**连接GDB**：

```powershell
# 终端2：启动GDB
arm-none-eabi-gdb build/gcLogisticCar.elf

# GDB命令
(gdb) target remote localhost:3333
(gdb) monitor reset halt
(gdb) load
(gdb) break main
(gdb) continue
```

### 6.5 CLion调试配置

**步骤**：

1. [ ] `Run → Edit Configurations`
2. [ ] 点击 `+` → 选择 `Embedded GDB Server`
3. [ ] 配置参数：

```
Name: gcLogisticCar Debug
Target: gcLogisticCar.elf
GDB: arm-none-eabi-gdb
'target remote' args: localhost:3333
GDB Server: openocd
GDB Server args: -f ../openocd.cfg
```

4. [ ] 点击 `OK`
5. [ ] 点击右上角 `Debug` 按钮（虫子图标）

### 6.6 VSCode调试配置

**创建 `.vscode/launch.json`**：

```json
{
    "version": "0.2.0",
    "configurations": [
        {
            "name": "OpenOCD Debug",
            "type": "cppdbg",
            "request": "launch",
            "program": "${workspaceFolder}/build/gcLogisticCar.elf",
            "args": [],
            "stopAtEntry": true,
            "cwd": "${workspaceFolder}",
            "environment": [],
            "externalConsole": false,
            "MIMode": "gdb",
            "miDebuggerPath": "arm-none-eabi-gdb",
            "miDebuggerServerAddress": "localhost:3333",
            "setupCommands": [
                {
                    "description": "Enable pretty-printing",
                    "text": "-enable-pretty-printing",
                    "ignoreFailures": true
                }
            ],
            "preLaunchTask": "OpenOCD Start"
        }
    ]
}
```

**创建 `.vscode/tasks.json`**：

```json
{
    "version": "2.0.0",
    "tasks": [
        {
            "label": "OpenOCD Start",
            "type": "shell",
            "command": "openocd",
            "args": ["-f", "openocd.cfg"],
            "isBackground": true,
            "problemMatcher": {
                "pattern": {
                    "regexp": "^(.*):(\\d+):(\\d+):\\s+(warning|error):\\s+(.*)$",
                    "file": 1,
                    "line": 2,
                    "column": 3,
                    "severity": 4,
                    "message": 5
                },
                "background": {
                    "activeOnStart": true,
                    "beginsPattern": "Open On-Chip Debugger",
                    "endsPattern": "Info : Listening on port 3333"
                }
            }
        }
    ]
}
```

---

## 7. 验证与测试

### 7.1 编译验证

**检查清单**：
- [ ] 编译无错误
- [ ] 编译无警告（或警告可接受）
- [ ] 生成.elf/.bin/.hex文件
- [ ] 查看内存使用情况

**查看内存使用**：

```powershell
arm-none-eabi-size build/gcLogisticCar.elf
```

**输出示例**：

```
   text    data     bss     dec     hex filename
  98234    2048   15360  115642   1c3ca gcLogisticCar.elf
```

**解释**：
- `text`：代码段（Flash）≈ 98KB
- `data`：初始化数据（Flash+RAM）≈ 2KB
- `bss`：未初始化数据（RAM）≈ 15KB
- **Flash使用**：98KB + 2KB = 100KB / 512KB（19%）✓
- **RAM使用**：2KB + 15KB = 17KB / 192KB（9%）✓

### 7.2 烧录验证

**步骤**：
- [ ] 连接ST-Link到电脑
- [ ] 连接ST-Link到开发板（SWDIO/SWCLK/GND/3.3V）
- [ ] 烧录固件：`openocd -f openocd.cfg -c "program build/gcLogisticCar.elf verify reset exit"`
- [ ] 观察LED是否闪烁（如果有LED初始化代码）

### 7.3 串口调试验证

**步骤**：
- [ ] 连接USB转串口模块到USART2（PA2/PA3）
- [ ] 打开串口助手（115200, 8N1）
- [ ] 在main.c中添加测试代码：

```c
/* USER CODE BEGIN 2 */
printf("gcLogisticCar Started!\r\n");
printf("FreeRTOS Version: %s\r\n", tskKERNEL_VERSION_NUMBER);
/* USER CODE END 2 */
```

- [ ] 重新编译烧录
- [ ] 查看串口输出

**⚠️ 注意**：需要重定向printf到USART2（见下节）

---

## 8. 代码模板与初始化

### 8.1 重定向printf到USART2

**在Core/Src/main.c中添加**：

```c
/* USER CODE BEGIN 0 */
#include <stdio.h>

// 重定向printf到USART2
int _write(int file, char *ptr, int len)
{
    HAL_UART_Transmit(&huart2, (uint8_t*)ptr, len, HAL_MAX_DELAY);
    return len;
}
/* USER CODE END 0 */
```

### 8.2 FreeRTOS任务模板

**在Core/Src/freertos.c中**：

```c
/* USER CODE BEGIN Header_Task_Odometry */
/**
  * @brief  里程计融合任务（100Hz）
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_Task_Odometry */
void Task_Odometry(void *argument)
{
  /* USER CODE BEGIN Task_Odometry */
  TickType_t xLastWakeTime = xTaskGetTickCount();
  const TickType_t xFrequency = pdMS_TO_TICKS(10); // 100Hz = 10ms

  for(;;)
  {
    // 1. 读取IMU数据
    // TODO: IMU_GetLatest(&yaw_deg, &w_dps);

    // 2. 读取编码器数据
    // TODO: Encoder_GetWheelSpeeds(v_wheel);

    // 3. 里程计融合
    // TODO: Odom_Step(&g_odom);

    // 4. 延时到下一个周期
    vTaskDelayUntil(&xLastWakeTime, xFrequency);
  }
  /* USER CODE END Task_Odometry */
}
```

### 8.3 USART2 IDLE中断处理

**在Core/Src/stm32f4xx_it.c中**：

```c
/* USER CODE BEGIN 1 */
extern UART_HandleTypeDef huart2;
extern uint8_t uart2_rx_buffer[256];
extern volatile uint16_t uart2_rx_len;

void USART2_IRQHandler(void)
{
  /* USER CODE BEGIN USART2_IRQn 0 */
  if(__HAL_UART_GET_FLAG(&huart2, UART_FLAG_IDLE))
  {
    __HAL_UART_CLEAR_IDLEFLAG(&huart2);

    // 停止DMA
    HAL_UART_DMAStop(&huart2);

    // 计算接收长度
    uart2_rx_len = 256 - __HAL_DMA_GET_COUNTER(huart2.hdmarx);

    // 处理接收数据
    // TODO: IMU_Parse(uart2_rx_buffer, uart2_rx_len);

    // 重启DMA接收
    HAL_UART_Receive_DMA(&huart2, uart2_rx_buffer, 256);
  }
  /* USER CODE END USART2_IRQn 0 */

  HAL_UART_IRQHandler(&huart2);
}
/* USER CODE END 1 */
```

---

## 9. 下一步行动

### 9.1 立即执行（今天）

- [ ] 完成CubeMX配置并生成代码
- [ ] 安装CMake和arm-none-eabi-gcc
- [ ] 编译项目（确保无错误）
- [ ] 烧录固件到开发板
- [ ] 验证LED闪烁或串口输出

### 9.2 本周完成

- [ ] 实现`odom_fusion.c`模块（参考`00-chassis-odometry/03-fusion-algorithm.md`）
- [ ] 实现HWT101CT驱动（USART2 + DMA + IDLE）
- [ ] 实现Emm_V5 CAN驱动
- [ ] 测试里程计融合算法

### 9.3 下周完成

- [ ] 实现底盘控制模块（麦轮IK + PID）
- [ ] 实现USB-CDC通信协议
- [ ] 实现VL53L0X驱动
- [ ] 系统集成测试

---

## 10. 常见问题FAQ

**Q1：CMake和Keil/IAR有什么区别？**

A：
- Keil/IAR：商业IDE，图形化配置，闭源
- CMake：开源构建系统，命令行/IDE通用，跨平台
- CMake优势：免费、灵活、可集成CI/CD

**Q2：为什么选择CMake而不是Makefile？**

A：
- CMake更高级，自动处理依赖关系
- 支持多种生成器（Ninja/Make/VS）
- CubeMX原生支持CMake

**Q3：编译很慢怎么办？**

A：
- 使用Ninja代替Make（快3-5倍）
- 使用`cmake --build . -j8`并行编译
- 使用ccache缓存编译结果

**Q4：如何添加自己的源文件？**

A：
- 在`cmake/stm32cubemx/CMakeLists.txt`中添加：
  ```cmake
  target_sources(stm32cubemx INTERFACE
      ${CMAKE_SOURCE_DIR}/Modules/odom_fusion.c
  )
  ```

**Q5：如何修改优化等级？**

A：
- Debug模式：`-Og`（优化调试体验）
- Release模式：`-O2`或`-O3`（优化性能）
- 在CMakeLists.txt中修改：
  ```cmake
  add_compile_options(-O2)
  ```

---

## 附录A：完整引脚分配表（⭐已根据原理图GC-2026-SKY-0310验证）

### 通信外设

| 外设 | 引脚 | 功能 | 备注 |
| --- | --- | --- | --- |
| **CAN1** | PD0 | CAN1_RX | ⭐板载TJA1050，步进电机通信 |
| | PD1 | CAN1_TX | 500kbps，6×Emm_V5 |
| **USART2** | PA2 | USART2_TX | HWT101CT陀螺仪 |
| | PA3 | USART2_RX | 115200，DMA+IDLE，100Hz |
| **UART5** | PC12 | UART5_TX | 陶晶驰串口屏 |
| | PD2 | UART5_RX | 115200 |
| **USART3** | PB10 | USART3_TX | GM65二维码模块 |
| | PB11 | USART3_RX | 115200 |
| **USB** | PA11 | USB_DM | 树莓派通信（主链路） |
| | PA12 | USB_DP | CDC类，/dev/ttyACM0 |
| **I2C1** | PB6 | I2C1_SCL | 4×VL53L0X测距 |
| | PB7 | I2C1_SDA | 400kHz Fast Mode |

### 定时器PWM

| 外设 | 引脚 | 功能 | 频率 |
| --- | --- | --- | --- |
| **TIM1_CH1** | PE9 | 麦轮1 STEP PWM | 可变（速度相关） |
| **TIM1_CH2** | PE11 | 麦轮2 STEP PWM | 可变 |
| **TIM1_CH3** | PE13 | 麦轮3 STEP PWM | 可变 |
| **TIM1_CH4** | PE14 | 麦轮4 STEP PWM | 可变 |
| **TIM12_CH1** | PB14 | 手爪舵机 PWM | 50Hz，500-2500μs |
| **TIM13_CH1** | PA6 | 旋转底座舵机 PWM | 50Hz，±90° |
| **TIM14_CH1** | PA7 | 偏摆臂舵机 PWM | 50Hz，±90° |

### GPIO控制

| 引脚 | 功能 | 电平 | 备注 |
| --- | --- | --- | --- |
| **PE0** | 麦轮1 EN | 低有效 | 步进电机使能 |
| **PE1** | 麦轮1 DIR | 高=正转 | 步进电机方向 |
| **PE2** | 麦轮2 EN | 低有效 | |
| **PE3** | 麦轮2 DIR | 高=正转 | |
| **PE4** | 麦轮3 EN | 低有效 | |
| **PE5** | 麦轮3 DIR | 高=正转 | |
| **PE6** | 麦轮4 EN | 低有效 | |
| **PE7** | 麦轮4 DIR | 高=正转 | |
| **PC0** | VL53L0X_XSHUT1 | 高有效 | 前方测距 |
| **PC1** | VL53L0X_XSHUT2 | 高有效 | 后方测距 |
| **PC2** | VL53L0X_XSHUT3 | 高有效 | 左侧测距 |
| **PC3** | VL53L0X_XSHUT4 | 高有效 | 右侧测距 |
| **PC4** | 蜂鸣器 | 高有效 | via S8050 NPN |
| **PD8** | 一键启动按键 | 下降沿EXTI | ⭐赛规必须，10k上拉 |
| **PD9** | 调试按键A | 低有效 | 10k上拉 |
| **PD10** | 调试按键B | 低有效 | 10k上拉 |
| **PD11** | 紧急停止按键 | 下降沿EXTI | 10k上拉 |
| **PB2** | LED_USR | 高有效 | 用户LED |

### 调试接口

| 接口 | 引脚 | 功能 |
| --- | --- | --- |
| **SWD** | PA13 | SWDIO |
| | PA14 | SWCLK |

### 时钟配置

| 参数 | 值 |
| --- | --- |
| HSE | 8 MHz（外部晶振） |
| SYSCLK | 168 MHz |
| AHB | 168 MHz |
| APB1 | 42 MHz（CAN/USART/I2C） |
| APB2 | 84 MHz（TIM） |
| USB | 48 MHz |

---

**验证状态**：✅ 所有引脚已根据原理图GC-2026-SKY-0310双重验证
**关键差异**：CAN1使用PD0/PD1（非PB8/PB9或PA11/PA12）
**无冲突**：USB使用PA11/PA12，CAN1使用PD0/PD1，完全独立

---

**文档版本**：v1.1 - 已根据实际硬件更新
**最后更新**：2024年12月
**下一步**：按照本文档配置CubeMX，生成代码后开始实现odom_fusion.c