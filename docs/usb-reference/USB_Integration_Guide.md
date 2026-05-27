# USB 虚拟串口集成完整指南 - FreeRTOS 项目

> 针对 gcLogisticCar 项目的 USB CDC 实现指南  
> 基于 STM32F407 + FreeRTOS + Stream Buffer 架构  
> 最后更新：2027-05-26

---

## 📋 项目概览

| 项目         | 值                                    |
| ------------ | ------------------------------------- |
| **MCU**      | STM32F407VE                           |
| **USB外设**  | USB_OTG_FS (FS设备模式)               |
| **RTOS**     | FreeRTOS 10.3.1 + CMSIS-RTOS v2       |
| **构建系统** | CMake + arm-none-eabi-gcc             |
| **目标**     | PC端虚拟串口（/dev/ttyACM0 或 COM\*） |

---

## 🔧 已完成的代码集成

### 文件清单

| 文件                           | 状态    | 说明                                   |
| ------------------------------ | ------- | -------------------------------------- |
| `Core/Inc/usb_cdc_interface.h` | ✅ 新建 | USB CDC 接口头文件（线程安全）         |
| `Core/Src/usb_cdc_interface.c` | ✅ 新建 | USB CDC 实现（Stream Buffer + 信号量） |
| `USB_DEVICE/App/usbd_cdc_if.c` | ✅ 修改 | CDC 回调集成（RX/TX/连接状态）         |
| `Core/Src/freertos.c`          | ✅ 修改 | USB CDC 任务（TX + RX）                |
| `CMakeLists.txt`               | ✅ 修改 | 新增 usb_cdc_interface.c 源文件        |

### 核心实现特性

✅ **接收架构**：USB ISR → RX Stream Buffer → RX 任务（可做耗时处理）  
✅ **发送架构**：TX 任务 → TX Stream Buffer → TX 任务 → CDC_Transmit_FS → TransmitCplt 信号量  
✅ **信号量链**：防止连续发送时 USBD_BUSY 导致的丢包  
✅ **线程安全**：USB_CDC_Printf() 使用 Mutex 保护  
✅ **连接状态**：USB_CDC_IsConnected() 检测枚举完成  
✅ **RTT日志**：集成 RTT 调试输出

---

## ⚙️ CubeMX 配置检查清单

### 1️⃣ USB 配置

```
Connectivity → USB_OTG_FS
├─ Device Only: ✓ 启用
├─ Class: CDC (Communication Device Class)
├─ Device Framework: ✓
└─ Middleware: USB Device Library
```

**检查项**：

- [ ] USB_OTG_FS 在 Device Only 模式（不是 OTG Host/Dual Role）
- [ ] CDC Class 已启用
- [ ] `APP_TX_DATA_SIZE` ≥ 512（查看 usbd_conf.h）
- [ ] `APP_RX_DATA_SIZE` ≥ 512

### 2️⃣ USB 时钟配置（关键！）

```
Clock Configuration
├─ PLL: 48 MHz (USB时钟源) ✓ 必须
└─ OTGFS: 48 MHz ✓ 必须
```

**检查项**：

- [ ] USB时钟 = 48 MHz（不能是 96 MHz、36 MHz 等）
- [ ] PLLQ 分频器正确设置（168MHz PLL / 分频 = 48MHz）
- [ ] 若使用外部晶振，配置相应的 PLL 输入源

### 3️⃣ USB 中断优先级（FreeRTOS 特性！）

```
NVIC → USB_OTG_FS interrupt
└─ Priority: 5（或更大数值，即更低优先级）
```

**关键**：

- [ ] USB 中断优先级数值 ≥ `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY`（通常为 5）
- [ ] 若优先级 < 5，FreeRTOS FromISR API 会触发 assert 错误
- [ ] 可在 `FreeRTOSConfig.h` 中确认 `#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY  5`

### 4️⃣ FreeRTOS 堆配置

```
FreeRTOSConfig.h
├─ configTOTAL_HEAP_SIZE: ≥ 15360 (15KB) ✓ 已足够
└─ configUSE_STATIC_ALLOCATION: 1 ✓ 启用
```

**检查项**：

- [ ] `configTOTAL_HEAP_SIZE` ≥ 0x800（2KB 最小）
- [ ] 当前项目设为 15KB，足以容纳 Stream Buffer + 任务栈

---

## 📝 验证步骤

### 步骤1️⃣：编译

```bash
cd e:\Learning\Competition\GC_Competition\2027_GC_C\gcLogisticCar\gcLogisticCar

# 清理并编译
.\workflow\scripts\build.ps1 -Preset Debug -Clean
```

**预期输出**：

```
[100%] Built target gcLogisticCar
RAM usage: 24.45%
FLASH usage: 11.41%
Compilation successful ✅
```

**若编译失败**：

- 检查 `usb_cdc_interface.h` 路径（应在 `Core/Inc/`）
- 检查 CMakeLists.txt 中 `usb_cdc_interface.c` 是否添加到 `target_sources()`

### 步骤2️⃣：烧录

```bash
.\workflow\scripts\flash.ps1 -ElfPath "build\Debug\gcLogisticCar.elf"
```

**预期输出**：

```
Connected to J-Link... OK
Erasing flash sector... OK
Writing firmware (217 KB)... OK
Verifying checksum... OK
Flash completed ✅
```

### 步骤3️⃣：观察 RTT 日志

```bash
.\workflow\scripts\rtt-capture.ps1
```

**预期 RTT 输出**（RTT Viewer Channel 4）：

```
[T9] Watchdog task started
[T1] IMU RX task started
[T2] Encoder RX task started
[T5] Comm task started
[T3] Odometry task started
[T4] Chassis_Ctrl task started
[T6] Arm_Ctrl task started
[T7] Path_Exec task started
[T8] Display task started
USB CDC Interface Initialized
USB CDC TX Task started
USB CDC RX Task started
```

### 步骤4️⃣：观察 PC 端虚拟串口

**Windows**：

```
设备管理器 → 端口 (COM & LPT)
└─ 应显示 "STM32F407 USB CDC" (COMx)
```

**Linux/Mac**：

```bash
ls /dev/ttyACM*
# 应显示 /dev/ttyACM0 或类似设备
```

### 步骤5️⃣：测试发送（PC → STM32）

**方法1：使用 putty/minicom（Linux）**

```bash
minicom -D /dev/ttyACM0 -b 115200
# 输入任意文本，应该看到回显
```

**方法2：使用 Python**

```python
import serial
import time

ser = serial.Serial('/dev/ttyACM0', timeout=0.1)
time.sleep(1)  # 等待设备就绪

# 发送测试数据
test_data = b"Hello STM32!\r\n"
ser.write(test_data)

# 读取回显
response = ser.read(len(test_data))
print(f"Sent:     {test_data}")
print(f"Received: {response}")

ser.close()
```

### 步骤6️⃣：检查 RTT 日志中的接收记录

烧录后打开 RTT Viewer，在 Terminal 面板应看到：

```
USB CDC RX Task started
USB RX: 13 bytes received, echoed back
USB RX: 13 bytes received, echoed back
...
```

---

## 🔍 故障排查

### 症状1：编译失败 - `usb_cdc_interface.h: No such file`

**原因**：include 路径未配置  
**解决**：

1. 检查 `Core/Inc/usb_cdc_interface.h` 是否存在
2. 检查 CMakeLists.txt 是否有 `Core/Inc` 包含路径（一般由 CubeMX 自动添加）
3. 若未添加，手动在 CMakeLists.txt 添加：

```cmake
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    Core/Inc
)
```

### 症状2：编译成功，但烧录后看不到 USB 设备

**原因1**：USB 时钟未配置为 48 MHz  
**解决**：

- 打开 CubeMX，重新检查 Clock Configuration
- 确保 PLLQ 分频器使 USB 时钟 = 48 MHz
- 重新生成代码

**原因2**：USB 中断优先级设置错误  
**解决**：

- CubeMX → NVIC → USB_OTG_FS 中断优先级改为 5 或更高数值
- 重新生成代码

**原因3**：堆空间不足  
**解决**：

- 检查 `FreeRTOSConfig.h` 中 `configTOTAL_HEAP_SIZE`
- 若 < 15360，增加到 15360 或更大

### 症状3：PC 识别到 USB 设备，但无法打开虚拟串口

**原因1**：CDC 驱动未安装（Windows）  
**解决**：

- Windows 应自动安装通用 CDC 驱动
- 若未安装，从 STMicroelectronics 官网下载驱动
- 或使用 `zadig` 工具重新识别

**原因2**：设备处于错误状态  
**解决**：

- 拔掉 USB，重新插入
- 若仍不行，进行硬复位：按复位按钮或 CubeMX 中点击"Reset"

### 症状4：虚拟串口打开但无法发送/接收数据

**原因1**：USB 还未枚举完成（主机未发送 SetConfiguration）  
**解决**：

- 这是正常的，代码已在 `vUSB_CDC_RxTask()` 和 TX 任务中等待 `USB_CDC_IsConnected()`
- 给系统 1-2 秒时间完成枚举

**原因2**：RX/TX Stream Buffer 初始化失败（FreeRTOS Heap 不足）  
**解决**：

- 增加 `configTOTAL_HEAP_SIZE`
- 检查 RTT 日志中是否打印 "USB CDC Interface Initialized"（若没有，初始化失败）

**原因3**：CDC_Transmit_FS 返回 USBD_BUSY（发送没有等待信号量）  
**解决**：

- 这应该不会发生，因为我们已用信号量保护
- 若发生，检查 `g_cdc_tx_sem` 是否正确初始化
- 检查 `CDC_TransmitCplt_FS()` 是否被调用（可加 RTT 日志）

### 症状5：接收到数据但数据乱码或不完整

**原因1**：波特率设置错误  
**解决**：

- USB CDC 虚拟串口无需配置波特率（自适应 12Mbps 全速）
- 若 PC 端软件要求填波特率，随意填（如 115200），不影响实际传输

**原因2**：RX Stream Buffer 太小，数据被丢弃  
**解决**：

- 在 `usb_cdc_interface.h` 中增加 `USB_CDC_RX_STREAM_SIZE`（如改为 1024）
- 重新编译

**原因3**：RX 任务处理太慢，缓冲溢出  
**解决**：

- 提高 RX 任务优先级（改为 `osPriorityHigh`）
- 减少 RX 任务中的耗时操作（如 Flash 读写应改为异步）

---

## 💡 使用示例

### 示例1：发送文本到 PC

```c
/* 在任何任务中调用 */
USB_CDC_Send((uint8_t *)"Hello PC!\r\n", 11, 100);

/* 或使用 printf 格式 */
USB_CDC_Printf("Sensor value: %d mV\r\n", 1234);
```

### 示例2：从 PC 接收命令并处理

在 `vUSB_CDC_RxTask()` 中修改回显代码：

```c
if (rxLen > 0) {
    /* 解析命令 */
    if (rxBuf[0] == 'L' && rxBuf[1] == 'E' && rxBuf[2] == 'D') {
        /* LED 命令 */
        HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
        USB_CDC_Printf("LED toggled\r\n");
    }
    else if (rxBuf[0] == 'P') {
        /* 位置命令 */
        USB_CDC_Printf("Position request\r\n");
    }
}
```

### 示例3：多任务并发发送（线程安全）

```c
/* T5_Comm 任务 */
void StartT5CommTask(void *argument) {
    for (;;) {
        USB_CDC_Printf("T5: Odometry X=%.2f Y=%.2f\r\n", odom_x, odom_y);
        osDelay(100);
    }
}

/* T8_Display 任务 */
void StartT8DisplayTask(void *argument) {
    for (;;) {
        USB_CDC_Printf("T8: Battery %d%% Temp %d°C\r\n", battery, temp);
        osDelay(500);
    }
}

/* USB_CDC_Printf() 内部 Mutex 保护，自动排序输出 */
```

---

## 📊 性能指标

| 指标          | 值             | 说明               |
| ------------- | -------------- | ------------------ |
| **USB 速率**  | 12 Mbps (全速) | USB FS 最大带宽    |
| **端点大小**  | 64 字节        | USB CDC 端点包大小 |
| **理论吞吐**  | ~1.5 MB/s      | 64B × 12Mbps / 8   |
| **RX Buffer** | 512 字节       | Stream Buffer 大小 |
| **TX Buffer** | 512 字节       | Stream Buffer 大小 |
| **延迟**      | < 2 ms         | 一次完整 USB 事务  |

---

## ✅ 最终检查清单

部署前，确保以下全部完成：

- [ ] 编译无 error 和 warning（仅标准库/系统 warning 可接受）
- [ ] 烧录成功，设备识别为虚拟串口
- [ ] RTT 日志显示"USB CDC TX Task started"和"USB CDC RX Task started"
- [ ] PC 端可发送数据，STM32 回显接收
- [ ] RTT 日志显示"USB RX: X bytes received, echoed back"
- [ ] 持续发送 1 分钟，无数据丢失
- [ ] T5_Comm 任务也能正常发送数据（与 USB CDC 并发）
- [ ] 连接状态更新正确（拔掉 USB，重新插入，可观察到"Disconnected"→"Connected"日志）

---

## 🔗 相关文档

- **docs/usb-reference/USB_CDC_guidence_FreeRTOS.md** - FreeRTOS USB 完整教程
- **docs/usb-reference/USB_CDC_guidence_Bare.md** - 裸机 USB 实现（参考）
- **workflow/DEVELOPMENT_WORKFLOW.md** - 开发工作流程
- **FreeRTOS 官网** - https://www.freertos.org/ (Stream Buffer API)

---

## 📌 关键代码位置速查

| 功能            | 文件                | 行号                  |
| --------------- | ------------------- | --------------------- |
| USB CDC 初始化  | freertos.c          | ~217                  |
| RX 数据处理     | usb_cdc_interface.c | vUSB_CDC_RxTask()     |
| TX 数据发送     | usb_cdc_interface.c | vUSB_CDC_TxTask()     |
| ISR 回调        | usbd_cdc_if.c       | CDC_Receive_FS()      |
| 发送完成        | usbd_cdc_if.c       | CDC_TransmitCplt_FS() |
| 线程安全 printf | usb_cdc_interface.c | USB_CDC_Printf()      |

---

## 💬 问题反馈

若遇到问题，请提供：

1. 编译错误信息（完整）
2. RTT 日志输出
3. PC 端虚拟串口设备名称
4. CubeMX 配置截图（NVIC 优先级、时钟配置）
