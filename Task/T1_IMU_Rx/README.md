# T1_IMU_Rx

HWT101CT @ **USART2**（PD5 TX / PD6 RX，**115200**，DMA + IDLE）。模块波特率需与 Cube 一致（出厂配置或上位机一次性设置）。

## 数据流

```text
USART2 DMA IDLE → bsp_imu (lwrb + 0x55/0x52/0x53 解析)
    → T1_IMU_Rx_Task (5ms)
        → Queue_IMURawData (12B: yaw, gyro_z, timestamp)
        → RTT [T1] yaw_cdeg=... (200ms)
```

## 自动化验证

| 脚本 / Profile | 用途 |
|----------------|------|
| `validate.ps1 -Profile imu-smoke` | **链路**：`IMU ok`、`valid=1`、`rxB>0` |
| `imu-rotate-verify.ps1` | **角度**：提示旋转约 90°，检测 yaw 变化 |

```powershell
.\workflow\scripts\validate.ps1 -Profile imu-smoke -Probe JLink
.\workflow\scripts\imu-rotate-verify.ps1
```

## 接线

| MCU | 模块 |
|-----|------|
| PD6 (RX) | HWT101 **TX** |
| PD5 (TX) | HWT101 **RX** |
| GND | GND |

## 相关文件

- `BSP/bsp_imu.c` — 驱动
- `Core/Src/usart.c` — `HAL_UARTEx_RxEventCallback`
- `Task/include/task_queues.h` — 队列载荷
