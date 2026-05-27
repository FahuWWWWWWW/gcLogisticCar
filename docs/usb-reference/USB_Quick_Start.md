# 🚀 USB 虚拟串口 - 快速开始（3分钟）

## 立即验证 USB 是否工作

### 1️⃣ 烧录固件（30秒）

```bash
cd e:\Learning\Competition\GC_Competition\2027_GC_C\gcLogisticCar\gcLogisticCar
.\workflow\scripts\flash.ps1 -ElfPath "build\Debug\gcLogisticCar.elf"
```

### 2️⃣ 查看RTT日志（15秒）

```bash
.\workflow\scripts\validate.ps1 -Profile pi-usb-protocol
```

**预期看到**：

```
USB CDC Interface Initialized
USB CDC TX Task started
USB CDC RX Task started
```

### 3️⃣ 打开虚拟串口（30秒）

**Windows**：

- 设备管理器 → 端口 → 找 COM 口（如 COM5）
- 打开 putty → Serial → COM5 → Open

**Linux/Mac**：

```bash
minicom -D /dev/ttyACM0
# 或
screen /dev/ttyACM0 115200
```

### 4️⃣ 发送测试数据

输入：`Hello STM32!` 然后 Enter

**预期**：

- 你输入的文本被回显（Ctrl+A+E 看原始输出）
- RTT Viewer 中出现：`USB RX: 13 bytes received`

---

## 如果不工作？

### 问题1：看不到虚拟串口设备

```
原因：USB 时钟或中断优先级配置错误
解决：
1. CubeMX → Clock Configuration → 确保 USB 时钟 = 48 MHz
2. CubeMX → NVIC → USB_OTG_FS interrupt priority = 5
3. 重新生成并编译：.\workflow\scripts\build.ps1 -Preset Debug -Clean
```

### 问题2：RTT 中没看到初始化信息

```
原因：可能编译失败或没有正确烧录
解决：
1. 检查编译输出是否有红色 ERROR（warning 可接受）
2. 重新烧录：.\workflow\scripts\flash.ps1 -ElfPath "build\Debug\gcLogisticCar.elf"
```

### 问题3：有虚拟串口但接收不到数据

```
原因1：USB 还未完成枚举（正常）
解决：等待 1-2 秒后重试

原因2：RX 任务未启动
解决：检查 RTT 中是否显示 "USB CDC RX Task started"
```

---

## 核心代码位置

| 需求           | 文件                | 函数                       |
| -------------- | ------------------- | -------------------------- |
| 发送数据到 PC  | freertos.c          | `USB_CDC_Send()`           |
| 接收 PC 的数据 | freertos.c          | `vUSB_CDC_RxTask()`        |
| 初始化 USB     | freertos.c          | `USB_CDC_Interface_Init()` |
| 格式化输出     | usb_cdc_interface.c | `USB_CDC_Printf()`         |

---

## 集成到你的应用

### 在任何任务中发送数据：

```c
void SomeTask(void *arg) {
    for (;;) {
        USB_CDC_Send((uint8_t *)"Hello!\r\n", 9, 100);
        osDelay(1000);
    }
}
```

### 接收 PC 数据（已在 RX 任务中自动回显）：

```c
// 如需自定义处理，修改 freertos.c 中的 vUSB_CDC_RxTask()
if (rxLen > 0) {
    // 你的处理逻辑
    ProcessCommand(rxBuf, rxLen);
}
```

---

## 常用命令速查

```bash
# 一键编译+烧录
.\workflow\scripts\build.ps1 -Preset Debug && .\workflow\scripts\flash.ps1

# 只编译
.\workflow\scripts\build.ps1 -Preset Debug

# 只烧录
.\workflow\scripts\flash.ps1 -ElfPath "build\Debug\gcLogisticCar.elf"

# 清理后编译
.\workflow\scripts\build.ps1 -Preset Debug -Clean

# 查看 RTT 日志
.\workflow\scripts\validate.ps1 -Profile pi-usb-protocol

# 查看日志文件
cat Logkeeper\rtt-*.log
```

---

## 对了，USB 时钟和中断优先级必须这样配置！

**CubeMX 时钟**：

```
System Clock Mux → PLL Source Select
PLL Parameters → PLLQ = 7（使 PLL 输出 48MHz）
USB Device → 确保 = 48 MHz
```

**CubeMX NVIC**：

```
Middleware → NVIC Configuration
├─ USB OTG FS end point 1 OUT interrupt: Priority 5
├─ USB OTG FS end point 1 IN interrupt: Priority 5
└─ USB OTG FS global interrupt: Priority 5
```

---

## 下一步

✅ 快速验证 USB 工作  
→ 读 `docs/usb-reference/USB_Integration_Guide.md` 了解完整细节  
→ 修改 `vUSB_CDC_RxTask()` 实现自己的命令解析  
→ 在 T5_Comm 任务中接入树莓派协议

---

**有问题？** 查看 `docs/usb-reference/USB_Verification_Checklist.md` 的故障排查章节
