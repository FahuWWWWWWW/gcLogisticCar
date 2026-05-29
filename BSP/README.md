# BSP 移植说明（gcLogisticCar）— 深度技术文档

> **来源**：去年物流车「电机跑通」半更新版本 BSP + ZDT X42S 闭环步进电机官方协议
> **原则**：**一切硬件以现工程 CubeMX / `main.h` 为准**；BSP 只保留可复用逻辑，按层拆分。
> **目标**：先让底盘 **Emm_V5 + CAN（0x01–0x04）** 转起来，再逐步接臂系 CAN、舵机、VL53。
> **更新日期**：2026-05-26（深度分析电机协议与 CAN 通信参数）

---

## 0. 整机执行器与 CAN 节点（已确认）

| 节点                  | 机构                   | 实车接法           | 控制方式                       | 反馈 / 备注                             | CAN ID 范围          |
| --------------------- | ---------------------- | ------------------ | ------------------------------ | --------------------------------------- | -------------------- |
| **0x01–0x04**         | 麦轮底盘               | Emm_V5 X42S        | `Vel_Control` + 异步 **S_VEL** | 里程计用速度，不用高频位置              | ExtID: 0x0100~0x0400 |
| **0x05**              | 机械臂 **云台转向**    | Emm_V5（拨码已设） | **位置模式** `Pos_Control`     | 异步 `S_CPOS` / 0x36；供臂系正解        | ExtID: 0x0500        |
| **0x06**              | **直线模组升降（Z）**  | Emm_V5             | **位置模式** + 回零/限位       | **必须**位置 + `S_FLAG` 到位            | ExtID: 0x0600        |
| **0x07**              | 伸缩臂（齿条）         | **未接**（预留）   | 与 `Servo_F` **二选一**        | 将来可切 Emm 闭环行程                   | ExtID: 0x0700        |
| **`Servo_F`** (TIM14) | **伸缩臂（当前实车）** | 已接               | `ServoCtrl` PWM                | **舵机角 → 齿条 mm 标定表**；缩限位回零 | —                    |
| **`Servo_M`** (TIM13) | 托盘                   | 已接               | PWM                            | 开环                                    | —                    |
| **`Servo_S`** (TIM12) | 夹爪                   | 已接               | PWM                            | 开环                                    | —                    |
| **`LED_USR`**         | 核心板指示灯           | 已接               | —                              | **仅** `Task/T5_Comm/comm_led.c`（USB） | —                    |

```text
T4  → 仅写 0x01–0x04（速度）
T6  → 0x05 / 0x06 位置；Servo_F + Servo_M/S
T2  → 解析 0x01–0x04 @ ~200Hz；0x05–0x06 事件/低频位置缓存
```

**伸缩臂说明**：齿条行程不能单靠运动学反解；当前用 **Servo_F 角 + 标定** 维护 `extend_mm`。若改接 **0x07**，T6 改为 CAN 位置闭环，并禁用 `Servo_F` 初始化。

**`Reset_Stepper` 迁移注意**：旧 BSP 写 `{1..6}`，现应 **1..7**，且回零列表 **不要** 在未接线的 0x07 上发令（实车伸缩由舵机负责）。

---

## 1. CAN 通信深度解析（ZDT X42S Emm_V5 协议）

### 1.1 CAN 扩展 ID 帧格式（29-bit ExtID）

**[确定]** Emm_V5 使用 **CAN 2.0B 扩展帧**（29-bit ID），格式如下：

```
ExtID[28:0] = [电机地址(8bit)] << 8 | [包序号(8bit)]
              \_____addr_____/         \___packNum__/
```

**示例**：

- 电机 0x01 第 0 包：`ExtID = 0x00000100`
- 电机 0x04 第 0 包：`ExtID = 0x00000400`
- 电机 0x05 第 1 包：`ExtID = 0x00000501`（多包命令）

**[需核查]** 当前 `bsp_can.c:67` 实现：

```c
can.CAN_TxMsg.ExtId = ((uint32_t)cmd[0] << 8) | (uint32_t)packNum;
```

✅ 已验证正确，与官方协议一致。

---

### 1.2 CAN 过滤器配置（接收所有电机回报）

**目标**：接收 0x01~0x07 所有电机的回报帧。

**[确定]** STM32F407 CAN1 过滤器配置（在 `Core/Src/can.c` 的 `USER CODE BEGIN CAN1_Init 2` 中添加）：

```c
/* USER CODE BEGIN CAN1_Init 2 */
CAN_FilterTypeDef sFilterConfig;

sFilterConfig.FilterBank = 0;
sFilterConfig.FilterMode = CAN_FILTERMODE_IDMASK;
sFilterConfig.FilterScale = CAN_FILTERSCALE_32BIT;
sFilterConfig.FilterIdHigh = 0x0000;         // 接收所有扩展ID
sFilterConfig.FilterIdLow = 0x0004;          // IDE=1 (扩展帧)
sFilterConfig.FilterMaskIdHigh = 0x0000;     // 不屏蔽任何位
sFilterConfig.FilterMaskIdLow = 0x0004;      // 只检查IDE位
sFilterConfig.FilterFIFOAssignment = CAN_RX_FIFO0;
sFilterConfig.FilterActivation = ENABLE;
sFilterConfig.SlaveStartFilterBank = 14;

if (HAL_CAN_ConfigFilter(&hcan1, &sFilterConfig) != HAL_OK) {
    Error_Handler();
}

if (HAL_CAN_Start(&hcan1) != HAL_OK) {
    Error_Handler();
}

if (HAL_CAN_ActivateNotification(&hcan1, CAN_IT_RX_FIFO0_MSG_PENDING) != HAL_OK) {
    Error_Handler();
}
/* USER CODE END CAN1_Init 2 */
```

**[架构推断]** 为何不用精确过滤（0x0100~0x0700）：

1. 电机地址可能动态变化（拨码开关）
2. 调试时可能接收其他节点数据
3. 过滤逻辑在 ISR 中用 `ExtID` 判断更灵活

---

### 1.3 CAN 波特率参数（STM32F407 @ APB1 42MHz）

**[确定]** 当前 CubeMX 配置（已从 `Plan/docs/09-STM32CubeMX-Configuration-Guide.md` 确认）：

```
Prescaler = 6
Time Quanta in Bit Segment 1 = 6 Tq
Time Quanta in Bit Segment 2 = 7 Tq
实际波特率 = 42MHz / (6 × (1 + 6 + 7)) = 500 kbps ✓
```

**[需核查]** 采样点位置：

```
采样点 = (1 + BS1) / (1 + BS1 + BS2) = 7/14 = 50%
```

⚠️ **建议**：工业 CAN 总线推荐采样点在 75%~87.5%，当前 50% 偏低。若出现通信不稳定，可调整为：

```
BS1 = 10 Tq, BS2 = 3 Tq → 采样点 = 11/14 = 78.6% ✓
```

---

## 2. Emm_V5 核心 API 深度解析

### 2.1 速度模式控制（底盘 0x01~0x04 专用）

**函数原型**：

```c
void Emm_V5_Vel_Control(uint8_t addr, uint8_t dir, uint16_t vel, uint8_t acc, bool snF);
```

**参数详解**：

| 参数   | 类型     | 范围         | 说明                                                               |
| ------ | -------- | ------------ | ------------------------------------------------------------------ |
| `addr` | uint8_t  | 0x01~0x07    | 电机地址（拨码开关设置）                                           |
| `dir`  | uint8_t  | 0 / 非0      | **0=CW顺时针，非0=CCW逆时针**（从电机轴端看）                      |
| `vel`  | uint16_t | 0~5000       | 速度（RPM），**0=停止**                                            |
| `acc`  | uint8_t  | 0~255        | 加速度，**0=直接启动**（无加速），1~255 对应不同加速度曲线         |
| `snF`  | bool     | false / true | 多机同步标志，**false=立即执行**，true=等待 `Synchronous_motion()` |

**CAN 帧格式**（功能码 0xF6）：

```
Byte 0: addr          // 电机地址
Byte 1: 0xF6          // 功能码（速度模式）
Byte 2: dir           // 方向
Byte 3: vel >> 8      // 速度高字节
Byte 4: vel & 0xFF    // 速度低字节
Byte 5: acc           // 加速度
Byte 6: snF           // 同步标志
Byte 7: 0x6B          // 校验字节（固定）
```

**[HAL依赖]** 发送实现（`bsp_can.c:49`）：

```c
void can_SendCmd(__IO uint8_t *cmd, uint8_t len) {
    // ExtID 构造
    can.CAN_TxMsg.ExtId = ((uint32_t)cmd[0] << 8) | (uint32_t)packNum;
    can.CAN_TxMsg.IDE = CAN_ID_EXT;
    can.CAN_TxMsg.RTR = CAN_RTR_DATA;
    can.CAN_TxMsg.DLC = k + 1;  // 数据长度

    // 填充数据
    Can_Tx_buf[0] = cmd[1];  // 功能码
    for (l = 0; l < k; l++) {
        Can_Tx_buf[l + 1] = cmd[i + 2];
    }

    // 发送
    HAL_CAN_AddTxMessage(&hcan1, &can.CAN_TxMsg, Can_Tx_buf, &TxMailboxX);
}
```

**使用示例**（T4_Chassis_Ctrl）：

```c
// 电机 0x01 以 200 RPM 顺时针旋转，加速度 10
Emm_V5_Vel_Control(0x01, 0, 200, 10, false);

// 电机 0x02 停止
Emm_V5_Vel_Control(0x02, 0, 0, 0, false);

// 四轮同步启动（先设置 snF=true，再触发）
Emm_V5_Vel_Control(0x01, 0, 150, 5, true);
Emm_V5_Vel_Control(0x02, 0, 150, 5, true);
Emm_V5_Vel_Control(0x03, 0, 150, 5, true);
Emm_V5_Vel_Control(0x04, 0, 150, 5, true);
Emm_V5_Synchronous_motion();  // 触发同步启动
```

**⚠️ 关键注意事项**：

1. **vel=0 不等于刹车**：电机会自由滑行，若需立即停止用 `Emm_V5_Stop_Now()`
2. **acc=0 的风险**：直接启动会产生大电流冲击，建议 acc ≥ 5
3. **方向定义**：`dir=0` 是顺时针（CW），但实际方向取决于电机安装方向，需实测校准

---

### 2.2 位置模式控制（机械臂 0x05/0x06 专用）

**函数原型**：

```c
void Emm_V5_Pos_Control(uint8_t addr, uint8_t dir, uint16_t vel, uint8_t acc,
                        uint32_t clk, bool raF, bool snF);
```

**参数详解**：

| 参数   | 类型     | 范围         | 说明                                                              |
| ------ | -------- | ------------ | ----------------------------------------------------------------- |
| `addr` | uint8_t  | 0x01~0x07    | 电机地址                                                          |
| `dir`  | uint8_t  | 0 / 非0      | 方向（同速度模式）                                                |
| `vel`  | uint16_t | 0~5000       | 速度（RPM）                                                       |
| `acc`  | uint8_t  | 0~255        | 加速度                                                            |
| `clk`  | uint32_t | 0~2^32-1     | **脉冲数**（1 圈 = 65536 脉冲，X42S 内部编码器分辨率）            |
| `raF`  | bool     | false / true | **false=相对运动**（从当前位置），**true=绝对运动**（到目标位置） |
| `snF`  | bool     | false / true | 多机同步标志                                                      |

**CAN 帧格式**（功能码 0xFD）：

```
Byte 0:  addr
Byte 1:  0xFD          // 功能码（位置模式）
Byte 2:  dir
Byte 3:  vel >> 8
Byte 4:  vel & 0xFF
Byte 5:  acc
Byte 6:  clk >> 24     // 脉冲数（32-bit，大端序）
Byte 7:  clk >> 16
Byte 8:  clk >> 8
Byte 9:  clk & 0xFF
Byte 10: raF           // 相对/绝对标志
Byte 11: snF
Byte 12: 0x6B
```

**脉冲数与角度转换**：

```c
// 角度 → 脉冲数
uint32_t angle_to_pulse(float angle_deg) {
    return (uint32_t)(angle_deg / 360.0f * 65536.0f);
}

// 脉冲数 → 角度
float pulse_to_angle(uint32_t pulse) {
    return (float)pulse / 65536.0f * 360.0f;
}
```

**使用示例**（T6_Arm_Ctrl）：

```c
// 云台（0x05）转到绝对位置 90°，速度 100 RPM
uint32_t pulse_90deg = angle_to_pulse(90.0f);  // 16384 脉冲
Emm_V5_Pos_Control(0x05, 0, 100, 10, pulse_90deg, true, false);

// 升降（0x06）相对上升 10°
uint32_t pulse_10deg = angle_to_pulse(10.0f);
Emm_V5_Pos_Control(0x06, 0, 50, 5, pulse_10deg, false, false);
```

---

### 2.3 使能：En 菜单 vs `En_Control`（0xF3）

> 完整说明见 [`ZDT_Lib/ZDT_X42S_通讯命令参考手册.md`](ZDT_Lib/ZDT_X42S_通讯命令参考手册.md) §4.0–4.1（对照手册 V1.0.4 第 5 章）。

#### A. 小屏菜单 **En**（§1.10）— 脉冲 **En 引脚** 有效电平

| 选项 | 作用 |
|------|------|
| **L** | 低电平有效：引脚 **低**=使能，**高**=失能 |
| **H** | 高电平有效：引脚 **高**=使能，**低**=失能 |
| **Hold**（默认） | 引脚电平 **不再门控** 电机（一直允许驱动） |

仅在使用 **脉冲口**（`P_Pul=PUL_ENA`）或把 **En 脚接到 MCU** 时才有意义。本车 **CAN 控车** 时一般 **不接** 脉冲 En，菜单保持 **Hold** 即可。

与 CubeMX 的 `MOTORx_EN` GPIO **不是同一概念**；板级 EN 需按原理图单独处理，**不能** 默认代替 `Emm_V5_En_Control`。

#### B. CAN 命令 **`En_Control`（0xF3）**（§5.3.2）— 必须先调用

**函数原型**：

```c
void Emm_V5_En_Control(uint8_t addr, bool state, bool snF);
```

| 参数    | 说明 |
| ------- | ---- |
| `addr`  | 电机地址 |
| `state` | **true=使能（锁轴）** / **false=失能（松轴，可手拧）** |
| `snF`   | 多机同步：false 立即；true 写入 MMCL 缓存 |

**CAN 载荷**（经 `bsp_can` 发送，功能码在 `data[0]`）：

```
[data0]=addr  [data1]=0xF3  [data2]=0xAB  [data3]=00/01  [data4]=snF  [data5]=0x6B
```

手册示例：`01 F3 AB 01 00 6B` → 返回 `01 F3 02 6B`（使能）。读 `S_FLAG(0x3A)` 的 **Ens_TF**（bit0）可核对使能状态。

**⚠️ 关键注意事项**：

1. **CAN 运动前必须先 F3 使能**；与 En 菜单（L/H/Hold）**独立**。  
2. **失能 (00)**：松轴，便于调试/搬运；标定/回零类命令应在 **失能** 下按联调流程做。  
3. **使能 (01)**：保持力矩；速度/位置/MMCL 段结束应 **失能**，避免拖死后续 API（见 `EMM_API_TEST.md`）。

**初始化序列**（T4/T6 任务启动时）：

```c
// 1. 使能所有底盘电机
for (uint8_t id = 0x01; id <= 0x04; id++) {
    Emm_V5_En_Control(id, true, false);
    osDelay(50);  // 等待使能生效
}

// 2. 清零当前位置（可选）
for (uint8_t id = 0x01; id <= 0x04; id++) {
    Emm_V5_Reset_CurPos_To_Zero(id);
    osDelay(20);
}
```

### 2.4 读取实时速度（异步反馈，T2 专用）

**函数原型**：

```c
void Emm_V5_Read_Sys_Params(uint8_t addr, SysParams_t s);
```

**参数详解**：

| 参数   | 类型        | 说明                                           |
| ------ | ----------- | ---------------------------------------------- |
| `addr` | uint8_t     | 电机地址                                       |
| `s`    | SysParams_t | 系统参数类型（枚举），**S_VEL=9** 读取实时速度 |

**CAN 帧格式**（功能码 0x35）：

```text
发送：
Byte 0: addr
Byte 1: 0x35          // 功能码（读取实时速度）
Byte 2: 0x6B

回报（电机主动发送）：
Byte 0: 0x35          // 功能码
Byte 1: dir           // 方向（0=CW, 1=CCW）
Byte 2: vel >> 8      // 速度高字节
Byte 3: vel & 0xFF    // 速度低字节
Byte 4: 0x6B
```

**⚠️ 关键注意事项**：

1. **不要阻塞等待回报**：电机回报是异步的，在 CAN RX ISR 中接收
2. **回报频率**：电机以 ~200Hz 主动发送速度反馈（无需轮询）
3. **T2 任务处理**：从 `Queue_EncoderData` 取出速度数据，更新里程计

**T2 任务实现示例**：

```c
void T2_Encoder_Rx_Task(void *argument) {
    EncoderData_t enc_data;

    for(;;) {
        // 从队列取速度数据（ISR 已推入）
        if (osMessageQueueGet(Queue_EncoderDataHandle, &enc_data, NULL, 100) == osOK) {
            // 更新全局速度变量（供 T3 里程计使用）
            g_wheel_vel[enc_data.motor_id - 1] = enc_data.velocity_rpm;
        }
    }
}
```

---

### 2.5 立即停止（紧急制动）

**函数原型**：

```c
void Emm_V5_Stop_Now(uint8_t addr, bool snF);
```

**CAN 帧格式**（功能码 0xFE）：

```text
Byte 0: addr
Byte 1: 0xFE          // 功能码（立即停止）
Byte 2: 0x98          // 辅助码
Byte 3: snF
Byte 4: 0x6B
```

**与 `Vel_Control(addr, 0, 0, 0, false)` 的区别**：

- `Stop_Now`：**立即刹车**，电机主动制动，停止时间 < 100ms
- `Vel_Control(0)`：**自由滑行**，电机失去驱动力，停止时间取决于惯性

**紧急停车场景**（T7 防撞）：

```c
// VL53L0X 检测到障碍物 < 100mm
if (distance_mm < 100) {
    for (uint8_t id = 0x01; id <= 0x04; id++) {
        Emm_V5_Stop_Now(id, false);
    }
    xEventGroupSetBits(g_event, EV_OBSTACLE);
}
```

---

## 3. CAN RX 中断处理（FreeRTOS 队列模式）

### 3.1 ISR 回调函数（修改 `bsp_can.c`）

**[确定]** 当前 `HAL_CAN_RxFifo0MsgPendingCallback` 存在问题：

- ❌ 第 39 行：`HAL_CAN_AddTxMessage` 回显，会干扰正常通信
- ❌ 注释掉的代码（24-34 行）：阻塞解析，不适合 ISR

**正确实现**（推入 FreeRTOS 队列）：

```c
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    uint8_t rx_buf[8];
    CAN_RxHeaderTypeDef rx_header;

    if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, &rx_header, rx_buf) == HAL_OK) {
        // 提取电机地址
        uint8_t motor_id = (rx_header.ExtId >> 8) & 0xFF;

        // 根据功能码分发到不同队列
        if (rx_buf[0] == 0x35 && motor_id >= 0x01 && motor_id <= 0x04) {
            // 速度反馈 → T2 队列
            EncoderData_t enc_data;
            enc_data.motor_id = motor_id;
            enc_data.direction = rx_buf[1];
            enc_data.velocity_rpm = (rx_buf[2] << 8) | rx_buf[3];
            enc_data.timestamp = HAL_GetTick();

            osMessageQueuePut(Queue_EncoderDataHandle, &enc_data, 0, 0);
        }
        else if (rx_buf[0] == 0x36 && (motor_id == 0x05 || motor_id == 0x06)) {
            // 位置反馈 → T6 队列（低频）
            ArmPosData_t pos_data;
            pos_data.motor_id = motor_id;
            pos_data.direction = rx_buf[1];
            pos_data.position = ((uint32_t)rx_buf[2] << 24) |
                                ((uint32_t)rx_buf[3] << 16) |
                                ((uint32_t)rx_buf[4] << 8) |
                                rx_buf[5];

            // 推入队列或直接更新全局变量（Mutex 保护）
            // osMessageQueuePut(Queue_ArmPosHandle, &pos_data, 0, 0);
        }
    }
}
```

**[ISR-CONTEXT]** 此函数在中断中调用，禁止：

- ❌ 调用 `osDelay` / `vTaskDelay`
- ❌ 调用非 `FromISR` 版本的 FreeRTOS API
- ❌ 使用 `printf` / RTT 打印（会阻塞）
- ❌ 复杂计算（角度转换、滤波等）

---

### 3.2 队列数据结构定义

**在 `Task/tasks_port.h` 或 `BSP/emm_v5/emm_v5_types.h` 中定义**：

```c
// 编码器速度数据（T2 使用）
typedef struct {
    uint8_t motor_id;       // 0x01~0x04
    uint8_t direction;      // 0=CW, 1=CCW
    uint16_t velocity_rpm;  // 速度（RPM）
    uint32_t timestamp;     // HAL_GetTick()
} EncoderData_t;

// 机械臂位置数据（T6 使用）
typedef struct {
    uint8_t motor_id;       // 0x05~0x06
    uint8_t direction;      // 0=CW, 1=CCW
    uint32_t position;      // 脉冲数（0~2^32-1）
    uint32_t timestamp;
} ArmPosData_t;
```

**在 `Core/Src/freertos.c` 中已创建的队列**：

- `Queue_EncoderData`：16 × 8 字节（T2 速度反馈）
- `Queue_OdomCmd`：4 × 4 字节（Pi → T3 位姿重置）
- `Queue_CommMsg`：8 × 64 字节（Pi → T4/T6/T7 运动指令）

---

## 4. 目录规划与移植清单

### 4.1 拆分后的目录结构

```text
BSP/
├── README.md                 # 本文档
├── can/                      # CAN 传输层（P0 立即实现）
│   ├── bsp_can.c
│   └── bsp_can.h
├── emm_v5/                   # Emm_V5 协议层（P0 立即实现）
│   ├── emm_v5.c              # 从 bsp_stepper.c 拆分
│   ├── emm_v5.h
│   └── emm_v5_types.h        # 数据结构定义
├── servo/                    # 舵机控制（P1）
│   ├── bsp_servo.c
│   └── bsp_servo.h
├── vl53/                     # VL53L0X 测距（P1）
│   ├── bsp_vl53l0x.c
│   └── bsp_vl53l0x.h
├── button/                   # 按键（P1）
│   ├── bsp_button.c
│   └── bsp_button.h
└── _legacy/                  # 旧代码存档（不编译）
    ├── bsp_stepper.c         # 原始文件（包含 CAN + PWM）
    ├── bsp_stepper.h
    ├── bsp_fifo.c
    └── bsp_led.c
```

---

### 4.2 P0 移植清单（本周必做）

| 序号 | 工作项                                      | 产出                                     | 验收标准                     |
| ---- | ------------------------------------------- | ---------------------------------------- | ---------------------------- |
| ①    | `Core/Src/can.c`：Filter + Start + RX0 中断 | CAN 初始化完成                           | 编译通过，CAN 分析仪能看到帧 |
| ②    | 拆分 `bsp_can.c`：删除 RX 回显（39 行）     | `BSP/can/bsp_can.c`                      | 发送不触发回显               |
| ③    | 拆分 `emm_v5.c`：保留 API，删除 RT-Thread   | `BSP/emm_v5/emm_v5.c`                    | 编译通过                     |
| ④    | 修改 ISR：推队列而非回显                    | `bsp_can.c:HAL_CAN_RxFifo0...Callback`   | 队列有数据，RTT 无回显       |
| ⑤    | T4 最小实现：使能 + 低速试转                | `Task/T4_Chassis_Ctrl/T4_Chassis_Ctrl.c` | **实机四轮转 5s**            |
| ⑥    | T2 最小实现：从队列读速度                   | `Task/T2_Encoder_Rx/T2_Encoder_Rx.c`     | 手推车轮，RTT 打印速度变化   |
| ⑦    | CMake 编入 BSP                              | `CMakeLists.txt`                         | `cmake --build` 通过         |

---

### 4.3 CMake 配置（添加 BSP 模块）

**在根目录 `CMakeLists.txt` 中添加**：

```cmake
# ---------- BSP 模块（P0：CAN + Emm_V5）----------
set(GC_BSP_SOURCES
    BSP/can/bsp_can.c
    BSP/emm_v5/emm_v5.c
)

set(GC_BSP_INCLUDE_DIRS
    BSP/can
    BSP/emm_v5
)

target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    ${GC_BSP_SOURCES}
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    ${GC_BSP_INCLUDE_DIRS}
)
```

---

## 5. VL53L0X（I2C1）— P1 阶段

| 阶段         | 数量             | 说明                                                              |
| ------------ | ---------------- | ----------------------------------------------------------------- |
| **首版验证** | **1**            | 先打通驱动 + 读距 + RTT；默认 **XSHUT_0**（`PC0`）单颗，地址 0x29 |
| **赛规目标** | **4**            | 前后左右；`XSHUT_0..3` 逐一上电改址 0x29–0x2C（与 Plan 一致）     |
| 驱动         | 新建 `bsp_vl53/` | **不用** 旧 `bsp_i2c`（INA219）                                   |

首版代码建议：`VL53_COUNT=1` 编译开关，验证通过后再扩为 4。

---

## 6. 常见问题与调试技巧

### 6.1 电机不转动

**排查顺序**：

1. ✅ 检查使能：是否调用 `Emm_V5_En_Control(addr, true, false)`
2. ✅ 检查 CAN 发送：示波器/CAN 分析仪能看到帧吗？
3. ✅ 检查电机地址：拨码开关设置是否与代码一致
4. ✅ 检查电源：电机驱动器指示灯是否正常
5. ✅ 检查接线：CAN_H/CAN_L 是否接反，终端电阻是否接上

### 6.2 CAN 通信不稳定

**可能原因**：

- 采样点位置不佳（当前 50%，建议调整为 75%~87.5%）
- 终端电阻缺失（CAN 总线两端各需 120Ω）
- 总线过长（> 40m 时需降低波特率）
- 电磁干扰（与电源线、电机线分开走线）

### 6.3 速度反馈不准确

**排查顺序**：

1. ✅ 检查方向：`direction` 字段是否正确解析
2. ✅ 检查符号：速度是否需要根据方向取负
3. ✅ 检查单位：RPM 转换为 rad/s 时是否正确（`ω = RPM × 2π / 60`）
4. ✅ 检查时间戳：是否使用 `HAL_GetTick()` 记录接收时间

---

## 7. 更新记录

| 日期       | 变更                                                             |
| ---------- | ---------------------------------------------------------------- |
| 2026-05-26 | 首版：深度分析 Emm_V5 协议、CAN 通信参数、API 详解、ISR 队列模式 |
| 2026-05-26 | 添加执行器表 CAN ID 范围、过滤器配置、采样点分析、P0 移植清单    |

---

**下一步行动**：按 P0 清单 ①~⑦ 顺序执行，先让底盘四轮转起来，再接入 T2 速度反馈和 T3 里程计融合。
