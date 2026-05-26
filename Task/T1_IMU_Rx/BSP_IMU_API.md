# bsp_imu API 用法（T1_IMU_Rx）

头文件：`BSP/bsp_imu.h`  
实现：`BSP/bsp_imu.c`（含原 `Gyro_comtx.c/.h` 的 HWT101 配置发送）

硬件：**USART2** 115200，PD5 TX → 模块 RX，PD6 RX ← 模块 TX。  
数据帧：Wit `0x55` + `0x52`（角速度）/ `0x53`（角度）。  
配置帧：Wit `0xFF 0xAA` + cmd + data（经同一 USART2 发送）。

---

## 1. 类型

### `IMU_Data_t` — 解算快照

| 字段 | 类型 | 说明 |
|------|------|------|
| `yaw_deg` | float | 航向角（°），已减软件零点，范围约 [-180, 180] |
| `gyro_z_dps` | float | Z 轴角速度（°/s） |
| `timestamp_ms` | uint32_t | 快照发布时间（`HAL_GetTick()`） |
| `angle_time_ms` | uint32_t | 最近一次 0x53 帧时间 |
| `gyro_time_ms` | uint32_t | 最近一次 0x52 帧时间 |
| `valid` | bool | 角度、角速度两路均在 `IMU_STALE_MS`（100ms）内更新 |
| `angle_ok` / `gyro_ok` | bool | 是否曾收到对应帧 |

### `BSP_IMU_Stats_t` — 诊断计数

`angle_frames`、`gyro_frames`、`checksum_errors`、`parse_errors`、`rx_bytes`、`rb_overflow`。

### `IMU_CalibState_t` — 软件零点校准状态

`IMU_CALIB_IDLE` / `IMU_CALIB_IN_PROGRESS` / `IMU_CALIB_DONE`。

---

## 2. 初始化与数据通路（T1 必用）

### `BSP_IMU_SetNotifyTask(void *task_handle)`

- **何时**：`BSP_IMU_Init()` 之前，传入当前任务句柄（如 `(void *)osThreadGetId()`）。
- **作用**：DMA IDLE 收到数据后 `vTaskNotifyGiveFromISR` 唤醒 T1。
- **示例**：

```c
BSP_IMU_SetNotifyTask((void *)osThreadGetId());
if (!BSP_IMU_Init()) { /* 失败处理 */ }
```

### `BSP_IMU_Init(void)` → `bool`

- 初始化 lwrb、启动 `HAL_UARTEx_ReceiveToIdle_DMA`，等待首帧（约 800ms）。
- **成功**：已收到角度+角速度且 `valid`。
- **失败**：无数据流，T1 应停业务循环并打日志。

### `BSP_IMU_ProcessTask(void)`

- **何时**：T1 被 TaskNotify 唤醒后（或轮询时）调用。
- **作用**：从环形缓冲解析 Wit 帧，更新双缓冲快照。

### `BSP_IMU_RxIdleCallback(uint16_t size)`

- **何时**：仅由 `Core/Src/usart.c` 中 `HAL_UARTEx_RxEventCallback` 调用（ISR）。
- **禁止**：任务里不要调用。

---

## 3. 读取解算结果（T1 / T3 / T4）

### `BSP_IMU_GetData(IMU_Data_t *data)` / `BSP_IMU_GetPose(IMU_Data_t *pose)` → `bool`

- 拷贝当前快照；**仅当** 0x53 与 0x52 均在 `IMU_STALE_MS` 内更新时返回 `true`（避免运动时读到过期 `gz`）。
- **推荐**：T3 里程计 100Hz 定时调用 `GetPose`。

```c
IMU_Data_t imu;
if (BSP_IMU_GetData(&imu)) {
    float yaw = imu.yaw_deg;
    float wz  = imu.gyro_z_dps;
}
```

### `BSP_IMU_GetSampleSeq(void)` → `uint32_t`

- 每解析成功发布一帧（0x52 或 0x53）递增。
- **用途**：检测是否有新样本（T1 入队：`seq != last_seq`）。

### `BSP_IMU_GetYaw(void)` / `BSP_IMU_GetGyroZ(void)` → `float`

- 读快照标量，**不检查**超时；调试/RTT 可用，融合请用 `GetData`。

### `BSP_IMU_IsValid(void)` / `BSP_IMU_IsLinkOk(void)` → `bool`

| API | 含义 |
|-----|------|
| `IsValid` | 角度+角速度均新鲜 |
| `IsLinkOk` | 100ms 内有 UART RX（不论是否解析成功） |

---

## 4. 软件零点（固件偏置，不发给模块）

| 宏 | 作用 |
|----|------|
| `BSP_IMU_ZERO_YAW_AT_BOOT` | Init 时静止采 **20 帧 0x53** 求平均 → `g_yaw_offset` |
| `BSP_IMU_ZERO_GYRO_AT_BOOT` | Init 时静止采 **20 帧 0x52** 求平均 → `g_gyro_z_offset` |
| `BSP_IMU_MODULE_YAW_ZERO_AT_BOOT` | 写模块 0x76（不推荐每次上电） |

**重要**：航向零点与角速度零点相互独立；`BSP_IMU_ZeroYaw()` / 模块 0x76 **不会** 校正 `gz`。  
上电后约 **3s 内保持车体静止**，否则 Init 可能因采不够帧而失败。

### `BSP_IMU_StartCalibration(void)`

- 运行中重新做航向平均零点（约 20 帧 0x53，须静止）。

### `BSP_IMU_GetCalibState(void)` → `IMU_CalibState_t`

### `BSP_IMU_ResetYaw(void)` / `BSP_IMU_ZeroYaw(void)`

- 将**当前显示航向**并入 `g_yaw_offset`，并把连续角 `yaw_deg_cont` 置 0；**不改变** `g_gyro_z_offset`。

```c
BSP_IMU_StartCalibration();
while (BSP_IMU_GetCalibState() == IMU_CALIB_IN_PROGRESS) {
    BSP_IMU_ProcessTask();
    osDelay(10);
}
```

---

## 5. 统计与队列辅助（T1）

### `BSP_IMU_GetStats(BSP_IMU_Stats_t *stats)`

### `BSP_IMU_GetQueuePutCount(void)` / `BSP_IMU_NotifyQueuePut(void)`

- T1 在 `osMessageQueuePut` 成功后调用 `NotifyQueuePut`，用于 RTT 统计。

---

## 6. HWT101 模块配置（原 Gyro_comtx，经 USART2）

> **注意**：改模块波特率后，必须同步修改 CubeMX USART2 波特率并重新烧录。  
> 正常运行时**不要**在 T1 循环里调用下列函数；仅产线/一次性配置或 Shell 命令使用。  
> `BSP_IMU_ModuleCalibrateYaw()` 会阻塞约 **25s**。

### `BSP_IMU_SendCommand(uint8_t cmd, uint16_t data)` → `bool`

- 发送 `FF AA cmd dataL dataH`。
- 命令字见 `HWT101_CMD_*`，波特/速率寄存器见 `HWT101_BAUD_*`、`HWT101_OUTPUT_RATE_*`。

### `BSP_IMU_SaveConfig(void)`

- 解锁 → 保存到模块 Flash。

### `BSP_IMU_SetModuleBaudRate(uint8_t baud_reg)`

- 例：`BSP_IMU_SetModuleBaudRate(HWT101_BAUD_115200);`

### `BSP_IMU_SetModuleOutputRate(uint8_t rate_reg)`

- 例：`BSP_IMU_SetModuleOutputRate(HWT101_OUTPUT_RATE_100HZ);`

### `BSP_IMU_SetModuleYawZero(void)`

- 模块偏航零点写入并保存。

### `BSP_IMU_ModuleCalibrateYaw(void)`

- 模块内部偏航校准（阻塞 ~25s）+ 零点 + 保存。

### `BSP_IMU_ModuleResetDefaults(void)`

- 恢复模块默认寄存器（不自动保存，按需再 `SaveConfig`）。

**一次性配置示例**（在专用初始化任务中，且 USART2 已与模块波特率一致）：

```c
/* 模块已是 115200 时仅设输出频率 */
BSP_IMU_SetModuleOutputRate(HWT101_OUTPUT_RATE_100HZ);
```

---

## 7. T1_IMU_Rx 推荐调用顺序

```text
osDelay(200);
BSP_IMU_SetNotifyTask(osThreadGetId());
BSP_IMU_Init()  ──失败──► 死循环 + RTT 报错
loop:
  ulTaskNotifyTake(...)
  BSP_IMU_ProcessTask()
  if (seq 变化 && BSP_IMU_GetData) ──► Queue_IMURawData + NotifyQueuePut
  每 200ms ──► RTT：GetYaw/GetGyroZ/GetStats/IsValid/IsLinkOk
```

T3 应 **直接** `BSP_IMU_GetData()`，不要依赖队列里积压的旧数据。

---

## 8. 相关文件

| 文件 | 说明 |
|------|------|
| `Core/Src/usart.c` | `HAL_UARTEx_RxEventCallback` → `BSP_IMU_RxIdleCallback` |
| `Task/include/task_queues.h` | `IMU_QueueMsg_t` |
| `Task/T1_IMU_Rx/T1_IMU_Rx.c` | 参考实现 |
| `BSP/Gyro_comtx.c/.h` | **已合并删除**，请只包含 `bsp_imu.h` |
