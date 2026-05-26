# T1_IMU_Rx

HWT101CT @ **USART2**（PD5 TX / PD6 RX，**115200**，DMA + IDLE）。模块波特率需与 Cube 一致（出厂配置或上位机一次性设置）。

## 数据流

```text
USART2 DMA IDLE → lwrb → TaskNotify → T1 解析 Wit 0x55/0x52/0x53
    → 双缓冲快照（yaw + gyro_z 均新鲜才 valid）
        → Queue_IMURawData（新 sample_seq 时入队）
        → RTT [T1] yaw_cdeg=...（200ms）
```

- **帧同步**：`0x55` 后校验类型字节 `0x52`/`0x53`，再收满 11 字节并校验和
- **超时**：角度/角速度任一路超过 100ms 未更新则 `valid=0`，`link=0` 表示串口无 RX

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

## API 文档

- **`BSP_IMU_API.md`** — `bsp_imu` 全部 API、T1 调用顺序、HWT101 配置命令（原 `Gyro_comtx`）

## 相关文件

- `BSP/bsp_imu.c` / `BSP/bsp_imu.h` — 接收解析 + 模块配置发送
- `Core/Src/usart.c` — `HAL_UARTEx_RxEventCallback`
- `Task/include/task_queues.h` — 队列载荷
