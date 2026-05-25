# 02 · 动态转盘视觉协同抓取（核心攻关 ②）

> 解决 **6–10 s/圈、120° 三物料、停止位有误差** 的转盘抓取
> 关键词：**几何模型 + 角速度估计 + 提前量预测 + 抓取窗口**

---

## 2.1 赛规要素回顾

| 项 | 数值 | 影响 |
| --- | --- | --- |
| 转盘 | 直径 **300 mm**，总高 80–100 mm | 顶视相机距盘面 ≥ 200 mm |
| 物料 | 中线呈 **120°** 均布，3 个/批 | 抓取顺序由任务码定 |
| 旋转速度 | **6–10 s/圈** 匀速（0.628–1.047 rad/s） | 抓取窗 ≈ 物料周长 / 速度 |
| 停止位置 | 转盘可能 **匀速 + 偶停**（"每转停留次数和时间以现场为准"） | 不能假设静止抓取 |
| 转向 | **随机**（顺时针 / 逆时针） | 实时检测，不预设 |

> 关键观察：**赛规允许"每转停留"**。意味着可能出现两种工况：
> A. 持续匀速旋转 → 必须做动态抓取；
> B. 匀速 + 周期性短停 → **优先抓"停止瞬间"**，失败再降级到动态。
>
> 我们的策略 = **A 兜底 + B 优先**：先观察转盘是否有规律性停顿，有则等停止抓；无则全程动抓。

---

## 2.2 几何与坐标系

### 2.2.1 顶视相机坐标系定义

```
       y_b (车体左)
        ↑
        │
  ──────┼──────→ x_b (车体前)
        │
        ↓ 安装高度 H_cam (≈ 350 mm 工作态)
   [Top Camera]
        │ 朝下俯视
        ▼
   ┌──────────────┐
   │ 转盘 φ300    │   ← 物料中心圆 r_obj ≈ 110 mm
   │   ●  (1)     │   ← 物料 ●  (中心距盘心)
   │ ●     ●(3)   │
   │   (2)        │
   └──────────────┘
```

**已知量**：
- 摄像头高度 \(H_{cam}\) 从底盘量起 ≈ 350 mm（工作态升降柱抬起）；
- 摄像头光轴垂直向下，焦距 \(f\) 标定后已知；
- 转盘顶面到地面 ≈ 100 mm；
- 摄像头到转盘面距离 \(Z = H_{cam} - 100 \approx 250\) mm；
- 像素 → 物理：\(s = Z / f\) (m/px)。

### 2.2.2 物料圆心轨迹

3 个物料中心位于半径 \(r_{obj}\) 的圆上，初始相位差 \(120°\)。
设盘心在像素 \((u_c, v_c)\)，第 \(i\) 个物料像素位置：

$$
\begin{aligned}
u_i(t) &= u_c + r_{obj}^{px}\,\cos(\omega t + \varphi_i) \\
v_i(t) &= v_c + r_{obj}^{px}\,\sin(\omega t + \varphi_i)
\end{aligned}
\tag{2.1}
$$

其中 \(\varphi_i = \varphi_0 + i \cdot 2\pi/3\)，\(\omega\) 为转盘角速度（带符号，正逆向用符号区分）。

---

## 2.3 视觉处理 Pipeline（Pi 端）

```mermaid
flowchart LR
    classDef step fill:#eaf7ee,stroke:#3f8a55,color:#1c3a26
    A[Pi 顶视相机<br/>30~60 fps]:::step --> B[去畸变 + ROI 裁剪]:::step
    B --> C[盘心检测<br/>HoughCircles φ300]:::step
    C --> D[物料检测<br/>HSV 颜色分割 + 连通域]:::step
    D --> E[物料中心 u_i,v_i<br/>+ 颜色标签]:::step
    E --> F[圆心拟合 ω 估计<br/>最小二乘 + Kalman]:::step
    F --> G[抓取窗预测<br/>t_grasp = t_now + Δt_lead]:::step
    G --> H[向 STM32 发<br/>GRASP@(x,y,t)]:::step
```

### 2.3.1 盘心检测

转盘 φ300 是稳定标识，先一次性检出后只在 ROI 内更新：

```python
circles = cv2.HoughCircles(gray, cv2.HOUGH_GRADIENT, 1.2,
                           minDist=200, param1=120, param2=30,
                           minRadius=int(150*scale_px_per_mm)*0.9,
                           maxRadius=int(150*scale_px_per_mm)*1.1)
disk_center = circles[0]   # (u_c, v_c, R_disk)
```

### 2.3.2 物料检测（颜色 + 形状双验证）

- **HSV 阈值**：6 色（红 H≈0/180, 黄 H≈30, 蓝 H≈110, 绿 H≈60, 黑 V低, 浅蓝 H≈100 S 低）；
- 用 `cv2.inRange` + 形态学开运算去噪；
- `cv2.connectedComponentsWithStats` 找连通域，按面积过滤（物料 80 mm × 8 px/mm ≈ 64 px ⇒ 面积 \~ 3000 px²）；
- 输出 `[(u_i, v_i, color_id, area_i)]`。

> 比赛物料"现场可能有色差" → **赛前 30 s 调试时拍照取每色 HSV 中值 + ±15 阈值** 写入参数文件。

### 2.3.3 物料 → 极坐标

转换到以盘心为原点：

$$
r_i = \sqrt{(u_i - u_c)^2 + (v_i - v_c)^2},\quad
\alpha_i = \mathrm{atan2}(v_i - v_c,\; u_i - u_c)
\tag{2.2}
$$

正常 \(r_i \approx r_{obj}^{px}\)，三个物料 \(\alpha\) 应间隔约 120°。
**核心观察量**：每帧记录 3 个物料的角度 \(\{\alpha_i\}\)，用于估角速度。

---

## 2.4 角速度 \(\omega\) 在线估计

### 2.4.1 暴力法（不推荐）：直接差分

\(\hat\omega = (\alpha[k] - \alpha[k-1]) / \Delta t\)，用单帧极易受抖动影响。

### 2.4.2 推荐：**多目标加权 + 一阶 Kalman**

每帧得到 3 个目标的 \(\alpha\) 增量 → 取中位数（抗一物料丢失） → 输入 Kalman 滤波器。

**状态**：\(x = [\alpha_0, \omega]^T\)（取一个参考物料的相位 + 角速度）
**预测**：

$$
\begin{bmatrix}\alpha_0 \\ \omega\end{bmatrix}_{k+1}
=
\begin{bmatrix}1 & \Delta t \\ 0 & 1\end{bmatrix}
\begin{bmatrix}\alpha_0 \\ \omega\end{bmatrix}_k
$$

**观测**：\(z_k = \alpha_0\) 测量值（用 3 物料中位数推算）；\(H = [1, 0]\)。

```python
class TurntableKF:
    def __init__(self, dt):
        self.x = np.zeros(2);  self.P = np.eye(2)*1.0
        self.F = np.array([[1,dt],[0,1]])
        self.H = np.array([[1.0, 0.0]])
        self.Q = np.array([[1e-4, 0],[0, 1e-3]])  # 过程噪声
        self.R = np.array([[5e-3]])               # 测量噪声 ~0.07rad
    def step(self, alpha_meas):
        # 预测
        self.x = self.F @ self.x
        self.P = self.F @ self.P @ self.F.T + self.Q
        # 角度展开：把 alpha_meas 展开到接近 self.x[0] 的分支
        alpha_meas = unwrap_to(self.x[0], alpha_meas)
        # 更新
        y = alpha_meas - (self.H @ self.x)[0]
        S = (self.H @ self.P @ self.H.T + self.R)[0,0]
        K = (self.P @ self.H.T) / S
        self.x = self.x + K.flatten()*y
        self.P = (np.eye(2) - np.outer(K, self.H)) @ self.P
        return self.x[1]   # ω 估计
```

| 参数 | 推荐 |
| --- | --- |
| \(\Delta t\) | 1/30 s（30 fps） |
| Q (角速度) | 1e-3 rad²/s²（缓变） |
| R | 0.07 rad ≈ 4° 单帧测量误差 |
| 收敛时间 | < 1 s 即可稳定（前 30 帧丢弃） |

### 2.4.3 停顿检测

若连续 N 帧 \(|\hat\omega| < 0.05\) rad/s（≈ 0.8°/s），认为转盘**停顿**：
- 触发"等停抓取"分支：\(t_{lead}\) 设为 0，立即抓取当前物料位置；
- 同时启动定时器，若 \(\omega\) 又恢复 → 切回动态分支。

---

## 2.5 提前量 \(\Delta t_{lead}\) —— 核心计算

抓取从指令下发到末端到位的链路延迟：

$$
\Delta t_{lead} = t_{cmd \to STM32} + t_{plan} + t_{Z\,down} + t_{gripper\,close} + t_{margin}
\tag{2.3}
$$

| 分量 | 估计值 | 来源 |
| --- | --- | --- |
| Pi → STM32 UART | 5 ms | 帧协议 |
| STM32 路径规划 | 10 ms | 实时计算 |
| 升降柱 Z 下降 100 mm | **300–500 ms** | 升降速度 200–300 mm/s |
| 偏摆臂角度调整 | 100–200 ms | 舵机阶跃响应 |
| 平移到对位（若需） | 0–200 ms | IBVS 收敛 |
| 手爪夹紧 | 100 ms | 舵机 9 g |
| 安全余量 | **100 ms** | 比赛波动 |
| **总计** | **620–1100 ms** | 取 **0.85 s 标称值** |

**实测标定**：用 LED + 高速相机录制"指令发出 → 手爪闭合"时间，取均值作为 \(\Delta t_{lead}\)。
强烈建议每天比赛前重新标定一次（电池电压会影响舵机响应）。

### 2.5.1 抓取相位预测

设当前时间 \(t_0\)，目标物料 \(i^*\) 当前角度 \(\alpha_{i^*}(t_0)\)：

抓取时刻 \(t_g\) 时该物料角度（沿用式 (7.1)）：

$$
\alpha_{i^*}(t_g) = \alpha_{i^*}(t_0) + \hat\omega \cdot (t_g - t_0)
\tag{2.4}
$$

我们希望 \(t_g = t_0 + \Delta t_{lead}\) 时，目标物料**到达"抓取定点" \(\alpha^*\)**：

$$
t_g - t_0 = \frac{\alpha^* - \alpha_{i^*}(t_0)}{\hat\omega} \mod \frac{2\pi}{|\hat\omega|}
\tag{2.5}
$$

> **抓取定点 \(\alpha^*\)** 选择：取转盘上**最靠近车体**（即 \(\alpha\) 朝向车头方向）的位置。
> 这样减少机械臂水平伸缩需求，仅靠 Z 升降即可完成抓取。

**算法流程**：
```
loop @ 30 Hz:
    更新 KF → ω̂
    for each candidate material i in 任务码顺序:
        预测 α_i(t0 + Δt_lead) 用式 (7.4)
        if 该值 ≈ α* (±5°):  # 进入抓取窗
            发送 GRASP@(x_grip_world, y_grip_world, t_g)
            break
```

抓取窗 ±5° 角度宽度 → 时间宽度：

$$
\Delta t_{win} = \frac{2 \cdot 5°}{|\hat\omega|} \cdot \frac{\pi}{180}
$$

| \(\omega\) (周期) | \(\hat\omega\) rad/s | 抓取窗 |
| --- | --- | --- |
| 6 s/圈 | 1.047 | 167 ms |
| 8 s/圈 | 0.785 | 222 ms |
| 10 s/圈 | 0.628 | 278 ms |

只要 \(\Delta t_{lead}\) 标定误差 < 100 ms，6 s/圈最坏情况也有窗。

---

## 2.6 抓取动作时序（STM32 端）

```
T = 0      (Pi 发 GRASP@ x,y, t_g)
        │
        ▼
T = 5 ms   STM32 解码 + 计算抓取点车体坐标
        │
        ▼
T = 10 ms  下达升降柱「下降到物料抓取高度 Z_grip」
        │  (与转盘同步运动 - 见 7.7)
        ▼
T = 700 ms 末端到达「抓取定点 α*」上空 30 mm
        │  此时物料应该恰好转到 α*
        ▼
T = 750 ms 升降柱下降最后 30 mm + 手爪闭合
        │
        ▼
T = 850 ms 抓取完成 → 升降柱抬起 100 mm → 旋臂转向暂存盘
        │
        ▼
T = 1500 ms 物料放在车上暂存盘 → 准备下一个抓取
```

---

## 2.7 升级方案：随动抓取（车体小幅跟转）

若实测 6 s/圈下成功率 < 80%，启用 **车体随动**：
- 转盘瞬时切线速度：\(v_t = \hat\omega \cdot r_{obj}\)；
  - 6 s/圈：\(v_t = 1.047 \times 0.11 \approx 0.115\) m/s；
  - 10 s/圈：\(v_t = 0.628 \times 0.11 \approx 0.069\) m/s；
- 抓取期间车体以同方向同切速 \(v_t\) 平移 200–300 ms，**相对速度归零** → 抓取窗"无限大"。
- 麦轮恰好擅长此横移；只在抓取窗内执行 200–300 mm 短距离平移。

控制律（车体系）：

$$
v_y = -v_t \cdot \cos\alpha^*,\quad v_x = -v_t \cdot \sin\alpha^*
\tag{2.6}
$$

（符号取决于车头朝向 vs 转盘旋转方向）

---

## 2.8 颜色识别与任务码匹配

任务码示例：`156` = 红、黑、浅蓝。
每帧 Pi 把检测到的 3 个物料贴 `color_id`，比较任务码顺序：

```python
TASK = [1, 5, 6]  # 第一批
picked = []
for i, target_color in enumerate(TASK):
    while True:
        materials = detect_materials(...)   # 3 个物料 [(u,v,color)]
        cands = [m for m in materials if m.color == target_color and m.id not in picked]
        if cands and is_in_grasp_window(cands[0]):
            send_grasp_cmd(cands[0])
            picked.append(cands[0].id)
            break
```

> "1 个物料抓取后再抓下一个"是赛规约束，**严格串行**，不要尝试并行抓取。

---

## 2.9 失败恢复

| 失败类型 | 检测 | 恢复策略 |
| --- | --- | --- |
| 抓空（手爪闭合无物料） | 末端力传感器或舵机电流 | 等下一圈，重新预测；若 3 次失败 → 停顿等转盘停 |
| 颜色识别误判 | 抓取后顶视复检 | 放回原位（赛规允许"区域内不限制"） |
| KF 角速度突变 | 残差 > 5σ | 重置 KF，丢前 0.5 s 数据 |
| 抓取期间转盘突停 | \(\hat\omega\) 突降 | 紧急停 Z 下降，等稳定 |

---

## 2.10 验收测试

| 工况 | 目标成功率 |
| --- | --- |
| 转盘静止 | 100% |
| 6–10 s/圈 匀速（无停顿） | ≥ 90% |
| 6–10 s/圈 + 随机停顿 | ≥ 95% |
| 反向旋转 | ≥ 90% |
| 顶部环境光 ±50% 变化 | ≥ 85% |
| 单次抓取耗时（含定位） | ≤ 2 s |

---

下一篇：[`03-precision-placement-stacking/`](../03-precision-placement-stacking/README.md) — 圆环精准放置 + 暂存区码垛。

返回主索引：[`../../README.md`](../../README.md)
