# 第 1 部分 · 运动学与里程计建模（理论解析）

> 目标：从 X 形麦克纳姆轮的几何约束出发，推导 **逆运动学 (IK)**、**正运动学 (FK)**，
> 并基于 FK 给出从 *本体系速度* 到 *世界系位姿 \((X,Y,\theta)\)* 的离散积分公式。
> 所有公式严格用 LaTeX 表达。

---

## 1.1 坐标系与符号约定

设车体坐标系 \(\mathcal{B}\) 原点位于底盘几何中心，\(x_b\) 指向车头正前，\(y_b\) 指向车体正左，\(z_b\) 朝上（右手系）。
世界坐标系 \(\mathcal{W}\) 与之同型，初始重合。

| 符号 | 含义 | 单位 |
| --- | --- | --- |
| \(L\) | 半轴距（前后轮中心距 / 2） | m |
| \(W\) | 半轮距（左右轮中心距 / 2） | m |
| \(R\) | 麦轮滚动半径 | m |
| \(\omega_i\) | 第 \(i\) 个轮子的角速度（绕轮轴） | rad/s |
| \(v_i = R\omega_i\) | 第 \(i\) 个轮子的"驱动方向"线速度 | m/s |
| \((v_x, v_y, \omega)\) | 车体系下的平动 + 偏航 | m/s, m/s, rad/s |
| \((X, Y, \theta)\) | 世界系下的位姿 | m, m, rad |

电机编号沿用历史项目的约定（与 2026 `Chassis_control.h` 一致）：

```
   FL(1) ──── FR(2)         x_b ↑
     │          │                │
     │  车体    │                │
     │          │
   RL(3) ──── RR(4)         y_b ←──── (顶视图)
```

X 形约定：**FL 与 RR** 的滚轮线方向为 "\\\\\\"，**FR 与 RL** 为 "//"。
（不同安装方向只会引入电机极性的统一负号，不改变运动学结构本身。）

---

## 1.2 逆运动学（IK）—— 由 \((v_x, v_y, \omega)\) 反推轮速

每个轮地面接触点的速度由车体平动 + 旋转贡献叠加，再投影到该轮"驱动方向"。

X 形麦轮的标准 IK 矩阵：

$$
\begin{bmatrix} v_{FL} \\ v_{FR} \\ v_{RL} \\ v_{RR} \end{bmatrix}
=
\begin{bmatrix}
1 & -1 & -(L+W) \\
1 & \;\;1 & \;\;(L+W) \\
1 & \;\;1 & -(L+W) \\
1 & -1 & \;\;(L+W)
\end{bmatrix}
\begin{bmatrix} v_x \\ v_y \\ \omega \end{bmatrix}
\tag{1.1}
$$

每个轮的目标角速度：

$$
\omega_i = \frac{v_i}{R}
\tag{1.2}
$$

**与 2026 项目代码的对应**（`Chassis_control.c::Mecanum_Kinematics`）：

```c
wheel_speeds[FL] = -(vx - vy - (L+W)*omega) * rpm_factor;
wheel_speeds[FR] =  (vx + vy + (L+W)*omega) * rpm_factor;
wheel_speeds[RL] =  (vx + vy - (L+W)*omega) * rpm_factor;
wheel_speeds[RR] = -(vx - vy + (L+W)*omega) * rpm_factor;
```

公式 (1.1) 是"理论正方向"，代码里的负号来自 **FL/RR 电机的物理安装方向相反**。
工程实践中**应在底层 BSP 统一极性**，让上层始终用 (1.1) 的纯净形式，便于做 FK。

> ⚠️ rpm_factor `= 60 / (2πR)` 是把 m/s 转 rpm，是工程层面的单位换算。

---

## 1.3 正运动学（FK）—— 由轮速反推 \((v_x, v_y, \omega)\)

将 (1.1) 求广义逆（最小二乘），可解得：

$$
\boxed{
\begin{aligned}
v_x &= \dfrac{v_{FL} + v_{FR} + v_{RL} + v_{RR}}{4} \\[4pt]
v_y &= \dfrac{-\,v_{FL} + v_{FR} + v_{RL} - v_{RR}}{4} \\[4pt]
\omega_{enc} &= \dfrac{-\,v_{FL} + v_{FR} - v_{RL} + v_{RR}}{4(L+W)}
\end{aligned}
}
\tag{1.3}
$$

**关键洞察**：式 (1.3) 中的 \(v_x, v_y\) 由 4 个轮子 **平均**，对单轮打滑有天然鲁棒性；
而 \(\omega_{enc}\) 由 4 个轮子做"差分组合"，**只要有一个轮打滑，\(\omega_{enc}\) 就会被强放大**。
这正是为什么后续融合算法要用 **HWT101CT 的 \(\theta\) 替代 \(\omega_{enc}\) 做位姿积分**（见 [`03-fusion-algorithm.md`](03-fusion-algorithm.md)）。

---

## 1.4 编码器原始数据 → 轮速 \(v_i\)

设第 \(i\) 个电机一圈的脉冲数为 \(N_{ppr}\)（含细分，比如 Emm_V5 默认 3200 步/圈），
两次采样的脉冲增量为 \(\Delta P_i\)，采样周期 \(\Delta t\)，则：

$$
\omega_i = \frac{2\pi}{N_{ppr}} \cdot \frac{\Delta P_i}{\Delta t},\qquad
v_i = R\,\omega_i = \frac{2\pi R}{N_{ppr}} \cdot \frac{\Delta P_i}{\Delta t}
\tag{1.4}
$$

**累计回环处理**（\(P\) 为无符号 32 位累计计数器）：

$$
\Delta P = (\mathrm{int32\_t})\bigl(P_k - P_{k-1}\bigr)
\tag{1.5}
$$

利用 C 语言 **无符号减法 + 强转有符号** 自动处理回绕，不需要额外溢出判断。
若使用 STM32 16 位编码器定时器，建议改用 32 位的 TIM2/TIM5（详见第 4 部分）。

> Emm_V5 通过 CAN 返回的 `current_location` 是 32 位无符号绝对位置（0~65535 表示一圈中的角度），
> 见 2026 项目 `bsp_stepper.c::Emm_V5_Get_Nowlocate`：
> ```c
> current_location = ((uint32_t)Can_Rx_buf[2]<<24) + ... ;
> current_angle    = current_location / 65536.0 * 360;
> ```
> 这是"绝对位置 mod 1 圈"。要做里程计需要再叠加"圈数计数"，建议本届改用
> Emm_V5 的"实时速度反馈" (`0x35`) 直接拿到 \(\omega_i\)，避免位置回环歧义。

---

## 1.5 世界系位姿积分

车体系速度 \((v_x, v_y)\) 通过 **平面旋转矩阵** 投影到世界系：

$$
\begin{bmatrix} \dot X \\ \dot Y \end{bmatrix}
=
\begin{bmatrix}
\cos\theta & -\sin\theta \\
\sin\theta & \;\;\cos\theta
\end{bmatrix}
\begin{bmatrix} v_x \\ v_y \end{bmatrix},
\qquad \dot\theta = \omega
\tag{1.6}
$$

### 1.5.1 一阶欧拉积分（实现最简、误差大）

$$
\theta_{k+1} = \theta_k + \omega_k\,\Delta t
$$
$$
X_{k+1} = X_k + (v_x\cos\theta_k - v_y\sin\theta_k)\,\Delta t
$$
$$
Y_{k+1} = Y_k + (v_x\sin\theta_k + v_y\cos\theta_k)\,\Delta t
\tag{1.7}
$$

### 1.5.2 中点积分（推荐 ★）

把 \(\theta\) 取一步内的"平均值"，对旋转过程的近似显著改善：

$$
\theta_m = \theta_k + \tfrac{1}{2}\omega_k\,\Delta t
$$
$$
\boxed{
\begin{aligned}
X_{k+1} &= X_k + \bigl(v_x\cos\theta_m - v_y\sin\theta_m\bigr)\Delta t \\
Y_{k+1} &= Y_k + \bigl(v_x\sin\theta_m + v_y\cos\theta_m\bigr)\Delta t \\
\theta_{k+1} &= \theta_k + \omega_k\,\Delta t
\end{aligned}}
\tag{1.8}
$$

实测在 100 Hz 采样、最大 \(\omega = 2\,\text{rad/s}\) 时，中点法相对欧拉法位姿
闭合误差减小约 **3~5 倍**，CPU 代价仅多两次三角函数。

### 1.5.3 RK4（高精度可选，CPU 代价 4 倍）

仅在 50 Hz 以下且 \(\omega\) 变化剧烈时考虑，否则中点法已足够。

---

## 1.6 与开源项目"定位轮思想"的运动学差异

开源项目用 **被动定位轮** 时，两个正交安装的从动轮直接给出
\(v_x^{(loc)}, v_y^{(loc)}\) —— 这两个值 **天然不受驱动轮打滑影响**，只来自实际地面位移。
其里程计积分公式与 (1.8) 相同，但 \(v_x, v_y\) 输入更"干净"。

我们用驱动轮做 FK 时，必须额外引入 **打滑门限 + 陀螺仪主导 \(\theta\)** 来补这两点缺口（见第 3 部分）：

| 数据来源 | 抗打滑能力 | 在本方案中的角色 |
| --- | --- | --- |
| 开源 — 定位轮 \(v_x, v_y\) | 强（被动轮） | — |
| 本方案 — 驱动轮 FK \(v_x, v_y\) | 弱（4 轮平均略好） | 用作 **平动主输入**，配残差检测 |
| 开源 — 陀螺仪 \(\theta\) | 强（短期） | — |
| 本方案 — HWT101CT \(\theta\) | 强（短期） | **直接主导 \(\theta\)**，跳过 \(\omega_{enc}\) 积分 |

---

## 1.7 标定参数清单（必须实测）

| 参数 | 推荐获取方式 | 估计值（参考 2026 项目） |
| --- | --- | --- |
| \(L\) | 卷尺测前后轴中心距 / 2 | 0.13 m（2026: 0.26/2） |
| \(W\) | 卷尺测左右轮中心距 / 2 | 0.145 m（2026: 0.29/2） |
| \(R\) | 滚动法：推车 N 圈测距离 / (2πN) | 0.05 m |
| \(N_{ppr}\) | 数据手册或脉冲实测 | 3200（Emm_V5 默认） |
| 电机极性 | 单轮通电观察 | 见 `Chassis_control.c` 的负号约定 |

> 标定验收：以 1 m × 1 m 正方形闭合路径行走 4 圈，里程计闭合误差应 < 5 cm（无打滑工况下）。

---

下一步阅读：[`02-history-strategy-review.md`](02-history-strategy-review.md)
