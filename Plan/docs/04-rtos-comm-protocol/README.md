# 04 · 上下位机通信协议 与 系统调度

> 目标：在 Pi（感知/决策）与 STM32+FreeRTOS（控制/执行）之间建立 **可靠、低延迟、易调试** 的双向协议。
> 物理层：USB-CDC（首选）/ UART · 链路层：自定义二进制帧 · 应用层：3 类命令

---

## 4.1 物理层选型

| 选项 | 速率 | 延迟 | 推荐度 |
| --- | --- | --- | --- |
| **USB-CDC**（STM32 USB FS）| 12 Mbps 实测 ~ 1 Mbps | < 1 ms | ★★★★★ |
| UART (DMA + IDLE) 921600 | 921600 bps | 1–2 ms | ★★★★ |
| SPI（Pi master） | 数 Mbps | < 0.5 ms | ★★ 复杂 |
| Wi-Fi UDP | 不稳定 | 5–50 ms | ❌ 比赛禁用无线一致 |

**最终方案**：USB-CDC（Pi 端 `/dev/ttyACM0`），UART 921600 作冷备。

---

## 4.2 帧协议（Cobs / 自定义二进制）

### 4.2.1 帧格式（单条命令/事件 ≤ 64 字节）

```
+------+------+------+--------+------+----------+------+------+
| 0xAA | 0x55 | LEN  |  CMD   | SEQ  |  PAYLOAD |  CRC16        |
+------+------+------+--------+------+----------+------+------+
  1B    1B     1B      1B      1B    LEN-3 B       2B
```

| 字段 | 长度 | 说明 |
| --- | --- | --- |
| Sync | 2 B | 固定 `0xAA 0x55` 帧头 |
| LEN | 1 B | CMD + SEQ + PAYLOAD + CRC 总长 |
| CMD | 1 B | 命令字（见 9.3） |
| SEQ | 1 B | 序号 (0–255 循环)，对应回包 |
| PAYLOAD | 0–55 B | 命令参数（小端，IEEE 754 float） |
| CRC16 | 2 B | CRC-16/CCITT, poly 0x1021, init 0xFFFF |

> 帧头被随机数据撞上的概率 ≈ 1/65536 + CRC，足够鲁棒。
> 不用 COBS 是因为我们的 payload 几乎不会包含 0xAA 0x55 双字节序列（已用 CRC 兜底）。

### 4.2.2 解析状态机（STM32 端）

```
S_HUNT_AA → S_HUNT_55 → S_LEN → S_CMD → S_SEQ → S_PAYLOAD → S_CRC1 → S_CRC2 → S_DELIVER
```

任意阶段超时（5 帧时间）/CRC 错误 → 复位到 S_HUNT_AA，丢弃当前帧。

### 4.2.3 ACK 与重传

- 每条 **命令** (CMD ∈ 0x10–0x4F) 必须由对端返回 ACK (CMD = 原 CMD | 0x80)；
- 200 ms 未收到 ACK → 重传 1 次；2 次失败 → 上报上层；
- **事件** (CMD ∈ 0x60–0x7F) 单向，不需 ACK（但内部维护丢包统计）。

---

## 4.3 命令字定义表

### 4.3.1 Pi → STM32（命令）

| CMD | 名称 | Payload | 说明 |
| --- | --- | --- | --- |
| 0x10 | `SYS_PING` | (空) | 联通测试，回 PONG (0x90) |
| 0x11 | `SYS_RESET_POSE` | float X, Y, theta | 重置里程计位姿（启停区 PnP 复位） |
| 0x12 | `SYS_GET_STATUS` | (空) | 获取 STATUS 回包 |
| 0x20 | `MOV_CRUISE_TO` | float X, Y, theta_target, v_max | 巡航到目标点 |
| 0x21 | `MOV_VEL` | float vx, vy, omega | 直接速度模式（IBVS 用） |
| 0x22 | `MOV_STOP` | (空) | 立即停（带减速曲线） |
| 0x23 | `MOV_ESTOP` | (空) | 紧急停（无减速） |
| 0x24 | `MOV_SERVO_ERR` | float du, dv, Z, lambda | 像素误差 → 内部转换为 vx,vy |
| 0x30 | `ARM_GOTO` | float x, y, z, yaw | 末端到指定位姿（车体系） |
| 0x31 | `ARM_GRASP` | float x, y, z, t_g_ms | 提前量抓取（t_g 是绝对时间戳） |
| 0x32 | `ARM_PLACE` | float x, y, z_target | 力位混合下放 |
| 0x33 | `ARM_OPEN` / `0x34 ARM_CLOSE` | (空) | 手爪开/合 |
| 0x40 | `DISP_TASKCODE` | char[12] | OLED 显示任务码 |
| 0x41 | `DISP_STATS` | uint8 picked, placed | OLED 显示统计 |

### 4.3.2 STM32 → Pi（事件 + ACK）

| CMD | 名称 | Payload | 说明 |
| --- | --- | --- | --- |
| 0x60 | `EVT_POSE` | float X, Y, theta, vx, vy | 50 Hz 推送位姿 |
| 0x61 | `EVT_ARM_DONE` | uint8 ok | 抓/放完成 |
| 0x62 | `EVT_FAULT` | uint8 fault_code | 故障上报（slip/timeout/...） |
| 0x63 | `EVT_BATCH_DONE` | uint8 batch_id | 一批 3 物料完成 |
| 0x90 | `ACK_PING` | uint16 fw_version | PING 回包 |
| 0x9X | `ACK_*` | uint8 status | 0=OK, 非0=错误码 |

### 4.3.3 故障码（fault_code）

```
0x01 ENCODER_TIMEOUT        编码器/CAN 超时
0x02 IMU_TIMEOUT            HWT101 数据丢失
0x03 SLIP_PERSISTENT        持续打滑（odom_fusion 上报）
0x04 ARM_OBSTRUCT           升降/偏摆电机堵转
0x05 GRIPPER_EMPTY          手爪闭合后未夹到物
0x10 PLAN_NO_PATH           规划失败
0x11 SERVO_TIMEOUT          IBVS 收敛超时
0x20 BATTERY_LOW            电池欠压
0xFF UNKNOWN
```

---

## 4.4 任务流程（顶层状态机，由 Pi 主导）

```mermaid
stateDiagram-v2
    [*] --> BOOT
    BOOT --> SELFTEST: SYS_PING / GET_STATUS
    SELFTEST --> READY: 全模块 OK
    READY --> READ_QR: 比赛开始
    READ_QR --> CRUISE_TO_DEPOT: 任务码已得
    CRUISE_TO_DEPOT --> GRASP_LOOP: 到达原料区
    GRASP_LOOP --> PLACE_LOOP_RAW: 第一批 3 物料抓完
    PLACE_LOOP_RAW --> CRUISE_TO_RAW2: 粗加工区放完
    CRUISE_TO_RAW2 --> GRASP_FROM_RAW: 回原料区前先把粗加工取回上车
    GRASP_FROM_RAW --> PLACE_LOOP_BUF: 暂存区放完(批1)
    PLACE_LOOP_BUF --> READ_QR2: 第一批结束
    READ_QR2 --> SECOND_BATCH: 处理第二批
    SECOND_BATCH --> RETURN_HOME: 6 物料全部完成
    RETURN_HOME --> [*]: 显示统计回启停区
```

> 注：上述状态机简化了"原料区→粗加工区→暂存区"的具体子流程，实操时按赛规走"先粗加工→再暂存"。

---

## 4.5 Pi 端线程划分

| 线程 | 频率 | 任务 |
| --- | --- | --- |
| `T_Vision` | 30 Hz | 拍照 + 圆环/物料/二维码检测 |
| `T_Plan` | 10 Hz | A* / 状态机推进 / 任务码解析 |
| `T_Comm` | 事件 | 串口收发 + 帧解析 |
| `T_Logger` | 1 Hz | 实时日志、CSV 录制 |

Python 实现建议：用 `asyncio` 或 `threading`+`queue.Queue` 在 Pi 上跑，Vision 用独立进程（multiprocessing）避免 GIL。

---

## 4.6 STM32 端任务调度（融合 04 文档基础上的更新）

| Task | Prio | Hz | 关注 |
| --- | --- | --- | --- |
| T1 IMU_Rx | 5 | 100 | 沿用 |
| T2 Encoder_Rx | 5 | 100 | 沿用 |
| T3 Odometry | 4 | 100 | 沿用，结果 50 Hz 推送给 Pi (`EVT_POSE`) |
| T4 Chassis_Ctrl | 3 | 100 | 沿用 |
| **T5 Comm** | **5** | 事件 | USB-CDC，最高优先级解析 |
| T6 Arm_Ctrl | 3 | 50 | 升降/偏摆 PID + 电流环 |
| T7 Path_Exec | 2 | 50 | 接收 `MOV_CRUISE_TO`，跑 Pure-Pursuit |
| T8 Display | 1 | 5 | OLED 刷新 |
| T9 Watchdog | 6 | 1 | 心跳监控 |

> T5 提到 prio=5（与 T1/T2 同级），目的是 **任何时候都能立即接收 Pi 的紧急命令**（如 ESTOP）。

---

## 4.7 故障应对策略矩阵

| 故障 | Pi 行为 | STM32 行为 |
| --- | --- | --- |
| Pi 崩溃 / USB 掉线 | — | 200 ms 无心跳 → 自动 STOP，回到上一个安全位置 |
| STM32 死机 | 串口超时 → 报错 | 看门狗复位，重新 boot |
| 视觉短期丢失 | 切回里程计盲走 | 维持当前指令直到新指令 |
| IBVS 不收敛 | 退出 servo，重发 cruise | 接收新指令立即切换 |
| 升降柱堵转 | 报错 + 跳过此放置 | 立刻停 + EVT_FAULT 0x04 |
| 电池欠压 | 缓速回启停区 | 电压 < 阈值 → 限速 50% |

---

## 4.8 协议示例（hex stream）

### 4.8.1 巡航命令

Pi 发：`MOV_CRUISE_TO X=1.20m, Y=0.30m, theta=0, v_max=0.5 m/s`

```
AA 55 12 20 03  9A 99 99 3F  9A 99 99 3E  00 00 00 00  00 00 00 3F  XX XX
                ^cmd ^seq    ^X(float)    ^Y           ^theta        ^v   ^crc
```
- LEN = 0x12 = 18（cmd1+seq1+payload16+crc2）
- payload 16 B = 4 个 float

STM32 ACK：

```
AA 55 04 A0 03 00  XX XX
       ^len ^cmd|0x80 ^seq ^status=0  ^crc
```

### 4.8.2 位姿事件（50 Hz 推送）

```
AA 55 16 60 SS  X(4) Y(4) theta(4) vx(4) vy(4)  CRC(2)
```
带宽：~ 22 B × 50 Hz = 1.1 KB/s，远低于 USB-CDC 上限。

---

## 4.9 调试与可视化

### 4.9.1 日志层级

| 等级 | STM32 串口 (调试 USART2) | Pi 日志 |
| --- | --- | --- |
| ERROR | 故障码 + 时间戳 | 红色 + 文件位置 |
| WARN | 重试 / 超时 | 黄色 |
| INFO | 状态切换 | 普通 |
| DEBUG | 单帧解析 | 仅在 `DEBUG=1` 时输出 |

### 4.9.2 上位机调试 GUI（建议）

写一个 PyQt 调试界面：
- 实时绘 \((X,Y)\) 轨迹（场地 2400×2400 mm 网格）；
- 实时显示 \(\theta_{fused}\)、4 轮速度、slip_flag；
- 摄像头预览 + 圆环/物料检测可视化；
- 一键发送测试命令（pose reset / cruise / grasp）；
- 录制 + 回放协议帧（CSV 或二进制 dump）。

> 比赛允许笔电"通讯"，这正好给我们一个赛中调试通道（赛季结束保留）。

---

## 4.10 时间同步与节拍

Pi 与 STM32 不需严格时钟同步，但需要 **时间差校正**：

```
Pi: t_pi 发出 PING(seq=N) → STM32 收到时打时间戳 t_stm 回 PONG(t_stm)
Pi: t_pi' 收回 → 链路单程 ≈ (t_pi' - t_pi)/2
Pi: clock_offset = t_stm - (t_pi + (t_pi' - t_pi)/2)
```

此后 Pi 发 `ARM_GRASP` 时携带的 `t_g_ms` 用 `t_pi_now + delta - clock_offset` 转换到 STM32 时基。
**精度 ~ 5–10 ms** 已足够本任务。

---

## 4.11 安全与电源

- 主板电源：电池直供 + 滤波；
- Pi 电源：DC-DC 5V 3A 独立（不与 STM32 共线，避免步进噪声）；
- 紧急停按钮：硬件直接切断电机使能，不通过软件；
- 比赛过程中**电池电压持续监控** + OLED 显示，低于阈值不接新任务。

---

## 4.12 验收测试

- [ ] 1 万帧连续协议交互，CRC 错误率 < 0.01%
- [ ] 50 Hz 位姿推送 24 小时无丢帧
- [ ] PING 平均延迟 < 2 ms（USB-CDC）
- [ ] 拔掉 USB 后 STM32 在 200 ms 内自动 STOP
- [ ] 模拟 STM32 死机 → Pi 自动重连后继续比赛流程
- [ ] 全流程联调：从 BOOT → 12 物料完成 → 回启停区，3 次连续 0 故障

---

## 4.13 团队协作约定

- **协议变更必须同步双方代码** + 修改本文档版本号；
- 头文件 `proto.h`（C 端）与 `proto.py`（Python 端）由同一份 yaml 自动生成，避免手动同步漂移；
- 所有 commit 必须带"模块标签"：`[proto] add ARM_PLACE z_force payload`；
- 发布前 **跑一次 fuzz test**（随机字节流喂给 STM32 解析器，检查能否回到 HUNT 状态）。

---

至此 5 篇国特攻关文档全部完成。返回主索引：[`../../README.md`](../../README.md)
