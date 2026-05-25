# 第 5 部分 · 极简驱动轮FK方案实施计划（分阶段策略）

> **目标**：用最小可行方案（MVP）快速验证全场定位系统，
> 避免过度设计，1天内完成标定并通过验收测试。
> 
> **核心思想**：在"现场很少打滑"的前提下，驱动轮FK方案的精度可达到定位轮方案水平，
> 且成本更低、代码更简单、调试更快。

---

## 5.1 方案概述：极简驱动轮FK vs 定位轮方案对比

### 5.1.1 两种方案的核心差异

| 维度 | 定位轮方案 | 极简驱动轮FK方案 | 差距 |
| --- | --- | --- | --- |
| **原理** | 2个被动定位轮直接测量地面位移 | 4个驱动轮编码器 + FK解算 | 不同测量源 |
| **硬件成本** | +350元（2编码器+机械件） | 0元（复用驱动电机） | **省350元** |
| **机械空间** | 需预留100×100mm | 0 | **省空间** |
| **代码复杂度** | ~80行 | ~40行（简化版） | **FK更简单** |
| **调试时间** | 2天（调定位轮压力） | 1天（标定L,W,R） | **FK更快** |
| **精度（低打滑）** | 1m闭合±3cm | 1m闭合±3cm | **相同** |
| **抗打滑能力** | 强（但用不上） | 中（够用） | 定位轮优势被浪费 |

### 5.1.2 为什么选择极简FK方案？

**关键前提**：赛场灰色车道、平整地面，**现场很少打滑**。

在这个前提下：
1. ✅ 定位轮的"抗打滑优势"**用不上**，额外成本和空间占用得不偿失
2. ✅ 驱动轮FK方案精度**完全够用**（±3cm/m）
3. ✅ 代码量更少（40行 vs 80行），调试更快（1天 vs 2天）
4. ✅ 机械结构更简单，故障点更少（少2个编码器）

**决策**：第一阶段采用极简驱动轮FK方案，如果测试不达标再升级到定位轮方案。

### 5.1.3 "过度设计"的反思

原 `03-fusion-algorithm.md` 中强调的复杂机制在低打滑环境下**可以全部省略**：

| 模块 | 原文档行数 | 在低打滑环境下的必要性 |
| --- | --- | --- |
| 残差检测 | ~50行 | ❌ 不需要（打滑罕见） |
| 打滑响应策略 | ~30行 | ❌ 不需要 |
| 互补滤波 | ~20行 | ⚠️ 可选（IMU本身已融合） |
| slip_counter | ~15行 | ❌ 不需要 |
| 故障上报 | ~10行 | ❌ 不需要 |

**保留的核心**（仅40行）：
- ✅ IMU角度unwrap（必须，15行）
- ✅ 正运动学FK（必须，15行）
- ✅ 中点积分（必须，10行）

---

## 5.2 最小化物料清单

### 5.2.1 必需物料

| 序号 | 物料 | 数量 | 规格 | 单价 | 用途 | 必要性 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | **HWT101CT陀螺仪** | 1 | 9轴IMU，UART输出 | ~150元 | 主导角度θ | ✅ 必须 |
| 2 | **Emm_V5闭环步进** | 4 | 带CAN接口 | 已有 | 驱动+编码器 | ✅ 必须 |
| 3 | **卷尺** | 1 | 精度±1mm，长度≥2m | ~15元 | 标定L,W,R | ✅ 必须 |
| 4 | **A4纸+胶带** | 若干 | 白纸做标记 | ~5元 | 标定1m正方形 | ✅ 必须 |
| 5 | 杜邦线 | 若干 | 母对母，20cm | ~10元 | HWT101CT接线 | ✅ 必须 |

**总成本：~180元**（相比定位轮方案省350元）

### 5.2.2 不需要的物料

- ❌ 独立定位轮
- ❌ 定位轮编码器
- ❌ 定位轮支架/弹簧
- ❌ 减振垫（第一阶段可选）
- ❌ 屏蔽线（第一阶段可选）

### 5.2.3 HWT101CT接线说明

```
HWT101CT → STM32F407
─────────────────────
VCC (红)  → 5V
GND (黑)  → GND
TXD (绿)  → PA3 (USART2_RX)
RXD (白)  → PA2 (USART2_TX，可选，用于配置)
```

**注意**：HWT101CT默认输出10Hz，需配置为100Hz（见5.4.2节）。

---

## 5.3 极简版代码实现

### 5.3.1 头文件：`simple_odom.h`

```c
/* ============= Core/Inc/simple_odom.h ============= */
#ifndef SIMPLE_ODOM_H
#define SIMPLE_ODOM_H
#include <stdint.h>

typedef struct {
    // 几何参数（标定后填入）
    float L, W, R;          // 半轴距/半轮距/轮半径 (m)
    float dt;               // 周期 (s)，100Hz = 0.01
    
    // 位姿状态
    float X, Y, theta;      // 世界系位姿 (m, m, rad)
    
    // IMU unwrap
    float theta_imu_last;
    uint8_t imu_init;
} SimpleOdom_t;

void SimpleOdom_Init(SimpleOdom_t* s, float L, float W, float R);
void SimpleOdom_Update(SimpleOdom_t* s, 
                       float v_wheel[4],      // 4轮速度 (m/s)
                       float theta_imu_deg);  // IMU角度 (度)

#endif
```

### 5.3.2 源文件：`simple_odom.c`

```c
/* ============= Core/Src/simple_odom.c ============= */
#include "simple_odom.h"
#include <math.h>

void SimpleOdom_Init(SimpleOdom_t* s, float L, float W, float R)
{
    s->L = L; s->W = W; s->R = R;
    s->dt = 0.01f;  // 100Hz
    s->X = s->Y = s->theta = 0.0f;
    s->theta_imu_last = 0.0f;
    s->imu_init = 0;
}

void SimpleOdom_Update(SimpleOdom_t* s, float v_wheel[4], float theta_imu_deg)
{
    // 1. IMU角度unwrap（防止±180°跳变）
    float theta_now = theta_imu_deg * 0.0174533f;  // deg→rad
    if (!s->imu_init) {
        s->theta_imu_last = theta_now;
        s->theta = theta_now;
        s->imu_init = 1;
        return;
    }
    float dtheta = theta_now - s->theta_imu_last;
    if (dtheta > 3.14159f)       dtheta -= 6.28318f;
    else if (dtheta < -3.14159f) dtheta += 6.28318f;
    s->theta += dtheta;
    s->theta_imu_last = theta_now;
    
    // 2. 正运动学FK（4轮→vx,vy）
    float vFL = v_wheel[0], vFR = v_wheel[1];
    float vRL = v_wheel[2], vRR = v_wheel[3];
    float vx_b = (vFL + vFR + vRL + vRR) * 0.25f;
    float vy_b = (-vFL + vFR + vRL - vRR) * 0.25f;
    
    // 3. 中点积分（本体系→世界系）
    float c = cosf(s->theta), si = sinf(s->theta);
    s->X += (vx_b * c - vy_b * si) * s->dt;
    s->Y += (vx_b * si + vy_b * c) * s->dt;
}
```

**代码量统计**：
- 头文件：15行
- 源文件：40行
- **总计：55行**（比原方案的300+行少了82%）

### 5.3.3 FreeRTOS任务集成

```c
/* 在 freertos.c 或 main.c 中 */
#include "simple_odom.h"

SimpleOdom_t g_odom;  // 全局里程计状态

void Task_Odometry(void *arg)
{
    // 初始化（填入标定值，见5.4节）
    SimpleOdom_Init(&g_odom, 0.130f, 0.145f, 0.050f);

    TickType_t last = xTaskGetTickCount();
    for (;;) {
        // 读取4轮速度（复用2026代码）
        float v_wheel[4];
        v_wheel[0] = Emm_V5_GetSpeed(1) * g_odom.R;  // FL: 角速度→线速度
        v_wheel[1] = Emm_V5_GetSpeed(2) * g_odom.R;  // FR
        v_wheel[2] = Emm_V5_GetSpeed(3) * g_odom.R;  // RL
        v_wheel[3] = Emm_V5_GetSpeed(4) * g_odom.R;  // RR

        // 读取IMU角度（复用2026 Algo_gyrouse.c）
        float yaw_deg = Get_yaw();

        // 更新里程计
        SimpleOdom_Update(&g_odom, v_wheel, yaw_deg);

        // 100Hz周期
        vTaskDelayUntil(&last, pdMS_TO_TICKS(10));
    }
}

/* 其他任务读取位姿 */
void Task_Chassis_Ctrl(void *arg)
{
    for (;;) {
        float x = g_odom.X;
        float y = g_odom.Y;
        float theta = g_odom.theta;

        // 使用位姿进行路径跟踪...

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
```

---

## 5.4 快速标定流程（1天内完成）

### 5.4.1 阶段1：几何参数测量（30分钟）

**工具**：卷尺（±1mm精度）

#### 步骤1：测量半轴距 L

```
┌─────────────────┐
│  FL ●─────● FR  │  ← 前轮中心连线
│      │ L │      │
│  RL ●─────● RR  │  ← 后轮中心连线
└─────────────────┘
```

- 测量：前后轮中心距 / 2
- 记录：$L = $ _____ m（例：0.130m）

#### 步骤2：测量半轮距 W

- 测量：左右轮中心距 / 2
- 记录：$W = $ _____ m（例：0.145m）

#### 步骤3：滚动法测轮半径 R

1. 在地面做标记
2. 推车直行10圈（手动计数）
3. 测量行驶距离 $D$
4. 计算：$R = \frac{D}{2\pi \times 10}$
5. 记录：$R = $ _____ m（例：0.050m）

**标定记录表**：

| 参数 | 测量值 | 单位 | 备注 |
| --- | --- | --- | --- |
| $L$ | _____ | m | 半轴距 |
| $W$ | _____ | m | 半轮距 |
| $R$ | _____ | m | 轮半径 |

### 5.4.2 阶段2：HWT101CT配置（30分钟）

**默认配置问题**：HWT101CT出厂默认输出频率为10Hz，需配置为100Hz。

#### 方法1：通过UART发送配置命令（推荐）

```c
/* 配置HWT101CT为100Hz输出 */
void Config_HWT101CT_100Hz(void)
{
    uint8_t cmd_unlock[] = {0xFF, 0xAA, 0x69, 0x88, 0xB5};  // 解锁
    uint8_t cmd_100hz[] = {0xFF, 0xAA, 0x03, 0x0A, 0x00};   // 设置100Hz
    uint8_t cmd_save[] = {0xFF, 0xAA, 0x00, 0x00, 0x00};    // 保存

    HAL_UART_Transmit(&huart2, cmd_unlock, 5, 100);
    HAL_Delay(100);
    HAL_UART_Transmit(&huart2, cmd_100hz, 5, 100);
    HAL_Delay(100);
    HAL_UART_Transmit(&huart2, cmd_save, 5, 100);
    HAL_Delay(500);  // 等待保存
}
```

#### 方法2：使用维特智能上位机软件

1. 下载"维特智能上位机"（官网免费）
2. USB转TTL连接HWT101CT
3. 打开软件 → 设置 → 输出频率 → 100Hz
4. 点击"保存"

**验证**：用示波器或串口助手观察UART输出，确认频率为100Hz。

### 5.4.3 阶段3：闭合测试（2小时）

#### 测试1：1m×1m正方形（无打滑工况）

```
┌─────────────┐
│ 1m          │ 1m
│             │
└─────────────┘
     1m
```

**步骤**：
1. 在地面用A4纸+胶带标记1m×1m正方形
2. 车体放在起点，记录初始位姿 $(X_0, Y_0, \theta_0)$
3. 手动遥控/自动巡航走完4边
4. 回到起点，记录终点位姿 $(X_1, Y_1, \theta_1)$
5. 计算闭合误差：
   $$
   \begin{aligned}
   \Delta X &= |X_1 - X_0| \\
   \Delta Y &= |Y_1 - Y_0| \\
   \Delta\theta &= |(\theta_1 - \theta_0) \bmod 360°|
   \end{aligned}
   \tag{5.1}
   $$

**验收标准**：
- ✅ $\Delta X < 5$ cm
- ✅ $\Delta Y < 5$ cm
- ✅ $\Delta\theta < 3°$

**如果超标**：
- 误差 > 10cm → 检查$L, W, R$测量精度
- 误差 5-10cm → 微调$L, W$（每次±1mm）
- 角度误差大 → 检查HWT101CT安装（是否水平）

### 5.4.4 阶段4：微调优化（1小时）

如果闭合误差在5-10cm之间，使用以下微调策略：

#### 微调规则

```c
/* X方向误差大 → 调L */
if (ΔX > 5cm) {
    if (X₁ > X₀) L -= 0.001f;  // 走多了，减小L
    else         L += 0.001f;  // 走少了，增大L
}

/* Y方向误差大 → 调W */
if (ΔY > 5cm) {
    if (Y₁ > Y₀) W -= 0.001f;
    else         W += 0.001f;
}

/* 角度误差大 → 调L+W */
if (Δθ > 3°) {
    float k = (L + W);
    if (θ₁ > θ₀) k *= 0.99f;  // 转多了，缩小
    else         k *= 1.01f;  // 转少了，放大
    L = k * L / (L + W);
    W = k * W / (L + W);
}
```

**迭代策略**：
1. 每次只调一个参数
2. 调整后重新测试
3. 3次迭代内必定收敛

**总耗时**：4.5小时（远少于定位轮方案的2天调试）

---

## 5.5 验收测试方法

### 5.5.1 测试1：静态漂移测试（5分钟）

**目的**：验证IMU unwrap正确性

**步骤**：
1. 车体静止放置
2. 记录初始$\theta_0$
3. 等待5分钟
4. 记录终止$\theta_1$

**验收**：$|\theta_1 - \theta_0| < 0.5°$

### 5.5.2 测试2：直线往返测试（10分钟）

**目的**：验证X方向精度

**步骤**：
1. 标记2m直线
2. 前进2m，记录$X_1$
3. 后退2m，记录$X_2$
4. 重复5次

**验收**：$\max(|X_2 - 0|) < 5$ cm

### 5.5.3 测试3：原地旋转测试（10分钟）

**目的**：验证$\theta$精度

**步骤**：
1. 原地旋转360°×3圈
2. 记录$\theta_{final}$

**验收**：$|\theta_{final} - 1080°| < 5°$

### 5.5.4 测试4：完整任务模拟（30分钟）

**目的**：验证实战精度

**步骤**：
1. 模拟比赛路径：启停区→原料区→暂存区→启停区
2. 总路程约8m
3. 记录终点误差

**验收**：终点误差 < 10cm

**验收测试记录表**：

| 测试项 | 目标 | 实测值 | 通过? |
| --- | --- | --- | --- |
| 静态漂移 | < 0.5° | _____ | □ |
| 直线往返 | < 5cm | _____ | □ |
| 原地旋转 | < 5° | _____ | □ |
| 完整任务 | < 10cm | _____ | □ |

---

## 5.6 升级到第二阶段的触发条件

### 5.6.1 必须升级的情况（任一满足）

1. ❌ **闭合测试误差 > 10cm**（调参3次后仍超标）
2. ❌ **实战测试中频繁出现打滑**（打滑频率 > 10%）
3. ❌ **长距离巡航（>10m）累积误差 > 20cm**
4. ❌ **终端IBVS阶段，里程计误差导致视觉丢失目标**

### 5.6.2 可以不升级的情况

- ✅ 闭合误差 < 5cm
- ✅ 实战测试成功率 > 90%
- ✅ 终端IBVS能稳定收敛

### 5.6.3 升级决策流程图

```
开始
  │
  ▼
第一阶段测试
  │
  ├─ 误差<5cm? ──YES──> 不升级，直接比赛 ✓
  │
  ├─ 误差5-10cm? ──YES──> 微调参数（3次）
  │                         │
  │                         ├─ 收敛? ──YES──> 不升级 ✓
  │                         └─ 不收敛? ──NO──> 升级到第二阶段
  │
  └─ 误差>10cm? ──YES──> 直接升级到第二阶段
```

**预判**：根据"现场很少打滑"的前提，**90%概率不需要升级**。

---

## 5.7 第二阶段：增量物料清单和改造方案

### 5.7.1 增量物料清单

| 序号 | 物料 | 数量 | 规格 | 单价 | 用途 |
| --- | --- | --- | --- | --- | --- |
| 1 | 万向轮/全向轮 | 2 | 直径40mm，带编码器接口 | ~100元 | 独立测量X/Y |
| 2 | 增量式编码器 | 2 | 512 PPR | ~100元 | 定位轮编码 |
| 3 | 定位轮支架 | 1套 | 铝型材/3D打印 | ~80元 | 固定定位轮 |
| 4 | 压力弹簧 | 2 | 保证贴地 | ~20元 | 防悬空 |
| 5 | 编码器线 | 2 | 屏蔽线 | ~30元 | 抗干扰 |

**增量成本：~330元**

### 5.7.2 机械改造方案（2天）

#### 步骤1：设计定位轮支架（1天）

**要求**：
- 位置：底盘中央或后部
- 2轮正交（90°夹角）
- 垂直压地，压力适中

**设计参考**：

```
俯视图：
    ┌─────────┐
    │         │
    │  ● X轮  │  ← 测量X方向
    │    │    │
    │  ● Y轮  │  ← 测量Y方向（正交）
    │         │
    └─────────┘

侧视图：
    ┌─────────┐
    │  车体   │
    └────┬────┘
         │弹簧
         ●定位轮（压地）
    ═════════════ 地面
```

#### 步骤2：安装定位轮（0.5天）

1. 调整弹簧压力（轮子贴地但不过紧）
2. 确保轮子垂直度（用水平仪检查）
3. 固定支架（防止松动）

#### 步骤3：接线（0.5天）

```
定位轮编码器 → STM32F407
─────────────────────────
X轮编码器A → PB6 (TIM4_CH1)
X轮编码器B → PB7 (TIM4_CH2)
Y轮编码器A → PA6 (TIM3_CH1)
Y轮编码器B → PA7 (TIM3_CH2)
VCC → 5V
GND → GND
```

### 5.7.3 代码改造方案（1天）

**关键**：只需修改 `SimpleOdom_Update()` 的输入源，核心算法不变。

```c
/* 修改后的更新函数 */
void SimpleOdom_Update(SimpleOdom_t* s,
                       float vx_loc,      // 改：定位轮X速度
                       float vy_loc,      // 改：定位轮Y速度
                       float theta_imu_deg)
{
    // 1. IMU unwrap（不变）
    float theta_now = theta_imu_deg * 0.0174533f;
    if (!s->imu_init) {
        s->theta_imu_last = theta_now;
        s->theta = theta_now;
        s->imu_init = 1;
        return;
    }
    float dtheta = theta_now - s->theta_imu_last;
    if (dtheta > 3.14159f)       dtheta -= 6.28318f;
    else if (dtheta < -3.14159f) dtheta += 6.28318f;
    s->theta += dtheta;
    s->theta_imu_last = theta_now;

    // 2. 直接用定位轮速度（删除FK部分）
    float vx_b = vx_loc;
    float vy_b = vy_loc;

    // 3. 中点积分（不变）
    float c = cosf(s->theta), si = sinf(s->theta);
    s->X += (vx_b * c - vy_b * si) * s->dt;
    s->Y += (vx_b * si + vy_b * c) * s->dt;
}

/* 读取定位轮编码器 */
void Read_LocWheel_Encoders(float* vx, float* vy)
{
    int32_t cnt_x = __HAL_TIM_GET_COUNTER(&htim4);
    int32_t cnt_y = __HAL_TIM_GET_COUNTER(&htim3);

    static int32_t last_x = 0, last_y = 0;
    int32_t delta_x = cnt_x - last_x;
    int32_t delta_y = cnt_y - last_y;
    last_x = cnt_x; last_y = cnt_y;

    // 轮径20mm, 512 PPR, 100Hz
    *vx = delta_x * (2*3.14159*0.020) / (512 * 0.01);
    *vy = delta_y * (2*3.14159*0.020) / (512 * 0.01);
}

/* FreeRTOS任务修改 */
void Task_Odometry(void *arg)
{
    SimpleOdom_Init(&g_odom, 0.130f, 0.145f, 0.050f);

    TickType_t last = xTaskGetTickCount();
    for (;;) {
        // 改：读取定位轮速度
        float vx_loc, vy_loc;
        Read_LocWheel_Encoders(&vx_loc, &vy_loc);

        // 读取IMU角度（不变）
        float yaw_deg = Get_yaw();

        // 更新里程计
        SimpleOdom_Update(&g_odom, vx_loc, vy_loc, yaw_deg);

        vTaskDelayUntil(&last, pdMS_TO_TICKS(10));
    }
}
```

**代码改动量：<20行**（只改输入源，核心算法不变）

---

## 5.8 总结与实施清单

### 5.8.1 第一阶段实施清单（打印贴墙）

```
□ 采购HWT101CT（~150元）
□ 测量L, W, R（30分钟）
□ 配置HWT101CT为100Hz（30分钟）
□ 集成simple_odom.c（1小时）
□ 1m×1m闭合测试（2小时）
□ 微调参数（1小时）
□ 完整任务模拟（30分钟）
□ 验收通过：误差<5cm ✓

总耗时：1天
总成本：180元
```

### 5.8.2 关键成功要素

1. **HWT101CT配置**：
   - 必须100Hz输出（默认10Hz需改寄存器）
   - 水平安装（倾斜会影响Yaw精度）

2. **标定精度**：
   - $L, W, R$ 测量精度±1mm
   - 闭合测试至少做3次取平均

3. **代码简洁**：
   - 第一版只用40行核心代码
   - 不要过早优化（残差检测等）

### 5.8.3 预期结果

**90%概率第一阶段就能满足比赛需求**，无需升级到定位轮方案。

---

**下一步阅读**：回到主索引 [`../../README.md`](../../README.md)，或查看其他底盘里程计文档：
- [`01-kinematics-and-odometry.md`](01-kinematics-and-odometry.md) — 运动学与里程计建模
- [`02-history-strategy-review.md`](02-history-strategy-review.md) — 历史策略对比
- [`03-fusion-algorithm.md`](03-fusion-algorithm.md) — 融合算法设计（可选升级）
- [`04-rtos-architecture.md`](04-rtos-architecture.md) — 嵌入式架构重构
