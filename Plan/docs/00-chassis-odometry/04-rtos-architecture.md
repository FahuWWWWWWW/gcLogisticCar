# 第 4 部分 · 嵌入式软件架构重构（FreeRTOS 落地实践）

> 目标：在 STM32F4xx + FreeRTOS 环境下，给出可直接落地的任务划分、优先级、频率、栈深、IPC 资源，
> 并明确**定时器位宽**与**里程累计溢出**的工程处理。

---

## 4.1 任务总表

| ID | 任务名 | 优先级 | 周期 / 触发 | 栈 (Bytes) | 资源 / 说明 |
| --- | --- | --- | --- | --- | --- |
| T1 | `Task_IMU_Rx` | **5 (最高)** | UART DMA + IDLE 中断驱动 | 512 | DMA 半/全完成中断只 *Set Notify*，任务态做解包 |
| T2 | `Task_Encoder_Rx` | 5 | CAN_RX FIFO 中断驱动 | 512 | 从 CAN ISR 通过队列把 4 路 Emm_V5 速度推到任务 |
| T3 | `Task_Odometry`  | 4 | **100 Hz** (`vTaskDelayUntil`) | 1024 | 调用 `Odom_Step()`；持有 `g_odom` 互斥锁 |
| T4 | `Task_Chassis_Ctrl` | 3 | **100 Hz** | 1024 | 读 `g_odom`，跑 Yaw PID + IK，下发 4 轮速度 |
| T5 | `Task_PathPlanner` | 2 | 50 Hz / 事件 | 2048 | 路径/动作组解析，写入 `g_chassis_target` |
| T6 | `Task_Comm_Pi`   | 2 | 串口/CAN 事件 | 1024 | 上位机协议（沿用 2026 `pi_sender`） |
| T7 | `Task_Logger`    | 1 | 10 Hz | 1024 | `printf` 位姿/状态、SD 卡录制 |
| T8 | `Task_Watchdog`  | **6** | 1 Hz | 256 | 检测各任务"心跳"，超时复位 IWDG |
| ISR | TIM6 软件定时器 | — | 1 kHz | — | `xTimerPendFunctionCallFromISR`，刷新心跳 |

> 优先级从 0（最低）到 6（最高）。FreeRTOS 默认 `configMAX_PRIORITIES`=7 即可。

---

## 4.2 任务依赖与数据流

```mermaid
sequenceDiagram
    autonumber
    participant ISR_UART as UART_DMA ISR
    participant T1 as T1 IMU_Rx (prio 5)
    participant ISR_CAN as CAN RX ISR
    participant T2 as T2 Encoder_Rx (prio 5)
    participant T3 as T3 Odometry 100Hz (prio 4)
    participant T4 as T4 Chassis_Ctrl 100Hz (prio 3)
    participant CAN_TX as CAN_TX → Motors

    Note over T3,T4: 100 Hz 节拍 (vTaskDelayUntil 10 ms)

    ISR_UART->>T1: IDLE: notify (DMA 已收 N 字节)
    T1->>T1: 解 0x55 0x53 帧 → yaw_deg, wz_dps
    T1->>T3: 双缓冲 publish(theta, omega)

    ISR_CAN->>T2: RX FIFO0 → queue
    T2->>T2: 按 ID 解 4 路 Emm_V5 速度
    T2->>T3: 双缓冲 publish(v_wheel[4])

    T3->>T3: Odom_OnIMU + unwrap (3.1)(3.2)
    T3->>T3: Odom_OnEncoder
    T3->>T3: FK (1.3) → vx,vy,ω_enc
    T3->>T3: 残差 r=ω_enc·dt−Δθ_imu (3.4)
    alt |r|>ε_θ 或 单轮极差>ε_v
        T3->>T3: slip=1, vx,vy ←β·vx,vy ; θ_fused=θ_imu
    else
        T3->>T3: 互补滤波 (3.3)
    end
    T3->>T3: 中点积分 (1.8) → X,Y,θ
    T3->>T4: xTaskNotifyGive
    T4->>T4: Yaw PID(θ_target − θ_fused) → ω_cmd
    T4->>T4: IK (1.1) → wheel_speeds[4] + 限幅归一化
    T4->>CAN_TX: 4×Emm_V5 速度指令
    Note over T3,T4: 完成本帧 (~30 μs CPU)
```

**ASCII 简版**（不支持 Mermaid 时备查）：

```
                      ┌────────────────────────────────────────┐
                      │             g_odom (mutex)             │
                      └────────────────────────────────────────┘
                            ▲                       ▲      │
                            │ write                 │ write│ read
                            │                       │      ▼
   ┌──────────┐  notify   ┌──────────┐   queue  ┌──────────┐
   │ T1 IMU   │──────────▶│ T3 Odom  │◀─────────│ T4 Chasx │──▶ IK → 4×Wheel CAN
   └──────────┘           └──────────┘          └──────────┘
        ▲                      ▲                      ▲
        │UART DMA              │queue                 │event
        │                      │                      │
   ┌──────────┐         ┌──────────────┐       ┌─────────────┐
   │ HWT101CT │         │ T2 Encoder   │       │ T5 Planner  │
   └──────────┘         │  (CAN RX)    │       └─────────────┘
                        └──────────────┘
```

**关键约束**：
- T3 和 T4 必须 **同周期 同节拍**，T4 用 `g_odom` 时 T3 已写完本帧
  → 实现：T3 完成后通过 `xTaskNotifyGive` 唤醒 T4。
- T1 / T2 是"数据生产者"，**只把最新值写入双缓冲**，T3 在节拍开始时 `swap` 一次。

---

## 4.3 共享数据保护策略

| 共享对象 | 类型 | 保护方式 | 理由 |
| --- | --- | --- | --- |
| `OdomState_t g_odom` | 结构体 | **`xSemaphoreMutex`** + 短临界区 | T3 写、T4/T7 读 |
| 4 轮速度 `g_v_wheel[4]` | 浮点 | **双缓冲** (active/back) | 单生产者(T2)单消费者(T3) |
| IMU `theta_raw, omega` | 浮点 | **double-buffer + memory barrier** | 单生产者(T1)单消费者(T3) |
| `g_chassis_target` | 结构体 | mutex | T5 写、T4 读 |
| CAN 发送 | 句柄 | **mutex** 包裹 `HAL_CAN_AddTxMessage` | T2/T4/T6 都可能发 CAN |

> ⚠️ 不要在 ISR 内做长时间操作。所有 ISR 用 `FromISR` 系列 API 通知任务。

### 双缓冲伪代码

```c
typedef struct { float v[4]; uint32_t seq; } WheelBuf_t;
static WheelBuf_t g_wheel_buf[2];
static volatile uint8_t g_wheel_active = 0;

/* CAN 接收解析任务 (T2) — 写后台缓冲 */
void wheel_publish(const float v[4]) {
    uint8_t back = g_wheel_active ^ 1;
    for (int i = 0; i < 4; ++i) g_wheel_buf[back].v[i] = v[i];
    g_wheel_buf[back].seq = g_wheel_buf[g_wheel_active].seq + 1;
    __DMB();                      /* 内存屏障，保证 v[] 先于 active 切换可见 */
    g_wheel_active = back;
}

/* T3 读：原子取 active 索引即可 */
const WheelBuf_t* wheel_get(void) { return &g_wheel_buf[g_wheel_active]; }
```

---

## 4.4 IMU 接收的 DMA + IDLE 改造

2026 项目 `Algo_gyrouse.c::Get_yaw` 是 **轮询解析 22 字节缓冲**，效率低且容易丢帧。
推荐改造：

```c
/* 配置 USARTx + DMA 循环模式接收，长度 64 (≥ 2 帧) */
HAL_UARTEx_ReceiveToIdle_DMA(&huart_imu, g_imu_dma_buf, IMU_DMA_LEN);

/* IDLE 中断回调（HAL 已提供 ReceiveToIdle 版本） */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size) {
    if (huart->Instance == USARTx_IMU) {
        /* 1) 把 [0..Size) 拷到环形 FIFO */
        FIFO_Push(&g_imu_fifo, g_imu_dma_buf, Size);
        /* 2) 通知 T1 解析 */
        BaseType_t hp = pdFALSE;
        vTaskNotifyGiveFromISR(g_task_imu, &hp);
        portYIELD_FROM_ISR(hp);
        /* 3) 重启 DMA */
        HAL_UARTEx_ReceiveToIdle_DMA(huart, g_imu_dma_buf, IMU_DMA_LEN);
    }
}

/* T1 任务态：从 FIFO 找帧头 0x55 0x53，解 Yaw + GyroZ */
void Task_IMU_Rx(void* arg) {
    uint8_t pkt[11];
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        while (FIFO_TryReadFrame(&g_imu_fifo, 0x55, 0x53, pkt, 11)) {
            int16_t raw_yaw  = (int16_t)((pkt[7]<<8) | pkt[6]);
            int16_t raw_wz   = (int16_t)((pkt[5]<<8) | pkt[4]);   /* 0x52 帧或本帧角速度 */
            float yaw_deg    = raw_yaw * 180.0f / 32768.0f;
            float wz_dps     = raw_wz  * 2000.0f / 32768.0f;      /* 量程 2000°/s */
            imu_publish(yaw_deg, wz_dps);   /* 双缓冲写入 */
        }
    }
}
```

> 优势：**任意时序的串口数据**都不会丢帧，CPU 占用从原 ~5% 降到 < 0.5%。

---

## 4.5 编码器/电机位置读取

### 4.5.1 Emm_V5 + CAN：建议改用"实时速度"指令

2026 `Emm_V5_Get_Nowlocate` 用 `while(1) HAL_CAN_GetRxMessage` 阻塞等待，
**禁止在 RTOS 任务里这样写**。改造：

1. 主控以 **200 Hz** 周期通过 `Task_Encoder_Tx` 群发 4 个电机的 `0x35 速度查询命令`；
2. CAN_RX FIFO0 中断把每个返回帧推入 `g_can_q`；
3. `Task_Encoder_Rx` 从队列取出，按 ID 解析速度，写入 `g_v_wheel` 双缓冲。

不需要每帧都查位置（避免位置回环歧义），位置只用于"开机回零"和长跑校验。

### 4.5.2 增量式编码器（如改用 BLDC / 直流减速电机）

使用 STM32 编码器接口模式：

```c
/* TIM2 / TIM5：32 位计数器 — 强烈推荐 */
__HAL_TIM_SET_AUTORELOAD(&htim2, 0xFFFFFFFFU);
HAL_TIM_Encoder_Start(&htim2, TIM_CHANNEL_ALL);

uint32_t enc_now  = __HAL_TIM_GET_COUNTER(&htim2);
int32_t  delta    = (int32_t)(enc_now - enc_last);   /* 自动处理无符号回环 */
enc_last = enc_now;
```

| 定时器 | 位宽 | 是否推荐 |
| --- | --- | --- |
| TIM2, TIM5 | **32 位** | ★★★★★ 推荐 |
| TIM1, TIM3, TIM4, TIM8 | 16 位 | 仅在低速时凑合用，需软件做高 16 位扩展 |

---

## 4.6 定时器位宽与里程累计溢出处理

### 4.6.1 计数器回环（硬件层）
公式 (1.5)：用 **无符号减法 + 强转 int32_t** 自动处理，无需判断溢出。
16 位定时器在 0.05 m 半径轮 + 1024 PPR + 60 rpm 下，**0.65 s 即满量程**，必须做软件高位扩展或换 32 位。

### 4.6.2 累计里程（软件层）

里程计积分把 \(v\Delta t\) 不断累加到 `s->X / s->Y`：

| 数据类型 | 范围 | 走 1 m / 1 mm 后多久溢出 | 推荐 |
| --- | --- | --- | --- |
| `int32_t` (单位 1 mm) | ±2.1×10⁶ m | 永远够 | 仅做"截断后输出" |
| `float` (32 位) | 1.6×10⁷ 后丢精度 | ~1 km 时小数位降到 cm 级 | ★ 短场景可用 |
| **`double` (64 位)** | 远超场地 | 永远够 | ★★★★★ 推荐 |

**实践**：核心状态 `OdomState_t` 内部用 `float` 即可（赛场 < 10 m）；
若赛季要做长跑（如全场漫游 + SLAM），把 `X / Y` 升级为 `double`，CPU 代价可忽略（F4 有 FPU 但 double 走软件）。

### 4.6.3 时间戳

用 `xTaskGetTickCount()` (32 位 ms) 做 \(\Delta t\) 计算，
**STM32 默认 systick 1 ms / tick，2³² ms ≈ 49.7 天**才回环，比赛绝对够。

```c
TickType_t now = xTaskGetTickCount();
float dt = (float)(now - last_tick) / 1000.0f;   /* 自动处理回环 */
last_tick = now;
```

---

## 4.7 CPU / 内存占用预算（STM32F407 @ 168 MHz）

| 任务 | CPU 占用 | 备注 |
| --- | --- | --- |
| T1 IMU 解析 | < 0.5% | DMA 后任务态解 11 字节 |
| T2 编码器 | ~1% | CAN 中断 + 4 帧解析 |
| T3 Odom (100 Hz) | ~1% | `cosf/sinf` 各 1 次 |
| T4 Chassis (100 Hz) | ~1% | PID + IK |
| T5 Planner | < 1% | 事件驱动 |
| 其它 | < 1% | logger / shell / watchdog |
| **总占用** | **~5%** | 留 95% 给视觉/上位机/扩展 |

| 资源 | 用量 |
| --- | --- |
| RAM (任务栈合计) | ~8 KB |
| 互斥锁 / 信号量 | 6 个 |
| 队列 | 2 个 (`g_can_q`, `g_event_q`) |
| Notify | 4 个（按任务） |

---

## 4.8 移植与兼容（从 2026 RT‑Thread Nano 切到 FreeRTOS）

| RT-Thread Nano API | FreeRTOS 等价 |
| --- | --- |
| `rt_thread_create / startup` | `xTaskCreate` |
| `rt_thread_mdelay` | `vTaskDelay` |
| `rt_kprintf` | 可用 `printf`（重定向 USART） |
| `rt_mq_*` | `xQueueCreate / Send / Receive` |
| `rt_sem_*` | `xSemaphoreCreateBinary / Take / Give` |
| `INIT_APP_EXPORT` | 主函数显式 `xTaskCreate` |
| `MSH_CMD_EXPORT` | 改用串口 shell（如 letter shell / cli） |

---

## 4.9 工程目录建议

```
2027_GC_C/
├── 方案计划/                          ← 本目录
└── Firmware/                          ← 后续落地代码
    ├── BSP/
    │   ├── bsp_uart_dma.c/h           (IMU)
    │   ├── bsp_can.c/h                (Emm_V5)
    │   └── bsp_encoder.c/h            (TIM 编码器接口, 备选)
    ├── Algo/
    │   ├── odom_fusion.c/h            ★ 第3部分核心模块
    │   ├── chassis_kinematics.c/h     IK + 限幅
    │   └── chassis_pid.c/h
    ├── App/
    │   ├── task_imu.c
    │   ├── task_encoder.c
    │   ├── task_odom.c
    │   ├── task_chassis.c
    │   ├── task_planner.c
    │   └── task_logger.c
    └── Middlewares/FreeRTOS/...
```

---

## 4.10 调试与可视化建议

1. **位姿打点**：T7 `Task_Logger` 以 50 Hz 把 \((X,Y,\theta,vx,vy,slip)\) 通过 USART 发送，
   PC 端用 SerialPlot / 自制 Python 脚本绘 2D 轨迹。
2. **故障注入测试**：人为悬空一轮、急转弯撞墙、长时间静止零漂，验证 `slip_counter / fault_flag`。
3. **看门狗策略**：T8 监控 T3 心跳，连续 200 ms 无更新 → IWDG 复位；可在串口屏上显示故障码。
4. **录制回放**：T7 写 SD 卡 CSV，赛后分析；上位机 (Pi) 也可接收并绘图。

---

## 4.11 实施 Roadmap

| 周次 | 里程碑 |
| --- | --- |
| W1 | 硬件清单确定，CubeMX 配置好 USART_DMA / CAN / TIM2 32位 |
| W2 | T1 IMU + T2 Encoder 跑通，串口能稳定打 \(\theta_{imu}\) 与 4 轮速度 |
| W3 | `odom_fusion.c` 集成、T3 100 Hz 跑通，地面推车闭合验证 |
| W4 | T4 Chassis Ctrl 接入 \((X,Y,\theta)\) 反馈，做"前进 1 m 自动停"测试 |
| W5 | 残差打滑检测调阈值，做悬空轮、地面打滑场景测试 |
| W6 | T5 路径规划 / 动作组迁移，全流程联调 |
| W7+ | 视情况升级 EKF；上位机可视化与赛季实测 |

---

至此 4 大支柱文档完成。

- 回到本子方案的主索引：[`../../README.md`](../../README.md)
- 上一篇：[`03-fusion-algorithm.md`](03-fusion-algorithm.md)
- **实施指南**：[`05-simple-fk-implementation.md`](05-simple-fk-implementation.md) — 极简驱动轮FK方案（1天快速落地）
- 与本届赛题（智能搬运）整合的国特方案，请参阅根索引中"第二部分"各篇。
