# 06 · 偏摆臂伸缩+旋转协同控制（暂存区战术核心）

> **专项攻关** · 解决"底盘停2环基准位，完全依靠旋转底座+伸缩臂操作1/2/3环"的高精度控制
> 关键词：**解耦控制 + 运动学正逆解 + 末端补偿**

---

## 6.1 战术约束与优势分析

### 6.1.1 为什么采用"固定底盘+臂伸缩"战术

**传统方案（底盘移动）**：
- 底盘依次移动到1号→2号→3号圆环上方
- 每次移动需要里程计+IBVS对位，累计时间 ~15s
- 3次移动累积误差叠加

**优化方案（固定底盘+臂伸缩）**：
- ✅ 底盘只需到达**一次**（2号圆环上方）
- ✅ 偏摆臂伸缩+旋转覆盖1/2/3号圆环
- ✅ 单次操作时间 ~5s，总时间节省 ~10s
- ✅ 底盘不动，累积误差最小

### 6.1.2 几何约束

```
俯视图（暂存区580mm宽，3个圆环）：

    1号圆环 ●────────── 2号圆环 ●────────── 3号圆环 ●
    (X₁,Y₁)  ←193mm→   (X₂,Y₂)  ←193mm→   (X₃,Y₃)
                            ↑
                        车体中心
                    （底盘停在此）
                            
    偏摆臂伸缩范围：±200mm（覆盖193mm间距）
    旋转底座角度：0°（2号）、-15°（1号）、+15°（3号）
```

**关键参数**：
- 圆环间距：580mm / 3 ≈ **193mm**
- 偏摆臂伸缩行程：**±200mm**（留7mm余量）
- 旋转底座角度：**±15°**（根据实际布局标定）
- 末端定位精度：**±1mm**（配合IBVS）

---

## 6.2 偏摆臂运动学建模

### 6.2.1 坐标系定义

```
车体坐标系 {B}：
    原点：底盘几何中心
    x_b：车头正前
    y_b：车体正左
    z_b：朝上

偏摆臂坐标系 {A}：
    原点：旋转底座中心（距车体中心高度 h_base）
    x_a：臂伸出方向（初始与 x_b 对齐）
    θ_yaw：绕 z_b 旋转角度（逆时针为正）
    L_ext：伸缩长度（0 = 完全收回）
```

### 6.2.2 正运动学（FK）

给定 $(θ_{yaw}, L_{ext}, Z)$，求末端在车体系的位置：

$$
\begin{bmatrix} x_e \\ y_e \\ z_e \end{bmatrix}
=
\begin{bmatrix}
L_{ext} \cos\theta_{yaw} \\
L_{ext} \sin\theta_{yaw} \\
h_{base} + Z
\end{bmatrix}
\tag{6.1}
$$

其中：
- $h_{base}$ = 旋转底座高度（约50mm）
- $Z$ = 升降柱相对底座的高度（0~200mm）

### 6.2.3 逆运动学（IK）

给定目标圆环在车体系的位置 $(x_t, y_t, z_t)$，求关节角度：

$$
\boxed{
\begin{aligned}
\theta_{yaw} &= \mathrm{atan2}(y_t,\; x_t) \\
L_{ext} &= \sqrt{x_t^2 + y_t^2} \\
Z &= z_t - h_{base}
\end{aligned}
}
\tag{6.2}
$$

**约束检查**：
- $|L_{ext}| \leq 200$ mm（伸缩行程限制）
- $|\theta_{yaw}| \leq 90°$（避免线缆扭转）
- $0 \leq Z \leq 200$ mm（升降柱行程）

---

## 6.3 圆环映射表（赛前标定）

### 6.3.1 标定流程

**步骤1：底盘粗到位**
- 用里程计移动到暂存区中心（2号圆环上方）
- 位置误差 ±50mm（粗到位即可）

**步骤2：视觉精确标定**
- 树莓派相机拍摄暂存区全景
- HoughCircles检测3个圆环中心
- 建立映射表：`ring_id → (x_ring, y_ring)`

**步骤3：IK验证**
- 对每个圆环计算 $(θ_{yaw}, L_{ext})$
- 检查是否在约束范围内
- 记录到配置文件

### 6.3.2 映射表数据结构

```c
/* STM32端：圆环映射表 */
typedef struct {
    uint8_t  ring_id;        // 1/2/3
    float    x_body;         // 车体系X坐标 (mm)
    float    y_body;         // 车体系Y坐标 (mm)
    float    theta_yaw;      // 旋转角度 (rad)
    float    L_ext;          // 伸缩长度 (mm)
} RingMap_t;

RingMap_t g_ring_map[3] = {
    {1, -10.0f, -193.0f, -1.52f, 193.3f},  // 1号圆环（左）
    {2,   0.0f,    0.0f,  0.00f,   0.0f},  // 2号圆环（中）
    {3,  10.0f,  193.0f,  1.52f, 193.3f}   // 3号圆环（右）
};
```

---

## 6.4 解耦控制策略

### 6.4.1 控制优先级

**原则**：先旋转、再伸缩、最后下降

```
阶段1：旋转底座到位
    θ_yaw: 0° → target_yaw
    L_ext: 保持当前值
    Z: 保持安全高度（200mm）
    
阶段2：伸缩臂展开
    θ_yaw: 锁定
    L_ext: 0 → target_L
    Z: 保持200mm
    
阶段3：IBVS精对位
    θ_yaw: 微调（±2°）
    L_ext: 微调（±5mm）
    Z: 保持200mm
    
阶段4：下降放置
    θ_yaw: 锁定
    L_ext: 锁定
    Z: 200mm → 接触检测
```

### 6.4.2 为什么要解耦

**反例（同时动作）**：
- 旋转+伸缩同时进行 → 末端轨迹为螺旋线
- 视觉伺服无法收敛（目标在画面中旋转）
- 机械应力叠加，挠度增大

**正确做法（串行）**：
- 每个自由度独立到位 → 末端轨迹可预测
- IBVS只需修正最后的残差
- 机械应力分离，精度更高

---

## 6.5 控制律实现

### 6.5.1 旋转底座PID

```c
/* 旋转底座控制（舵机/步进） */
float Yaw_PID_Update(float target_yaw, float current_yaw, float dt)
{
    static float integral = 0.0f;
    static float last_error = 0.0f;
    
    float error = target_yaw - current_yaw;
    
    // 角度归一化到 [-π, π]
    while (error >  M_PI) error -= 2*M_PI;
    while (error < -M_PI) error += 2*M_PI;
    
    integral += error * dt;
    integral = CLAMP(integral, -0.5f, 0.5f);  // 抗积分饱和
    
    float derivative = (error - last_error) / dt;
    last_error = error;
    
    float output = Kp_yaw * error + Ki_yaw * integral + Kd_yaw * derivative;
    
    return CLAMP(output, -MAX_YAW_SPEED, MAX_YAW_SPEED);
}
```

**参数推荐**：
- $K_p = 3.0$ rad/(rad·s)
- $K_i = 0.5$ rad/(rad·s²)
- $K_d = 0.1$ rad·s/rad
- 最大角速度：30°/s（避免甩动）

### 6.5.2 伸缩臂位置控制

```c
/* 伸缩臂控制（步进电机+丝杆/同步带） */
void Extension_MoveTo(float target_mm)
{
    float current_mm = Encoder_GetPosition();  // 读取编码器
    float error = target_mm - current_mm;
    
    if (fabsf(error) < 1.0f) {  // 到位阈值 1mm
        Motor_Stop();
        return;
    }
    
    // 梯形速度规划
    float v_max = 200.0f;  // mm/s
    float a_max = 500.0f;  // mm/s²
    
    float v_cmd = Trapezoidal_Profile(error, v_max, a_max);
    Motor_SetSpeed(v_cmd);
}
```

---

## 6.6 末端补偿与误差修正

### 6.6.1 挠度补偿

伸缩臂完全伸出时，末端挠度：

$$
\delta = \frac{F \cdot L^3}{3 E I}
\tag{6.3}
$$

代入参数（100g负载，200mm悬臂，铝型材）：
- $\delta \approx 0.8$ mm

**补偿策略**：
```c
float Compensate_Deflection(float L_ext, float load_g)
{
    // 经验公式（实测标定）
    float delta_mm = 0.00002f * L_ext * L_ext * load_g;
    return delta_mm;
}
```

### 6.6.2 IBVS残差修正

即使有挠度补偿，仍需IBVS最后修正：

```python
# Pi端：IBVS修正（只修正平移，不修正旋转）
def ibvs_correction(du, dv):
    # 像素误差 → 车体系速度
    vx = -lambda_ibvs * (Z/f) * dv
    vy = -lambda_ibvs * (Z/f) * (-du)
    
    # 转换为关节空间
    delta_L = vx * cos(theta_yaw) + vy * sin(theta_yaw)
    delta_yaw = (-vx * sin(theta_yaw) + vy * cos(theta_yaw)) / L_ext
    
    return delta_L, delta_yaw
```

---

## 6.7 完整操作时序

```
T=0s    底盘到达2号圆环上方（粗到位±50mm）
T=0.5s  视觉标定3个圆环位置 → 建立映射表
T=1.0s  【操作1号圆环】
        - 旋转底座：0° → -15° (0.5s)
        - 伸缩臂：0 → 193mm (1.0s)
        - IBVS对位：±1mm (1.5s)
        - 下降放置 (2.0s)
        - 收回：193mm → 0 (1.0s)
T=7.0s  【操作2号圆环】
        - 旋转底座：-15° → 0° (0.5s)
        - 伸缩臂：已在0位置
        - IBVS对位 (1.5s)
        - 下降放置 (2.0s)
T=12.0s 【操作3号圆环】
        - 旋转底座：0° → +15° (0.5s)
        - 伸缩臂：0 → 193mm (1.0s)
        - IBVS对位 (1.5s)
        - 下降放置 (2.0s)
        - 收回 (1.0s)
─────────────────────────────────────
总耗时：~17s（含3次放置）
对比传统方案（底盘移动3次）：~25s
节省时间：~8s
```

---

## 6.8 故障处理

| 故障 | 检测 | 恢复 |
|------|------|------|
| 伸缩臂卡死 | 电机电流突增 | 回退10mm重试 |
| 旋转底座超限 | 限位开关触发 | 紧急停止+报警 |
| IBVS不收敛 | 3s超时 | 退回粗到位重试 |
| 挠度超预期 | 视觉检测偏差>3mm | 增大补偿系数 |

---

## 6.9 与底盘横移的对比分析

### 6.9.1 方案对比

| 维度 | 底盘横移方案 | 偏摆臂伸缩方案（本方案） |
| --- | --- | --- |
| 操作时间 | 3次移动×5s = 15s | 3次伸缩×5s = 15s（但无需重新对位） |
| 累积误差 | 3次里程计累积 | 1次粗到位+3次臂伸缩 |
| 精度 | 每次±2mm | 首次±1mm，后续±0.5mm |
| 能耗 | 高（整车移动） | 低（仅臂移动） |
| 机械复杂度 | 低 | 中（需伸缩机构） |
| 推荐场景 | 圆环间距>300mm | 圆环间距<250mm（本赛题） |

### 6.9.2 混合策略（最优）

**建议采用混合策略**：
- **暂存区/粗加工区**（3圆环并列，间距193mm）：用偏摆臂伸缩
- **原料区转盘**（单点抓取）：底盘直接对位
- **启停区**（单点）：底盘直接对位

---

## 6.10 验收测试

| 测试项 | 目标 | 验收标准 |
|--------|------|----------|
| 伸缩精度 | ±1mm | 千分表测量，50次重复定位 |
| 旋转精度 | ±0.5° | 编码器反馈，50次重复 |
| 末端挠度 | ≤0.8mm | 100g负载，200mm伸出 |
| 单次操作时间 | ≤5s | 从收回到放置完成 |
| 连续操作稳定性 | 100次无故障 | 3圆环循环操作 |
| IBVS收敛率 | ≥95% | 3s内收敛到±1mm |

---

## 6.11 代码集成示例

```c
/* STM32端：完整操作流程 */
void Place_To_Ring(uint8_t ring_id, float z_target)
{
    // 1. 查表获取目标位置
    RingMap_t* ring = &g_ring_map[ring_id - 1];

    // 2. 阶段1：旋转到位
    Yaw_MoveTo(ring->theta_yaw);
    while (!Yaw_IsAtPosition()) vTaskDelay(10);

    // 3. 阶段2：伸缩到位
    Extension_MoveTo(ring->L_ext);
    while (!Extension_IsAtPosition()) vTaskDelay(10);

    // 4. 阶段3：IBVS精对位
    Send_To_Pi("START_IBVS");
    uint32_t timeout = xTaskGetTickCount() + pdMS_TO_TICKS(3000);
    while (!IBVS_Converged()) {
        if (xTaskGetTickCount() > timeout) {
            Send_To_Pi("IBVS_TIMEOUT");
            return;
        }
        vTaskDelay(10);
    }

    // 5. 阶段4：下降放置
    Z_MoveTo_WithForce(z_target);
    Gripper_Open();
    vTaskDelay(50);

    // 6. 收回
    Z_MoveTo(200.0f);
    Extension_MoveTo(0.0f);
    Yaw_MoveTo(0.0f);
}
```

---

下一步：返回 [`README.md`](../README.md) 查看完整放置流程。
