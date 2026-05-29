# ZDT X42S 闭环步进电机 — 通讯命令完整参考手册

> 固件版本：V1.0.4（2026-04-01）  
> 适用型号：ZDT X42S / Y42  
> 本文档基于《ZDT_X42S第二代闭环步进电机用户手册V1_0_4》提取整理

---

## 目录

1. [通讯协议基础](#1-通讯协议基础)
2. [命令总索引表](#2-命令总索引表)
3. [触发动作命令](#3-触发动作命令)
4. [运动控制命令](#4-运动控制命令)
5. [回零命令](#5-回零命令)
6. [读取系统参数命令](#6-读取系统参数命令)
7. [读写驱动参数命令](#7-读写驱动参数命令)
8. [STM32 实用 API 代码示例](#8-stm32-实用-api-代码示例)

---

## 1. 通讯协议基础

### 1.1 两种固件说明

| 固件 | 标识 | 特性 |
|------|------|------|
| **Emm 固件** | 命令后缀 (E) | 无力矩模式；速度/位置命令格式简洁；加速度用档位（0-255） |
| **X 固件** | 命令后缀 (X) | 有力矩模式；速度/位置命令格式精细；加速度用 RPM/S |
| **通用** | 无后缀或 (X42S/Y42) | 两种固件均适用 |

> ⚠️ 本项目使用 **Emm 固件**（默认出厂），下文中 Emm 相关命令为主要参考。

### 1.2 串口/CAN 帧格式

#### 串口 TTL/RS485 帧结构

```
发送帧：[Addr] [Code] [Data...] [0x6B]
返回帧：[Addr] [Code] [返回值] [0x6B]
```

- **Addr**：电机地址，出厂默认 `0x01`，范围 `0x01~0xFF`，`0x00` = 广播地址
- **Code**：功能码
- **0x6B**：默认校验字节（也可改为 XOR/CRC8/Modbus-RTU）

#### CAN 总线扩展帧格式

```
扩展帧 ID = (Addr << 8) | Packet
数据内容  = [Code] [Data...] [0x6B]
```

- 数据 ≤ 8 字节时，`Packet = 0`，一帧发完
- 数据 > 8 字节时，**分包发送**，`Packet` 从 0 递增，每包首字节重复功能码

**CAN 拆包示例**（Emm 位置命令 `01 FD 01 0F A0 00 00 01 FA 00 00 00 6B`）：

```
第1条: ID=0x0100, 数据: FD 01 0F A0 00 00 01 FA
第2条: ID=0x0101, 数据: FD 00 00 00 6B
```

#### 返回码含义

| 返回值 | 含义 |
|--------|------|
| `0x02` | 命令正确，已接收 |
| `0x12` | 触发回零时当前就在零点，电机不动 |
| `0x9F` | 动作执行完成（主动推送）：位置到达 / 回零完成 / 力矩夹紧 |
| `0xE2` | 命令参数错误（超范围 / 低压 / 堵转 / 过流过热） |
| `0xEE` | 命令格式错误 |

### 1.3 同步标志说明

所有运动命令都带有**同步标志**字节：

| 值 | 含义 |
|----|------|
| `0x00` | 立即执行 |
| `0x01` | 先缓存，等待收到 `0xFF 66 6B` 广播后再同步执行 |

### 1.4 Emm 固件加速度计算公式

```
加速度档位 acc：范围 0x00~0xFF（0~255）
acc=0：直接启动，不做加减速
acc≠0：每隔 (256 - acc) × 50μs 增加/减少 1 RPM

例：acc=100，每隔 (256-100)×50μs = 7800μs 增加1RPM
规律：acc越大 → 加速越快；acc越小 → 加速越慢
推荐值：低速精准 acc=10~30，正常运行 acc=50~100，快速响应 acc=150~200
```

---

## 2. 命令总索引表

| 功能码 | 功能说明 | 固件 | 关键参数 |
|--------|----------|------|----------|
| `0x06` | 触发编码器校准 | 通用 | 无 |
| `0x08` | 重启电机 | 通用 | 无 |
| `0x0A` | 将当前位置清零 | 通用 | 无 |
| `0x0E` | 解除堵转/过热/过流保护 | 通用 | 无 |
| `0x0F` | 恢复出厂设置 | 通用 | 无 |
| `0x11` | 定时返回信息 | X42S | 信息功能码 + 定时ms |
| `0x13` | 读取过热过流保护阈值 | X42S | — |
| `0x15` | 广播读取 ID 地址 | X42S | 广播地址0x00 |
| `0x16` | 读取心跳保护时间 | X42S | — |
| `0x1A` | 读取选项参数状态 | X42S | — |
| `0x1F` | 读取固件/硬件版本 | 通用 | — |
| `0x20` | 读取相电阻和相电感 | 通用 | — |
| `0x21` | 读取 PID 参数 | 通用 | X/Emm格式不同 |
| `0x22` | 读取回零参数 | 通用 | — |
| `0x23` | 读取积分限幅/刚性系数 | X42S | — |
| `0x24` | 读取总线电压 | 通用 | mV |
| `0x26` | 读取总线电流 | X42S | mA |
| `0x27` | 读取相电流 | 通用 | mA |
| `0x31` | 读取线性化编码器值 | 通用 | 0~65535 |
| `0x32` | 读取输入脉冲数 | 通用 | 符号+脉冲数 |
| `0x33` | 读取电机目标位置 | 通用 | 符号+位置 |
| `0x34` | 读取实时设定的目标位置 | 通用 | 符号+位置 |
| `0x35` | **读取电机实时转速** | 通用 | 符号+RPM ⭐ |
| `0x36` | **读取电机实时位置** | 通用 | 符号+位置 ⭐ |
| `0x37` | 读取电机位置误差 | 通用 | 符号+误差 |
| `0x38` | 读取电池电压 | Y42 | mV |
| `0x39` | 读取驱动温度 | X42S | ℃ |
| `0x3A` | **读取电机状态标志** | 通用 | 8bit标志 ⭐ |
| `0x3B` | **读取回零状态标志** | 通用 | 8bit标志 ⭐ |
| `0x3C` | 读取回零+电机状态（合并） | X42S | 2字节 |
| `0x3D` | 读取引脚IO电平状态 | X42S | — |
| `0x3F` | 读取碰撞回零返回角度 | X42S | — |
| `0x41` | 读取位置到达窗口 | X42S | — |
| `0x44` | 修改开环模式工作电流 | 通用 | 0~5000mA |
| `0x45` | 修改闭环模式最大电流 | 通用 | 0~5000mA |
| `0x46` | 修改开环/闭环控制模式 | 通用 | — |
| `0x4A` | 修改 PID 参数 | 通用 | X/Emm格式不同 |
| `0x4B` | 修改积分限幅/刚性系数 | X42S | — |
| `0x4C` | 修改回零参数 | 通用 | — |
| `0x4F` | 修改速度/位置缩小10倍 | 通用 | X/Emm含义不同 |
| `0x50` | 修改掉电标志 | 通用 | — |
| `0x5C` | 修改碰撞回零返回角度 | X42S | — |
| `0x68` | 修改心跳保护时间 | X42S | ms |
| `0x84` | 修改细分值 | 通用 | 1~256 |
| `0x93` | 设置单圈回零零点位置 | 通用 | 是否存储 |
| `0x9A` | **触发回零** | 通用 | 模式0~5 ⭐ |
| `0x9C` | 强制中断回零 | 通用 | — |
| `0xAA` | **多电机命令** | X42S | 广播 ⭐ |
| `0xAE` | 修改电机ID/地址 | 通用 | 1~255 |
| `0xD0` | 修改锁定按键功能 | 通用 | — |
| `0xD1` | 修改位置到达窗口 | X42S | 0.1°精度 |
| `0xD3` | 修改过热过流保护阈值 | X42S | — |
| `0xD4` | 修改电机运动正方向 | 通用 | CW/CCW |
| `0xD5` | 修改固件类型 | 通用 | X/Emm |
| `0xD6` | 修改锁定修改参数等级 | X42S | — |
| `0xD7` | 修改电机类型 | 通用 | 0.9°/1.8° |
| `0xD9` | 修改DMX512协议参数 | X42S | — |
| `0xF1` | 快速位置参数预设 | Emm/X | 速度/加速度预设 |
| `0xF3` | **电机使能控制** | 通用 | 使能/释放 ⭐ |
| `0xF5` | 力矩模式控制 | X | — |
| `0xF6` | **速度模式控制** | 通用 | X/Emm格式不同 ⭐ |
| `0xFB` | 直通限速位置模式 | X | — |
| `0xFC` | 快速位置执行 | Emm/X | 脉冲数/角度 |
| `0xFD` | **位置模式控制** | 通用 | X/Emm格式不同 ⭐ |
| `0xFE` | **立即停止** | 通用 | ⭐ |
| `0xFF` | **触发多机同步运动** | 通用 | 广播 ⭐ |

---

## 3. 触发动作命令

### 3.1 触发编码器校准（0x06）

```
发送: Addr 06 45 6B
返回: Addr 06 02 6B  (成功)
```

- 电机缓慢正转一圈再反转一圈，进行线性化校准
- 不校准会有 ±0.75°~±1.5° 误差
- 开环模式下返回 `E2`

### 3.2 重启电机（0x08）

```
发送: Addr 08 97 6B
返回: Addr 08 02 6B
```

### 3.3 将当前位置清零（0x0A）

```
发送: Addr 0A 6D 6B
返回: Addr 0A 02 6B
```

- 常用于确定运动坐标原点

### 3.4 解除堵转/过热/过流保护（0x0E）

```
发送: Addr 0E 52 6B
返回: Addr 0E 02 6B
```

### 3.5 恢复出厂设置（0x0F）

```
发送: Addr 0F 5F 6B
返回: Addr 0F 02 6B
```

- 执行后需断电重启，再重新校准编码器

---

## 4. 运动控制命令

### 4.0 「En」的两种含义（手册 §1.10 + §5.3.2）

| 概念 | 配置 | 作用 |
|------|------|------|
| **小屏 En 菜单** | L / H / **Hold(默认)** | 仅配置 **脉冲口 En 引脚** 有效电平 |
| **CAN `En_Control`** | 功能码 **0xF3** | 通讯 **锁轴/松轴**（与菜单独立） |

**En 菜单**（`P_Pul=PUL_ENA` 时有效）：

| 选项 | 含义 |
|------|------|
| **L** | 低电平有效：En 脚 **低**=使能，**高**=失能 |
| **H** | 高电平有效：En 脚 **高**=使能，**低**=失能 |
| **Hold** | 引脚电平 **不再门控** 电机（默认） |

本工程 **纯 CAN 控车**：脉冲 En 常不接，菜单保持 **Hold**；运动前仍须发 **0xF3** 使能。  
读 `S_FLAG(0x3A)` 的 **Ens_TF**（bit0）可核对 CAN 使能状态。

---

### 4.1 电机使能控制（0xF3）★必须先执行

```
发送: Addr F3 AB [使能] [同步] 6B
使能: 01=使能(锁轴)  00=不使能(松轴，可手动转动)
同步: 00=立即执行  01=缓存等待同步

示例-使能:  01 F3 AB 01 00 6B → 返回 01 F3 02 6B
示例-不使能: 01 F3 AB 00 00 6B → 返回 01 F3 02 6B
```

> ⚠️ 上电后必须先发使能命令，否则电机无法运动

---

### 4.2 速度模式控制—Emm 固件（0xF6）★最常用

```
发送: Addr F6 [方向] [速度H] [速度L] [加速度] [同步] 6B
      (7字节)

方向: 00=CW顺时针  01=CCW逆时针
速度: 0x0000~0x0BB8 (0~3000 RPM)
加速度: 0x00~0xFF 档位（0=直接启动，越大越快）
同步: 00=立即执行

示例: 速度1500RPM，加速度10档，CCW方向立即运行
      01 F6 01 05 DC 0A 00 6B
      → 返回 01 F6 02 6B
```

**停止**（速度设为0）：

```
01 F6 00 00 00 00 00 6B  → 以加速度0（直接）停止
01 F6 00 00 00 0A 00 6B  → 以加速度10档减速停止（推荐）
```

---

### 4.3 位置模式控制—Emm 固件（0xFD）★最常用

```
发送: Addr FD [方向] [速度H][速度L] [加速度] [脉冲3][脉冲2][脉冲1][脉冲0] [模式] [同步] 6B
      (13字节)

方向:   00=CW  01=CCW
速度:   0x0000~0x0BB8 (0~3000 RPM)
加速度: 0x00~0xFF 档位
脉冲数: uint32_t，16细分下3200脉冲=1圈360°
运动模式:
  00 = 相对运动（相对上一目标位置）
  01 = 绝对运动（相对坐标零点）
  02 = 相对运动（相对当前实时位置）
同步:   00=立即执行  01=缓存

示例: CCW方向，1500RPM，加速度0，相对运动3200脉冲(1圈)，立即执行
      01 FD 01 05 DC 00 00 00 0C 80 00 00 6B
      → 运行中返回 01 FD 02 6B
      → 到位后主动推送 01 FD 9F 6B
```

**位置与脉冲数关系（Emm，16细分，1.8°电机）**：

```
1圈360° = 3200脉冲
脉冲数 = 角度 / 360 × 3200
例：转90° = 3200 × 90/360 = 800脉冲 = 0x00000320
例：转10圈 = 32000脉冲 = 0x00007D00
```

---

### 4.4 快速位置模式—Emm 固件（0xF1 + 0xFC）

适合频繁更新位置，减少通讯字节：

**步骤1：预设速度加速度参数（只发一次）**

```
发送: Addr F1 [速度H][速度L] [加速度] [模式] [同步] 6B
      (8字节)

示例: 速度800RPM，加速度100，相对1运动
      01 F1 03 20 64 00 00 6B → 返回 01 F1 02 6B
```

**步骤2：只发脉冲数（反复调用）**

```
发送: Addr FC [脉冲3][脉冲2][脉冲1][脉冲0] 6B
      (7字节，有符号int32_t，正数=CW，负数=CCW)

示例1: 运动3200脉冲(1圈CW)
       01 FC 00 00 0C 80 6B → 返回 01 FC 02 6B
示例2: 运动800脉冲继续
       01 FC 00 00 03 20 6B
```

> 优势：每条指令比标准位置命令少6字节，高频控制效率提升约35%

---

### 4.5 立即停止（0xFE）★紧急制动

```
发送: Addr FE 98 [同步] 6B
同步: 00=立即停止  01=缓存

示例: 01 FE 98 00 6B → 返回 01 FE 02 6B
```

---

### 4.6 多电机广播命令（0xAA）★多轴同步

将多个电机命令打包为一条广播帧，实现**同时发送、同步启动**：

```
发送: 00 AA [长度H][长度L] [命令1] [命令2] ... [命令N] 6B
地址: 00 = 广播地址
功能码: AA

示例：同时控制地址2、3、4三个电机
00 AA 00 22
  02 FD 01 05 DC 08 00 00 7D 00 00 00 6B   ← 电机2：相对-3600°
  03 FD 00 03 E8 0A 00 00 FA 00 01 01 6B   ← 电机3：绝对7200°，到位返回
  04 36 6B                                  ← 电机4：读取实时位置
6B
```

**注意**：
- 只有地址1的电机返回确认收到命令
- 多机命令中的位置模式同步标志决定到位后是否返回9F

---

### 4.7 触发多机同步运动（0xFF）

```
发送: 00 FF 66 6B  (广播地址)
```

所有之前接收了缓存命令（同步标志=01）的电机，同时开始执行：

```c
// 完整多机同步流程示例：
// 1. 分别给4个电机发送缓存命令（同步标志=01）
ZDT_SpeedCmd(1, CCW, 1000, 50, SYNC_CACHE);   // 电机1缓存
ZDT_SpeedCmd(2, CW,  1500, 50, SYNC_CACHE);   // 电机2缓存
ZDT_SpeedCmd(3, CCW,  800, 50, SYNC_CACHE);   // 电机3缓存
ZDT_SpeedCmd(4, CW,  1200, 50, SYNC_CACHE);   // 电机4缓存
// 2. 广播触发，4轴同步启动
ZDT_SyncTrigger();  // 发送 00 FF 66 6B
```

---

## 5. 回零命令

### 5.1 触发回零（0x9A）★常用

```
发送: Addr 9A [模式] [同步] 6B
返回: Addr 9A 02 6B（接受命令）
到位: Addr 9A 9F 6B（回零完成，主动推送）
```

| 模式 | 说明 |
|------|------|
| `0x00` | **单圈就近回零**（推荐，最快）— 在当前圈内就近转到零点 |
| `0x01` | 单圈方向回零 — 按指定方向转到零点 |
| `0x02` | **无限位碰撞回零** — 向指定方向运动直到堵转，以堵转位为零 |
| `0x03` | 限位回零 — 运动到限位开关位置 |
| `0x04` | 回到绝对坐标零点 |
| `0x05` | 回到上次掉电时位置角度 |

```
示例-单圈就近回零:    01 9A 00 00 6B
示例-碰撞回零:        01 9A 02 00 6B → 返回 01 9A 02 6B，到位推送 01 9A 9F 6B
```

### 5.2 设置单圈回零零点（0x93）

```
发送: Addr 93 88 [存储] 6B
存储: 00=不存储  01=存储（掉电不丢失）

示例: 01 93 88 01 6B → 将当前位置设为零点并保存
```

### 5.3 强制中断回零（0x9C）

```
发送: Addr 9C 48 6B → 返回 Addr 9C 02 6B
```

### 5.4 读取回零状态标志（0x3B）

```
发送: Addr 3B 6B
返回: Addr 3B [状态字节] 6B

状态字节（8位）:
  bit0: Enc_Rdy  编码器就绪（1=正常，0=异常）
  bit1: Cal_Rdy  校准表就绪（1=已校准，0=未校准）
  bit2: Org_SF   正在回零（1=回零中）
  bit3: Org_CF   回零失败（1=失败）
  bit4: Otp_TF   过热保护触发（1=触发）
  bit5: Ocp_TF   过流保护触发（1=触发）
```

**回零状态判断逻辑**：

```c
uint8_t status = response[2];
int org_state = status & 0x0C;
// org_state == 0x04 → 正在回零
// org_state == 0x08 → 回零失败
// org_state == 0x00 → 回零成功（或未开始）
bool enc_ok   = status & 0x01;  // 编码器正常
bool cal_ok   = status & 0x02;  // 已校准
bool homing   = status & 0x04;  // 正在回零
bool hom_fail = status & 0x08;  // 回零失败
bool overheat = status & 0x10;  // 过热
bool overcurr = status & 0x20;  // 过流
```

---

## 6. 读取系统参数命令

### 6.1 读取电机实时转速（0x35）★里程计核心

```
发送: Addr 35 6B
返回: Addr 35 [符号] [速度H][速度L] 6B

符号: 00=正转(CW)  01=反转(CCW)
速度: Emm固件单位RPM；X固件单位0.1RPM（需÷10）
```

```c
// Emm 固件解析：
int16_t sign  = rx_buf[2];   // 0=CW, 1=CCW
uint16_t raw  = (rx_buf[3]<<8) | rx_buf[4];
float rpm     = (sign == 0) ? raw : -raw;   // 带符号RPM
float rps     = rpm / 60.0f;
float v_mps   = rps * 2 * M_PI * WHEEL_RADIUS;  // 换算线速度
```

---

### 6.2 读取电机实时位置（0x36）★定位核心

```
发送: Addr 36 6B
返回: Addr 36 [符号] [位置3][位置2][位置1][位置0] 6B

Emm固件: 0~65535 表示一圈 0~360°
         角度值 = (位置值 × 360) / 65536
X固件:   角度值 = 位置值 / 10（单位0.1°）
```

```c
// Emm 固件解析：
int8_t  sign = rx_buf[2];   // 0=正  1=负
uint32_t raw = ((uint32_t)rx_buf[3]<<24) | ((uint32_t)rx_buf[4]<<16)
             | ((uint32_t)rx_buf[5]<<8)  |  rx_buf[6];
// raw 为0~65535内的单圈值（Emm固件）
// 换算为度
float angle_deg = (float)raw * 360.0f / 65536.0f;
if (sign) angle_deg = -angle_deg;
```

---

### 6.3 读取电机位置误差（0x37）

```
发送: Addr 37 6B
返回: Addr 37 [符号] [误差3][误差2][误差1][误差0] 6B

Emm固件: 误差角度 = (误差值 × 360) / 65536
X固件:   误差角度 = 误差值 / 100（单位0.01°）
```

---

### 6.4 读取电机状态标志（0x3A）★故障检测

```
发送: Addr 3A 6B
返回: Addr 3A [状态字节] 6B

状态字节（8位）:
  bit0: Ens_TF  使能状态（1=已使能）
  bit1: Prf_TF  位置到达标志（1=已到达目标位置）
  bit2: Cgi_TF  堵转标志（1=检测到堵转）
  bit3: Cgp_TF  堵转保护触发（1=已触发保护）
  bit4: Esi_LF  左限位输入电平（1=高电平）
  bit5: Esi_RF  右限位输入电平（1=高电平）
  bit7: Oac_TF  掉电标志（1=发生过掉电）
```

```c
uint8_t status = response[2];
bool enabled      = status & 0x01;  // 电机使能中
bool pos_reached  = status & 0x02;  // 到位
bool stall_detect = status & 0x04;  // 堵转中
bool stall_prot   = status & 0x08;  // 堵转保护触发
bool lim_left     = status & 0x10;  // 左限位高电平
bool lim_right    = status & 0x20;  // 右限位高电平
bool power_lost   = status & 0x80;  // 发生过掉电
```

---

### 6.5 读取回零+电机状态合并（0x3C）★推荐用

```
发送: Addr 3C 6B
返回: Addr 3C [回零状态] [电机状态] 6B
```

- 一条命令获取两个状态字节，减少通讯次数

---

### 6.6 读取总线电压（0x24）

```
发送: Addr 24 6B
返回: Addr 24 [电压H][电压L] 6B
单位: mV（供电电压经过反接二极管后的值）
```

---

### 6.7 读取相电流（0x27）

```
发送: Addr 27 6B
返回: Addr 27 [电流H][电流L] 6B
单位: mA（电机实际工作电流）
```

---

### 6.8 定时返回信息命令（0x11）★降低轮询负担

```
发送: Addr 11 18 [信息功能码] [时间H][时间L] 6B
信息功能码: 即要定时推送的命令功能码（如0x35=转速，0x36=位置，0x3A=状态）
时间: 单位ms，0=停止推送

示例1: 电机1每1ms推送实时位置
       01 11 18 36 00 01 6B

示例2: 电机2每10ms推送状态标志
       02 11 18 3A 00 0A 6B

示例3: 停止电机2推送状态标志
       02 11 18 3A 00 00 6B
```

---

### 6.9 读取驱动温度（0x39）

```
发送: Addr 39 6B
返回: Addr 39 [符号] [温度] 6B
符号: 00=负数  01=正数
温度: 单位℃
```

---

## 7. 读写驱动参数命令

### 7.1 修改电机ID/地址（0xAE）

```
发送: Addr AE 4B [存储] [新ID] 6B
ID范围: 0x01~0xFF，默认0x01

示例: 将电机地址从1改为2（永久保存）
      01 AE 4B 01 02 6B → 返回 01 AE 02 6B
```

### 7.2 修改细分值（0x84）

```
发送: Addr 84 8A [存储] [细分] 6B
细分: 0x01~0xFF = 1~255细分，0x00 = 256细分，默认16

示例: 改为16细分并保存
      01 84 8A 01 10 6B
```

### 7.3 修改电机运动正方向（0xD4）

```
发送: Addr D4 60 [存储] [方向] 6B
方向: 00=CW为正  01=CCW为正

示例: 将正方向改为CCW（永久）
      01 D4 60 01 01 6B → 返回 01 D4 02 6B
```

### 7.4 修改闭环模式最大电流（0x45）

```
发送: Addr 45 66 [存储] [电流H][电流L] 6B
电流: 0~5000mA，默认X42S=3000mA

Emm固件：堵转最大电流
X固件：所有状态下的电流上限

示例: 设置最大电流2000mA并保存
      01 45 66 01 07 D0 6B → 返回 01 45 02 6B
```

### 7.5 修改心跳保护时间（0x68）★看门狗

```
发送: Addr 68 38 [存储] [时间3][时间2][时间1][时间0] 6B
时间: 单位ms，0=关闭心跳保护

说明: 若在设定时间内未收到正确命令，电机急停
      适合实时控制场景预防通讯中断导致事故

示例: 设置心跳超时2000ms
      01 68 38 01 00 00 07 D0 6B
示例: 关闭心跳保护
      01 68 38 01 00 00 00 00 6B
```

### 7.6 修改位置到达窗口（0xD1）

```
发送: Addr D1 07 [存储] [窗口H][窗口L] 6B
窗口: 内部÷10处理，默认8→0.8°

说明: 位置误差 < 窗口值 时认为到达目标，置位Prf_TF并推送9F

示例: 改为1.5°到达窗口（值=15）
      01 D1 07 01 00 0F 6B → 返回 01 D1 02 6B
```

### 7.7 修改PID参数—Emm 固件（0x4A）

```
发送: Addr 4A C3 [存储] [Kp3][Kp2][Kp1][Kp0] [Ki3][Ki2][Ki1][Ki0] [Kd3][Kd2][Kd1][Kd0] 6B

默认值(X42S): Kp=18000, Ki=10, Kd=18000

示例: 保存默认PID
      01 4A C3 01 00 00 46 50 00 00 00 0A 00 00 46 50 6B
```

---

## 8. STM32 实用 API 代码示例

> 本节提供可直接用于项目（天空星核心板 + CAN1 + FreeRTOS）的 C 代码框架

### 8.1 基础结构定义

```c
// zdt_driver.h
#ifndef ZDT_DRIVER_H
#define ZDT_DRIVER_H

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

#define ZDT_CHECKSUM    0x6B     // 默认校验字节
#define ZDT_BROADCAST   0x00     // 广播地址
#define ZDT_MAX_MOTORS  6        // 最多6个电机

// 运动方向
#define ZDT_CW          0x00
#define ZDT_CCW         0x01

// 同步标志
#define ZDT_IMMEDIATE   0x00     // 立即执行
#define ZDT_SYNC_CACHE  0x01     // 缓存等待同步

// 位置运动模式
#define ZDT_REL_TARGET  0x00     // 相对上一目标位置
#define ZDT_ABS_ZERO    0x01     // 绝对坐标（相对零点）
#define ZDT_REL_CURRENT 0x02     // 相对当前实时位置

// 返回码
#define ZDT_ACK_OK      0x02
#define ZDT_ACK_DONE    0x9F     // 动作完成
#define ZDT_ACK_ERR     0xE2     // 参数错误
#define ZDT_ACK_FMT_ERR 0xEE     // 格式错误

// 电机状态结构体
typedef struct {
    float    speed_rpm;      // 实时转速 RPM（正=CW，负=CCW）
    float    position_deg;   // 实时位置角度（绝对，需软件累计）
    float    error_deg;      // 位置误差
    float    voltage_mv;     // 总线电压
    float    current_ma;     // 相电流
    float    temp_c;         // 驱动温度
    uint8_t  status_flag;    // 电机状态标志（0x3A）
    uint8_t  homing_flag;    // 回零状态标志（0x3B）
    bool     enabled;        // 是否使能
    bool     pos_reached;    // 位置是否到达
    bool     stall;          // 堵转标志
    bool     stall_protect;  // 堵转保护
} ZDT_MotorState_t;

extern ZDT_MotorState_t g_motor_state[ZDT_MAX_MOTORS + 1]; // 下标1~6

// API 声明
HAL_StatusTypeDef ZDT_CAN_Send(uint8_t addr, uint8_t *data, uint8_t len);
HAL_StatusTypeDef ZDT_Enable(uint8_t addr, bool enable);
HAL_StatusTypeDef ZDT_Stop(uint8_t addr);
HAL_StatusTypeDef ZDT_SpeedCmd(uint8_t addr, uint8_t dir, uint16_t rpm,
                                uint8_t acc, uint8_t sync);
HAL_StatusTypeDef ZDT_PositionCmd(uint8_t addr, uint8_t dir, uint16_t rpm,
                                   uint8_t acc, uint32_t pulses,
                                   uint8_t mode, uint8_t sync);
HAL_StatusTypeDef ZDT_ReadSpeed(uint8_t addr);
HAL_StatusTypeDef ZDT_ReadPosition(uint8_t addr);
HAL_StatusTypeDef ZDT_ReadStatus(uint8_t addr);
HAL_StatusTypeDef ZDT_ReadStatusAll(uint8_t addr);
HAL_StatusTypeDef ZDT_SetTimedReturn(uint8_t addr, uint8_t func_code,
                                      uint16_t interval_ms);
HAL_StatusTypeDef ZDT_Homing(uint8_t addr, uint8_t mode, uint8_t sync);
HAL_StatusTypeDef ZDT_SyncTrigger(void);
void ZDT_ParseCANFrame(uint32_t ext_id, uint8_t *data, uint8_t dlc);

#endif
```

---

### 8.2 CAN 发送底层

```c
// zdt_driver.c

#include "zdt_driver.h"
#include "can.h"

ZDT_MotorState_t g_motor_state[ZDT_MAX_MOTORS + 1] = {0};

/**
 * @brief 通过CAN1发送ZDT命令
 * @param addr  电机地址（1~255，0=广播）
 * @param data  命令数据（不含地址，含功能码和校验码）
 * @param len   data长度（字节数）
 */
HAL_StatusTypeDef ZDT_CAN_Send(uint8_t addr, uint8_t *data, uint8_t len)
{
    CAN_TxHeaderTypeDef tx_header = {0};
    uint8_t  tx_buf[8];
    uint32_t tx_mailbox;

    tx_header.IDE = CAN_ID_EXT;
    tx_header.RTR = CAN_RTR_DATA;

    if (len <= 8) {
        // 单包发送
        tx_header.ExtId = ((uint32_t)addr << 8) | 0x00;
        tx_header.DLC   = len;
        memcpy(tx_buf, data, len);
        return HAL_CAN_AddTxMessage(&hcan1, &tx_header, tx_buf, &tx_mailbox);
    } else {
        // 多包发送（分包）
        uint8_t packet = 0;
        uint8_t offset = 0;
        while (offset < len) {
            tx_header.ExtId = ((uint32_t)addr << 8) | packet;
            uint8_t chunk = (len - offset > 8) ? 8 : (len - offset);
            tx_header.DLC = chunk;
            // 每包第一字节必须是功能码（data[0]）
            if (packet == 0) {
                memcpy(tx_buf, data + offset, chunk);
            } else {
                tx_buf[0] = data[0];  // 重复功能码
                memcpy(tx_buf + 1, data + offset, chunk - 1);
                offset--;  // 补偿重复功能码
            }
            HAL_StatusTypeDef ret = HAL_CAN_AddTxMessage(
                &hcan1, &tx_header, tx_buf, &tx_mailbox);
            if (ret != HAL_OK) return ret;
            offset += chunk;
            packet++;
            HAL_Delay(1);  // 包间隔
        }
        return HAL_OK;
    }
}
```

---

### 8.3 运动控制 API

```c
/**
 * @brief 电机使能/释放
 */
HAL_StatusTypeDef ZDT_Enable(uint8_t addr, bool enable)
{
    uint8_t cmd[] = {0xF3, 0xAB, enable ? 0x01 : 0x00, 0x00, ZDT_CHECKSUM};
    return ZDT_CAN_Send(addr, cmd, sizeof(cmd));
}

/**
 * @brief 立即停止电机
 */
HAL_StatusTypeDef ZDT_Stop(uint8_t addr)
{
    uint8_t cmd[] = {0xFE, 0x98, 0x00, ZDT_CHECKSUM};
    return ZDT_CAN_Send(addr, cmd, sizeof(cmd));
}

/**
 * @brief 速度模式控制（Emm固件）
 * @param rpm   转速 0~3000 RPM
 * @param acc   加速度档位 0~255（0=直接启动）
 */
HAL_StatusTypeDef ZDT_SpeedCmd(uint8_t addr, uint8_t dir, uint16_t rpm,
                                uint8_t acc, uint8_t sync)
{
    if (rpm > 3000) rpm = 3000;
    uint8_t cmd[] = {
        0xF6,
        dir,
        (rpm >> 8) & 0xFF, rpm & 0xFF,
        acc,
        sync,
        ZDT_CHECKSUM
    };
    return ZDT_CAN_Send(addr, cmd, sizeof(cmd));
}

/**
 * @brief 位置模式控制（Emm固件）
 * @param rpm     运行速度 0~3000 RPM
 * @param acc     加速度档位 0~255
 * @param pulses  脉冲数（16细分，3200脉冲=1圈）
 * @param mode    ZDT_REL_TARGET/ZDT_ABS_ZERO/ZDT_REL_CURRENT
 * @param sync    ZDT_IMMEDIATE/ZDT_SYNC_CACHE
 */
HAL_StatusTypeDef ZDT_PositionCmd(uint8_t addr, uint8_t dir, uint16_t rpm,
                                   uint8_t acc, uint32_t pulses,
                                   uint8_t mode, uint8_t sync)
{
    if (rpm > 3000) rpm = 3000;
    uint8_t cmd[] = {
        0xFD,
        dir,
        (rpm >> 8) & 0xFF, rpm & 0xFF,
        acc,
        (pulses >> 24) & 0xFF, (pulses >> 16) & 0xFF,
        (pulses >>  8) & 0xFF,  pulses        & 0xFF,
        mode,
        sync,
        ZDT_CHECKSUM
    };
    return ZDT_CAN_Send(addr, cmd, sizeof(cmd));
}

/**
 * @brief 角度转换为脉冲数（Emm固件，1.8°电机，16细分）
 * @param degrees 角度值（float）
 * @return 脉冲数（uint32_t）
 */
static inline uint32_t ZDT_AngleToPulses(float degrees)
{
    return (uint32_t)(degrees / 360.0f * 3200.0f);
}

/**
 * @brief 便捷API：以角度为单位发送位置命令
 * 例：ZDT_MoveAngle(1, 90.0f, 800, 50, ZDT_REL_CURRENT, ZDT_IMMEDIATE);
 */
HAL_StatusTypeDef ZDT_MoveAngle(uint8_t addr, float angle_deg, uint16_t rpm,
                                 uint8_t acc, uint8_t mode, uint8_t sync)
{
    uint8_t  dir    = (angle_deg >= 0) ? ZDT_CW : ZDT_CCW;
    uint32_t pulses = ZDT_AngleToPulses(fabsf(angle_deg));
    return ZDT_PositionCmd(addr, dir, rpm, acc, pulses, mode, sync);
}
```

---

### 8.4 读取命令 API

```c
/**
 * @brief 读取实时转速（0x35）
 * 结果存储于 g_motor_state[addr].speed_rpm
 */
HAL_StatusTypeDef ZDT_ReadSpeed(uint8_t addr)
{
    uint8_t cmd[] = {0x35, ZDT_CHECKSUM};
    return ZDT_CAN_Send(addr, cmd, sizeof(cmd));
}

/**
 * @brief 读取实时位置（0x36）
 */
HAL_StatusTypeDef ZDT_ReadPosition(uint8_t addr)
{
    uint8_t cmd[] = {0x36, ZDT_CHECKSUM};
    return ZDT_CAN_Send(addr, cmd, sizeof(cmd));
}

/**
 * @brief 读取电机状态标志（0x3A）
 */
HAL_StatusTypeDef ZDT_ReadStatus(uint8_t addr)
{
    uint8_t cmd[] = {0x3A, ZDT_CHECKSUM};
    return ZDT_CAN_Send(addr, cmd, sizeof(cmd));
}

/**
 * @brief 读取回零+电机状态合并（0x3C）—— 最高效
 */
HAL_StatusTypeDef ZDT_ReadStatusAll(uint8_t addr)
{
    uint8_t cmd[] = {0x3C, ZDT_CHECKSUM};
    return ZDT_CAN_Send(addr, cmd, sizeof(cmd));
}

/**
 * @brief 设置定时自动推送（让电机定时主动发送数据）
 * @param func_code  要定时推送的命令功能码（如0x35转速，0x36位置）
 * @param interval_ms 推送间隔（ms），0=停止推送
 *
 * 示例：ZDT_SetTimedReturn(1, 0x35, 10);  // 电机1每10ms推送转速
 *       ZDT_SetTimedReturn(1, 0x35, 0);   // 停止推送
 */
HAL_StatusTypeDef ZDT_SetTimedReturn(uint8_t addr, uint8_t func_code,
                                      uint16_t interval_ms)
{
    uint8_t cmd[] = {
        0x11, 0x18,
        func_code,
        (interval_ms >> 8) & 0xFF, interval_ms & 0xFF,
        ZDT_CHECKSUM
    };
    return ZDT_CAN_Send(addr, cmd, sizeof(cmd));
}
```

---

### 8.5 回零 API

```c
/**
 * @brief 触发回零
 * @param mode  0=单圈就近  2=碰撞回零  4=回坐标零点  5=回上次掉电位置
 */
HAL_StatusTypeDef ZDT_Homing(uint8_t addr, uint8_t mode, uint8_t sync)
{
    uint8_t cmd[] = {0x9A, mode, sync, ZDT_CHECKSUM};
    return ZDT_CAN_Send(addr, cmd, sizeof(cmd));
}

/**
 * @brief 设置当前位置为单圈零点并保存
 */
HAL_StatusTypeDef ZDT_SetZeroPoint(uint8_t addr)
{
    uint8_t cmd[] = {0x93, 0x88, 0x01, ZDT_CHECKSUM};  // 01=存储
    return ZDT_CAN_Send(addr, cmd, sizeof(cmd));
}

/**
 * @brief 将当前位置清零（坐标归零）
 */
HAL_StatusTypeDef ZDT_ClearPosition(uint8_t addr)
{
    uint8_t cmd[] = {0x0A, 0x6D, ZDT_CHECKSUM};
    return ZDT_CAN_Send(addr, cmd, sizeof(cmd));
}
```

---

### 8.6 多机同步广播 API

```c
/**
 * @brief 触发所有缓存命令同步执行（广播）
 */
HAL_StatusTypeDef ZDT_SyncTrigger(void)
{
    uint8_t cmd[] = {0xFF, 0x66, ZDT_CHECKSUM};
    return ZDT_CAN_Send(ZDT_BROADCAST, cmd, sizeof(cmd));
}

/**
 * @brief 同步控制4个麦轮电机速度
 * @param v_wheel[4] 各轮线速度 m/s（正=CW，负=CCW）
 */
void ZDT_SetMecanumWheelSpeeds(const float v_wheel[4])
{
    const float R = 0.05f;  // 轮半径 m
    for (int i = 0; i < 4; i++) {
        float v = v_wheel[i];
        uint8_t dir = (v >= 0) ? ZDT_CW : ZDT_CCW;
        float rpm_f = fabsf(v) / (2.0f * M_PI * R) * 60.0f;
        uint16_t rpm = (uint16_t)(rpm_f > 3000 ? 3000 : rpm_f);
        ZDT_SpeedCmd(i + 1, dir, rpm, 50, ZDT_SYNC_CACHE);  // 缓存
    }
    ZDT_SyncTrigger();  // 4轴同时启动
}
```

---

### 8.7 CAN 接收解析

```c
/**
 * @brief CAN FIFO0 中断：推入队列（ISR内，禁止阻塞）
 */
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    CAN_RxHeaderTypeDef rx_hdr;
    uint8_t rx_data[8];
    if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, &rx_hdr, rx_data) == HAL_OK) {
        CanFrame_t frame;
        frame.ext_id = rx_hdr.ExtId;
        frame.dlc    = rx_hdr.DLC;
        memcpy(frame.data, rx_data, rx_hdr.DLC);
        BaseType_t hp = pdFALSE;
        xQueueSendFromISR(g_can_rx_q, &frame, &hp);
        portYIELD_FROM_ISR(hp);
    }
}

/**
 * @brief T2_Encoder_Rx 任务：解析CAN返回帧
 * 从队列取出帧，根据功能码更新 g_motor_state
 */
void ZDT_ParseCANFrame(uint32_t ext_id, uint8_t *data, uint8_t dlc)
{
    uint8_t addr = (ext_id >> 8) & 0xFF;
    if (addr < 1 || addr > ZDT_MAX_MOTORS) return;

    uint8_t func_code = data[0];
    ZDT_MotorState_t *ms = &g_motor_state[addr];

    switch (func_code) {
    case 0x35: {  // 实时转速
        if (dlc >= 4) {
            uint8_t  sign = data[1];
            uint16_t raw  = (data[2] << 8) | data[3];
            // Emm固件：RPM直接；X固件：÷10
            ms->speed_rpm = (sign == 0) ? (float)raw : -(float)raw;
        }
        break;
    }
    case 0x36: {  // 实时位置（Emm固件）
        if (dlc >= 6) {
            uint8_t  sign = data[1];
            uint32_t raw  = ((uint32_t)data[2]<<24) | ((uint32_t)data[3]<<16)
                          | ((uint32_t)data[4]<<8)  |  data[5];
            // Emm固件：0~65535表示一圈0~360°
            float deg = (float)raw * 360.0f / 65536.0f;
            ms->position_deg = sign ? -deg : deg;
        }
        break;
    }
    case 0x37: {  // 位置误差
        if (dlc >= 6) {
            uint8_t  sign = data[1];
            uint32_t raw  = ((uint32_t)data[2]<<24) | ((uint32_t)data[3]<<16)
                          | ((uint32_t)data[4]<<8)  |  data[5];
            float deg = (float)raw * 360.0f / 65536.0f;  // Emm
            ms->error_deg = sign ? -deg : deg;
        }
        break;
    }
    case 0x3A: {  // 电机状态标志
        if (dlc >= 2) {
            uint8_t sf = data[1];
            ms->status_flag  = sf;
            ms->enabled      = (sf & 0x01) != 0;
            ms->pos_reached  = (sf & 0x02) != 0;
            ms->stall        = (sf & 0x04) != 0;
            ms->stall_protect= (sf & 0x08) != 0;
        }
        break;
    }
    case 0x3C: {  // 回零+电机状态合并
        if (dlc >= 3) {
            ms->homing_flag = data[1];
            uint8_t sf      = data[2];
            ms->status_flag  = sf;
            ms->enabled      = (sf & 0x01) != 0;
            ms->pos_reached  = (sf & 0x02) != 0;
            ms->stall_protect= (sf & 0x08) != 0;
        }
        break;
    }
    case 0x24: {  // 总线电压
        if (dlc >= 3)
            ms->voltage_mv = (float)((data[1]<<8) | data[2]);
        break;
    }
    case 0x27: {  // 相电流
        if (dlc >= 3)
            ms->current_ma = (float)((data[1]<<8) | data[2]);
        break;
    }
    case 0x39: {  // 驱动温度
        if (dlc >= 3)
            ms->temp_c = (data[1] == 0) ? -(float)data[2] : (float)data[2];
        break;
    }
    case 0xFD: case 0xFC: case 0xFB: {  // 位置模式返回
        if (data[1] == 0x9F) {
            ms->pos_reached = true;
            // 可通知 FreeRTOS 事件组
            // xEventGroupSetBitsFromISR(g_ev, EV_MOTOR_DONE(addr), &hp);
        }
        break;
    }
    case 0x9A: {  // 回零返回
        if (data[1] == 0x9F) {
            // 回零完成
            uint8_t org_st = ms->homing_flag & 0x0C;
            // 应置0x00（成功）
        }
        break;
    }
    default:
        break;
    }
}
```

---

### 8.8 里程计速度读取任务（FreeRTOS）

```c
/**
 * @brief T2_Encoder_Rx 任务
 * 以200Hz周期轮询6个电机速度，供里程计融合使用
 */
void Task_EncoderRx(void *arg)
{
    TickType_t last = xTaskGetTickCount();

    // 启动定时推送：让4个底盘电机每5ms自动推送转速
    for (uint8_t id = 1; id <= 4; id++) {
        ZDT_SetTimedReturn(id, 0x35, 5);   // 200Hz推速度
    }

    CanFrame_t frame;
    for (;;) {
        // 从CAN接收队列取帧（最多等5ms）
        while (xQueueReceive(g_can_rx_q, &frame,
                             pdMS_TO_TICKS(5)) == pdTRUE) {
            ZDT_ParseCANFrame(frame.ext_id, frame.data, frame.dlc);
        }

        // 将4轮线速度写入双缓冲，供T3_Odometry使用
        float v_wheel[4];
        const float R   = 0.05f;   // 轮半径
        const float RPM2V = 2.0f * M_PI * R / 60.0f;
        for (int i = 0; i < 4; i++) {
            v_wheel[i] = g_motor_state[i+1].speed_rpm * RPM2V;
        }
        Encoder_PublishWheelSpeeds(v_wheel);  // 写入双缓冲

        vTaskDelayUntil(&last, pdMS_TO_TICKS(5));
    }
}
```

---

### 8.9 典型使用场景代码片段

#### 场景A：开机初始化序列

```c
void ZDT_InitAllMotors(void)
{
    // 1. 使能6个电机
    for (uint8_t id = 1; id <= 6; id++) {
        ZDT_Enable(id, true);
        HAL_Delay(10);
    }

    // 2. 解除堵转保护（如上次异常停止）
    for (uint8_t id = 1; id <= 6; id++) {
        uint8_t cmd[] = {0x0E, 0x52, ZDT_CHECKSUM};
        ZDT_CAN_Send(id, cmd, sizeof(cmd));
        HAL_Delay(5);
    }

    // 3. 设置心跳超时2000ms（通讯中断自动停车）
    for (uint8_t id = 1; id <= 6; id++) {
        ZDT_SetHeartbeat(id, 2000);
    }
}
```

#### 场景B：麦克纳姆轮底盘驱动

```c
// 由 Mecanum_IK 计算出4轮线速度后直接调用
void Chassis_SetWheelSpeeds(float vFL, float vFR, float vRL, float vRR)
{
    float v[4] = {vFL, vFR, vRL, vRR};
    ZDT_SetMecanumWheelSpeeds(v);  // 内部缓存+同步触发
}
```

#### 场景C：升降柱到达指定高度

```c
// 升降柱步进电机地址=5，16细分，1.8°，3200脉冲/圈，导程8mm
// 目标：上升100mm
void Arm_LiftTo(float height_mm)
{
    // 螺旋升降：每圈上升8mm，3200脉冲/圈
    uint32_t pulses = (uint32_t)(height_mm / 8.0f * 3200.0f);

    // 速度400RPM，加速度50档，相对当前位置向上运动
    ZDT_PositionCmd(5, ZDT_CCW, 400, 50, pulses,
                    ZDT_REL_CURRENT, ZDT_IMMEDIATE);

    // 等待到位（轮询状态或等0x9F返回）
    uint32_t timeout = HAL_GetTick() + 5000;
    while (!g_motor_state[5].pos_reached &&
           HAL_GetTick() < timeout) {
        ZDT_ReadStatusAll(5);
        HAL_Delay(20);
    }
}
```

#### 场景D：碰撞回零（机械臂归零）

```c
void Arm_HomingWithCollision(uint8_t motor_id)
{
    // 1. 触发碰撞回零
    ZDT_Homing(motor_id, 0x02, ZDT_IMMEDIATE);

    // 2. 等待回零完成（最多10秒）
    uint32_t timeout = HAL_GetTick() + 10000;
    while (HAL_GetTick() < timeout) {
        ZDT_ReadStatusAll(motor_id);
        uint8_t hs = g_motor_state[motor_id].homing_flag;
        int org_st = hs & 0x0C;
        if (org_st == 0x00) {
            // 回零成功
            ZDT_ClearPosition(motor_id);  // 清零位置计数
            return;
        }
        if (org_st == 0x08) {
            // 回零失败，解除保护重试
            uint8_t cmd[] = {0x0E, 0x52, ZDT_CHECKSUM};
            ZDT_CAN_Send(motor_id, cmd, sizeof(cmd));
            return;
        }
        HAL_Delay(50);
    }
}
```

#### 场景E：实时堵转检测

```c
void ZDT_StallMonitor(uint8_t motor_id)
{
    ZDT_MotorState_t *ms = &g_motor_state[motor_id];

    if (ms->stall_protect) {
        // 触发堵转保护：
        // 1. 上报故障
        xEventGroupSetBits(g_event, EV_MOTOR_STALL);
        // 2. 解除保护
        uint8_t cmd[] = {0x0E, 0x52, ZDT_CHECKSUM};
        ZDT_CAN_Send(motor_id, cmd, sizeof(cmd));
        // 3. 反向退出
        ZDT_SpeedCmd(motor_id,
                     (ms->speed_rpm > 0) ? ZDT_CCW : ZDT_CW,
                     200, 30, ZDT_IMMEDIATE);
        HAL_Delay(200);
        ZDT_Stop(motor_id);
    }
}
```

---

## 附录：命令快速参考卡

```
使能:    Addr F3 AB 01 00 6B
不使能:  Addr F3 AB 00 00 6B
停止:    Addr FE 98 00 6B
清零:    Addr 0A 6D 6B
重启:    Addr 08 97 6B
解堵转:  Addr 0E 52 6B

速度(Emm): Addr F6 [dir] [rpm_H][rpm_L] [acc] [sync] 6B
位置(Emm): Addr FD [dir] [rpm_H][rpm_L] [acc] [p3][p2][p1][p0] [mode] [sync] 6B
快速位置:  Addr FC [p3][p2][p1][p0] 6B （需先发F1设参数）

回零:    Addr 9A [mode] [sync] 6B
设零点:  Addr 93 88 01 6B
中断回零: Addr 9C 48 6B

读转速:   Addr 35 6B
读位置:   Addr 36 6B
读状态:   Addr 3A 6B
读状态合并: Addr 3C 6B
读回零标志: Addr 3B 6B

多机广播: 00 AA [len_H][len_L] [cmd1...] [cmdN] 6B
同步触发: 00 FF 66 6B

定时推送: Addr 11 18 [func] [t_H][t_L] 6B
```
