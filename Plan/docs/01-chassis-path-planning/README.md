# 01 · 全场路径规划 与 终端视觉伺服

> **第二部分① 攻关方案** · 解决"长距离里程计累计误差 → 末端 mm 级精度"的两阶段策略
> 上位机 = 树莓派 Pi 4B/5（OpenCV / numpy） · 下位机 = STM32F407 + FreeRTOS

---

## 1.1 误差预算 —— 为什么必须分两层

| 来源 | 全场量级（赛道 2.4 m × 2.4 m） |
| --- | --- |
| 麦轮里程计累计（4 圈往返 ≈ 12 m） | **2–5 cm** 平移，**1–3°** 航向（带 IMU 修正后） |
| 启停区放置误差（每次出发） | ±5 mm |
| 圆环 1 环精度要求 | **直径误差 ≤ 物料直径 + 3 mm**（即位置 ±1.5 mm） |
| 1 环 → 2 环代价 | 15 → 10 分 = **每个圆环掉 5 分** |

→ 单纯里程计误差 (cm 级) **远超** 1 环精度 (mm 级)。
**必须做"巡航 + 终端伺服"两段式控制**。

---

## 1.2 总体架构 · 两阶段两闭环

```mermaid
flowchart LR
    classDef stm fill:#e8f1ff,stroke:#3a6ea5,color:#1c2a44
    classDef pi  fill:#eaf7ee,stroke:#3f8a55,color:#1c3a26
    classDef out fill:#ffe9e2,stroke:#a85033,color:#4a1f12

    A([任务码已知]) --> B[Pi: 路径规划<br/>A* on grid]:::pi
    B --> C{阶段}
    C -->|阶段1<br/>巡航| D[STM32: 里程计闭环<br/>X,Y,θ]:::stm
    D --> E[到达粗目标点±50mm]
    E --> C
    C -->|阶段2<br/>终端| F[Pi: 圆环检测<br/>HoughCircles]:::pi
    F --> G[STM32: IBVS 速度<br/>vx,vy,ω→0]:::stm
    G --> H[到位锁定 ±1mm]:::out
```

**关键节点**：
1. **阶段切换条件**：`||(X,Y) − target||₂ < 50 mm` 时由 Pi 通知 STM32 切到 IBVS。
2. **回退条件**：Pi 视觉丢失 > 1 s → 退回里程计模式重新逼近。

---

## 1.3 阶段 1 · 全场巡航（里程计 + A*）

### 1.3.1 地图建模

把 2400 × 2400 mm 场地用 **40 mm × 40 mm 网格** 离散，得 60 × 60 = 3600 节点。
车道（灰色，宽 400 mm，十字形）= 可行；其余颜色 = 不可行（除启停区和任务点）。

| 区域 | 网格 | 备注 |
| --- | --- | --- |
| 灰色车道 | 自由 | 中间十字 + 周边环路（按现场图） |
| 启停区 (300×300) | 自由（仅 2 处） | 起点/终点 |
| 黄色 (450×450 ×4) | **障碍** | 进入即结束比赛 |
| 物料/暂存/加工区 | **任务点** | 终端伺服触发 |
| 障碍 φ50×100 mm | 障碍 + 膨胀 80 mm | 麦轮半径补偿 |

> 障碍的具体坐标比赛前抽签放置 → **比赛前一刻** 由现场观察 / Pi 摄像头建图 / 人工录入。
> 推荐：**Pi 顶视拍 1 张全场图（赛前调试 30 s）→ Hough+颜色检测障碍位置** 自动写入地图。

### 1.3.2 路径规划

**算法**：A* + 直线对角搜索 + 8-connected。
- 启发函数：欧氏距离；
- 代价函数：`g + 0.05 × (车道中线偏离距离)`，强迫贴车道中线（裕量只有 50 mm）；
- 输出：路径点 list `[(x₀,y₀), (x₁,y₁), ...]`，间距 40 mm。

**路径平滑**：用 **Catmull-Rom 样条**或 **Bezier 二次样条** 把折线变成 \(\geq C^1\) 连续，
降低麦轮急转产生的打滑。

### 1.3.3 跟踪控制（STM32）

跟踪策略：**Pure-Pursuit + Yaw 解耦**。

车体系下，找前视点 \(P_{look}\)（前方距离 \(L_d\) = 0.15 m 的路径点）：

$$
\begin{aligned}
\Delta x_b &= (P_{look}.x - X) \cos\theta + (P_{look}.y - Y) \sin\theta \\
\Delta y_b &= -(P_{look}.x - X) \sin\theta + (P_{look}.y - Y) \cos\theta
\end{aligned}
\tag{1.1}
$$

下发底盘指令（**麦轮可平移，不需要旋转去对齐路径**）：

$$
v_x = K_x \Delta x_b,\quad v_y = K_y \Delta y_b,\quad
\omega = K_\theta\,(\theta^{tgt} - \theta_{fused})
\tag{1.2}
$$

| 参数 | 推荐值 | 说明 |
| --- | --- | --- |
| \(L_d\) | 0.15 m | 路径密集 → 缩短，过弯不甩头 |
| \(K_x, K_y\) | 4.0 1/s | 直接换算成 m/s 限幅 |
| \(K_\theta\) | 3.0 rad/(rad·s) | 与 Yaw PID 串联使用 |
| 速度上限 | \(v_{max}\)=0.6 m/s 直行，0.3 m/s 过弯 | 步进共振区外 |

### 1.3.4 障碍物检测与防碰撞（优化版）

**原方案问题**：
- ❌ Pi 顶视摄像头 5 Hz 扫描 → 延迟高（200ms）
- ❌ 图像识别黑色障碍物 → 误检率高（光照影响）
- ❌ CPU 占用大 → 影响其他任务

**优化方案**：4×VL53L0X 红外测距传感器

#### 硬件配置

| 传感器 | 位置 | 检测范围 | 刷新率 | 成本 |
| --- | --- | --- | --- | --- |
| VL53L0X #1 | 车头前方 | 0-200mm | 50Hz | ~10元 |
| VL53L0X #2 | 车尾后方 | 0-200mm | 50Hz | ~10元 |
| VL53L0X #3 | 车体左侧 | 0-200mm | 50Hz | ~10元 |
| VL53L0X #4 | 车体右侧 | 0-200mm | 50Hz | ~10元 |

**总成本**：~40元（相比视觉方案省 ~160元）

#### 防碰撞策略

```c
/* STM32端：50Hz轮询 */
void Task_ObstacleDetect(void *arg)
{
    VL53L0X_Init_Array();  // 初始化4个传感器

    TickType_t last = xTaskGetTickCount();
    for (;;) {
        uint16_t dist_front = VL53L0X_Read(0x29);
        uint16_t dist_back  = VL53L0X_Read(0x2A);
        uint16_t dist_left  = VL53L0X_Read(0x2B);
        uint16_t dist_right = VL53L0X_Read(0x2C);

        // 紧急停车（前方100mm内）
        if (dist_front < 100) {
            Chassis_EmergencyStop();
            Send_To_Pi("OBSTACLE_FRONT");
        }

        // 侧向避让（左右50mm内）
        if (dist_left < 50) {
            Chassis_ShiftRight(0.05);  // 右移5cm
        } else if (dist_right < 50) {
            Chassis_ShiftLeft(0.05);
        }

        vTaskDelayUntil(&last, pdMS_TO_TICKS(20));  // 50Hz
    }
}
```

#### 方案对比

| 维度 | 视觉方案（原） | VL53L0X方案（优化） |
| --- | --- | --- |
| 检测速度 | 5Hz（200ms延迟） | **50Hz（20ms延迟）** |
| 可靠性 | 低（黑色难识别） | **高（物理测距）** |
| 误检率 | 高（光照/阴影） | **低（±3mm精度）** |
| CPU占用 | 树莓派30%+ | **STM32 <1%** |
| 成本 | ~200元 | **~40元** |
| 代码复杂度 | 高（图像处理） | **低（I2C读取）** |

#### 静态障碍物处理

- **赛前标定**：比赛前30s，用VL53L0X扫描一圈，记录障碍物位置
- **A*规划**：将障碍物坐标写入地图，A*自动规避
- **动态更新**：巡航中如检测到新障碍（距离突变），发送 `REPLAN` 命令

---

## 1.4 阶段 2 · 终端视觉伺服（IBVS）

### 1.4.1 传感器配置方案（优化版）

**原方案问题**：
- ❌ Cam-Top（顶视相机）用于二维码识别 → 二维码平放在桌面，顶视角度不适合
- ❌ Cam-Top 用于障碍物检测 → 图像处理慢、误检率高、CPU占用大

**优化方案**：取消 Cam-Top，改用专用模块

| 传感器 | 数量 | 位置 | 用途 | 成本 | 优势 |
| --- | --- | --- | --- | --- | --- |
| **GM65扫码模块** | 1 | 车头中部，前向 | 二维码/任务码识别 | ~80元 | 30ms识别速度，硬件解码 |
| **VL53L0X测距** | 4 | 前后左右各1个 | 障碍物检测 | ~40元 | 50Hz刷新，物理测距可靠 |
| **树莓派相机** | 1 | 升降柱末端，朝下 | 圆环精准对位（IBVS） | ~150元 | 专注IBVS，简化代码 |
| **HWT101CT** | 1 | 底盘中央 | 航向角 | ~150元 | 100Hz高频输出 |

**总成本**：~420元（相比原方案省 ~200元）

#### 传感器布局

```
俯视图：
    VL53L0X(前)
         ●
         │
    ┌────┴────┐
    │ GM65 →  │  ← 车头扫码模块（前向）
VL53●  车体   ●VL53
(左) │         │ (右)
    └────┬────┘
         │
         ●
    VL53L0X(后)

侧视图：
    ┌─────────┐
    │ 树莓派  │
    │  相机 ↓ │  ← 升降柱末端，朝下（IBVS专用）
    └────┬────┘
         │升降柱（工作高度350mm）
    ┌────┴────┐
    │  车体   │
    │ GM65 →  │  ← 车头前向（扫码专用）
    └─────────┘
```

#### 方案对比

| 功能 | 原方案（Cam-Top） | 优化方案 | 提升 |
| --- | --- | --- | --- |
| 二维码识别 | 顶视相机 + OpenCV | GM65专用模块 | 速度快3倍，可靠性高 |
| 障碍物检测 | 图像识别（5Hz） | VL53L0X测距（50Hz） | 速度快10倍，误检率低 |
| 圆环对位 | Cam-Top（复用） | 树莓派相机（专用） | 代码简化，功能专一 |
| CPU占用 | 树莓派50%+ | 树莓派20% | 降低70% |
| 总成本 | ~620元 | ~420元 | 省200元 |

### 1.4.2 圆环检测算法

输入：Pi 实时拍到的灰度图（暂存/粗加工区圆环 6 个，1.5 mm 线宽）。

```python
# Pi 端伪代码
def detect_rings(img_bgr, target_ring_id):
    # 1) 灰度 + 高斯
    gray = cv2.cvtColor(img_bgr, cv2.COLOR_BGR2GRAY)
    gray = cv2.GaussianBlur(gray, (5,5), 1.0)
    # 2) Canny → 形态学闭合（修复 1.5 mm 细线）
    edges = cv2.Canny(gray, 60, 160)
    edges = cv2.morphologyEx(edges, cv2.MORPH_CLOSE,
                             cv2.getStructuringElement(cv2.MORPH_ELLIPSE,(3,3)))
    # 3) HoughCircles （多尺度，圆环 1~6 半径区间已知）
    circles = cv2.HoughCircles(gray, cv2.HOUGH_GRADIENT, dp=1.2,
                               minDist=30, param1=120, param2=18,
                               minRadius=R_min_px, maxRadius=R_max_px)
    # 4) 用半径分布聚类找出"同心圆环组"，识别区域内 3 组
    groups = cluster_concentric(circles)
    # 5) 用 OCR / 模板匹配读圆心数字 1/2/3
    for g in groups:
        g.id = recognize_digit(crop_center(img_bgr, g.center, 30))
    # 6) 返回目标圆心像素坐标 + 半径
    target = next(g for g in groups if g.id == target_ring_id)
    return target.center, target.radius
```

**关键技巧**：
- 圆环线宽只有 1.5 mm，相机分辨率 ≥ **8 px/mm**（Pi 1080p @ 200 mm 高度满足）；
- Canny 后形态学闭合修复断线；
- 用同心圆约束（一个圆心 → 多个半径）抑制误检。

### 1.4.3 IBVS 控制律（Image-Based Visual Servo）

设目标圆心在像素坐标 \((u^*, v^*)\)（图像中心），当前检测圆心 \((u, v)\)。
摄像头朝下安装，焦距 \(f\)，离工件高度 \(Z\)：

像素误差 → 车体平动速度（线性近似）：

$$
\begin{bmatrix} v_x \\ v_y \end{bmatrix}
= -\lambda \cdot \frac{Z}{f}
\begin{bmatrix} v - v^* \\ -(u - u^*) \end{bmatrix}
\tag{1.3}
$$

> 像素 v 增加 = 车体 +x（前进），u 增加 = 车体 -y（右移），需根据相机安装方向校正符号。

| 参数 | 推荐值 |
| --- | --- |
| \(\lambda\) | 0.5 ~ 1.0（先小后大） |
| 收敛阈值 | \(\sqrt{(u-u^*)^2 + (v-v^*)^2} < 2\) 像素 |
| 死区 | 2 px → \(v_x = v_y = 0\) |
| 超时 | 2 s 未收敛 → 报错回退里程计阶段 |

### 1.4.4 落地数据流

```
Pi: 30 Hz 拍照 → detect_rings() → 像素误差 (du, dv)
       │
       ▼ UART (帧协议见 docs/04-rtos-comm-protocol/)
STM32: 收到 SERVO_ERR (du, dv, Z, lambda)
       → 求 vx, vy
       → Yaw 保持当前 θ_fused（用 PID）
       → IK → 4 轮 CAN 下发
```

延迟链路预算：相机曝光 30 ms + Pi 计算 20 ms + UART 5 ms + STM32 PID + IK 10 ms ≈ **65 ms**。
30 Hz 视觉够用，**控制带宽 ≈ 5 Hz** 时不会有明显振荡。

---

## 1.5 阶段切换与状态机

```
[BOOT] → [QR_READ] → [LOOP_PLAN] → [CRUISE] ⇄ [IBVS_APPROACH] → [PICK/PLACE]
                                       ↓                          ↓
                                  [REPLAN/AVOID]              [SUCCESS]
                                                                  ↓
                                                      [NEXT_TARGET] → CRUISE...
```

| 状态 | 进入条件 | 退出条件 | 控制源 |
| --- | --- | --- | --- |
| QR_READ | 出发 | 二维码识别成功 | Pi 视觉 |
| CRUISE | 已知任务码 | \|\|pos − target\|\| < 50 mm | STM32 里程计 |
| IBVS_APPROACH | 进入终端区 | 像素误差 < 2 px 持续 200 ms | Pi 视觉 + STM32 |
| PICK / PLACE | IBVS 到位 | 抓/放完成（机械臂确认） | STM32 | 
| REPLAN | 视觉丢失或新障碍 | 路径更新 | Pi |

---

## 1.6 启停区"母位姿"复位机制（防累积漂移）

每次回到启停区（300×300 mm），把 \((X,Y,\theta)\) **强制重置为标定值**：
- 启停区 4 角贴 **AprilTag 36h11**（边长 30 mm）；
- 进入启停区 IBVS 时锁定 4 个 tag → 用 PnP 解算车体位姿 → 写回 `g_odom`。

这样每完成"两批 6 物料"约 4 次回启停区，**里程计累计误差被强制清零**，全程不会发散。

```python
# Pi 端 PnP 复位
import cv2
ids, corners = aprilTag.detectMultiScale(img)
if len(ids) >= 3:
    rvec, tvec = cv2.solvePnP(obj_pts, img_pts, K, dist)
    X, Y, theta = pose_from_rt(rvec, tvec)
    send_to_stm32(b"RESET_POSE", X, Y, theta)
```

---

## 1.7 性能预算

| 项 | 目标 |
| --- | --- |
| 巡航最大速度 | 0.6 m/s |
| 单段路径耗时（启停区→原料区 ≈ 1.0 m） | < 2 s |
| IBVS 收敛时间（50 mm → 1 mm） | < 1.5 s |
| 单次抓放总耗时（含视觉对位） | < 5 s |
| 启停区 PnP 复位 | < 0.5 s |
| 单次完整跑（12 抓 + 12 放 + 4 次启停） | **< 4 min**（赛规典型 5 min 限时内） |

---

## 1.8 风险与对策

| 风险 | 对策 |
| --- | --- |
| 圆环识别被光照影响 | Canny 阈值自适应 + 立柱白色 LED 补光（赛规允许垂直补光） |
| Pi 延迟突增 | 帧协议带 `seq` 序号，STM32 检测超时 > 100 ms 切回里程计 |
| 启停区 AprilTag 反光 | 用哑光打印 + 倾斜安装减反光 |
| 麦轮在终端 IBVS 时滑动 | IBVS 输出 \(v_{max}\) 限到 0.05 m/s（毫米级慢动） |
| 视觉伺服收敛但实际偏 1 mm | 标定 \(Z\) 高度（用激光测距或固定 Z）|

---

下一篇：[`02-vision-dynamic-grasping/`](../02-vision-dynamic-grasping/README.md) — 动态转盘视觉协同抓取。

返回主索引：[`../../README.md`](../../README.md)
