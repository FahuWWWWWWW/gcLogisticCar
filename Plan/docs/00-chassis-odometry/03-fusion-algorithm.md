# 第 3 部分 · 传感器融合算法设计（核心攻关）

> 目标：在 **驱动轮编码器（易打滑）** 与 **HWT101CT 陀螺仪（航向精确）** 之间，
> 设计一套兼顾鲁棒性与工程可落地性的融合方案，
> 在麦轮 **侧滑 / 空转** 时仍能输出可信的 \((X, Y, \theta)\)。

---

## 3.1 选型决策：互补滤波 vs 卡尔曼

| 候选 | 状态量 | 数学复杂度 | STM32F4 计算成本 | 调参难度 | 本届推荐 |
| --- | --- | --- | --- | --- | --- |
| **互补滤波 + 残差门限** | 1 个标量 \(\theta\) | 加法/乘法 | < 5 μs | 低（1 个 \(\alpha\)） | ★★★★★ 首版 |
| 一阶 KF（线性） | 1 维 | 矩阵 1×1 | < 20 μs | 中 | ★★★ 备选 |
| EKF（位姿 \(\mathbf{x}=[X,Y,\theta]^T\)） | 3 维 | 3×3 雅可比 | 50~200 μs | 高 | ★★ 后续升级 |
| 粒子滤波 | 多维 | 蒙特卡洛 | > 1 ms | 极高 | ❌ 不推荐 |

**决策**：第一版采用 **互补滤波 + 残差打滑门限**。
理由：
1. HWT101CT 的 \(\theta\) 已经是"成品角度"，无须再做积分（陀螺仪内部已融合加速度计）；
2. 编码器的 \(\omega_{enc}\) 噪声/打滑特性偏单边（打滑会突然变大），用门限 + 残差就能识别；
3. 后续若要升级 EKF，互补滤波的代码可直接作为预测/更新的雏形。

---

## 3.2 融合架构总览

```
                  Encoder × 4                       HWT101CT (UART+DMA)
                       │                                      │
                       ▼                                      ▼
        ┌──────────────────────────┐         ┌──────────────────────────┐
        │ FK：(1.3) 求 vx,vy,ω_enc │         │ 解包 0x55 0x53,得 θ_imu   │
        └──────────────────────────┘         │ 角度去环 → θ_imu_unwrap   │
                       │                      └──────────────────────────┘
              vx, vy, ω_enc                                  │
                       │             ┌────────────────────────┘
                       │             │
                       ▼             ▼
                ┌─────────────────────────────┐
                │ 残差检测：r = ω_enc·dt − Δθ_imu │  →  slip_flag
                └─────────────────────────────┘
                       │
                       ▼
                ┌──────────────────────────┐
                │ 互补滤波：θ_fused        │
                │  = α(θ_fused+ω_imu·dt)   │
                │  + (1−α)·θ_imu           │
                └──────────────────────────┘
                       │
                       ▼
                ┌──────────────────────────┐
                │ 中点积分 → (X, Y, θ_fused) │
                │ 若 slip_flag：vx,vy 衰减   │
                └──────────────────────────┘
```

---

## 3.3 角度去环（unwrap）

HWT101CT 输出角度范围 \([-180°, 180°)\)，跨过 ±180° 时会发生跳变。
积分前必须做 unwrap，得到连续单调的 \(\theta_{imu}^{cont}\)：

$$
\Delta\theta_{raw} = \theta_{imu}[k] - \theta_{imu}[k-1]
$$
$$
\Delta\theta_{imu} =
\begin{cases}
\Delta\theta_{raw} - 360°,& \Delta\theta_{raw} > 180° \\
\Delta\theta_{raw} + 360°,& \Delta\theta_{raw} < -180° \\
\Delta\theta_{raw},& \text{otherwise}
\end{cases}
\tag{3.1}
$$
$$
\theta_{imu}^{cont}[k] = \theta_{imu}^{cont}[k-1] + \Delta\theta_{imu}
\tag{3.2}
$$

> 2026 项目 `Yaw_tl()` 试图做类似事情，但耦合了"标定零点"和"now_ang 模 360"逻辑，
> 在 \(\theta\) 跨象限时仍可能误判。本方案分离去环和零点对齐两步，更鲁棒。

---

## 3.4 互补滤波：用 \(\theta_{imu}\) 主导，\(\omega_{imu}\) 高频补偿

HWT101CT 的 ZRO（零偏）静态约 0.005°/s，10 分钟漂移可控；其 \(\theta\) 输出已是融合结果。
若直接令 \(\theta_{fused} = \theta_{imu}^{cont}\) 工程上完全可接受。
但为获得更光滑的中间值（避免 100 Hz 输出有微小抖动），叠加一阶互补：

$$
\boxed{\;\theta_{fused}[k] = \alpha \bigl(\theta_{fused}[k-1] + \omega_{imu}[k]\,\Delta t\bigr) + (1-\alpha)\,\theta_{imu}^{cont}[k]\;}
\tag{3.3}
$$

| 参数 | 含义 | 推荐值 |
| --- | --- | --- |
| \(\alpha\) | 高频权重（陀螺角速度积分） | **0.90 ~ 0.98**（100 Hz 时取 0.95） |
| \(\Delta t\) | 融合周期 | 0.01 s（100 Hz） |

\(\alpha\) 越大越平滑、对 \(\theta_{imu}\) 跳变越不敏感；越小越快追随真实角度。
**注意**：当前 HWT101CT 自身已经做了加速度计-陀螺融合，所以 \(\alpha\) **不要超过 0.98**，
否则会引入双重低通，反而滞后。

---

## 3.5 残差门限：检测打滑/空转

利用 (1.3) 得到 \(\omega_{enc}\)，与 IMU 同周期角度增量做残差：

$$
\Delta\theta_{enc} = \omega_{enc}\,\Delta t,\qquad
r_\theta = \Delta\theta_{enc} - \Delta\theta_{imu}
\tag{3.4}
$$

打滑判据（任一满足即置 `slip_flag = 1`）：

$$
|r_\theta| > \epsilon_\theta \quad\text{(角度残差超限)}
\tag{3.5}
$$
$$
\max_i |v_i| - \min_i |v_i| > \epsilon_v \quad\text{(单轮速度异常)}
\tag{3.6}
$$

| 阈值 | 推荐值 | 说明 |
| --- | --- | --- |
| \(\epsilon_\theta\) | 0.5°（≈ 8.7 mrad） | 单帧 IMU 噪声 + IK 数值误差上限 |
| \(\epsilon_v\) | \(0.3 \times v_{max}\) | 4 轮速度极差，超过认为有 1 轮打滑 |

**响应策略**（发生打滑时）：

1. **\(v_x, v_y\) 衰减**：本帧 \(v_x \leftarrow \beta v_x\)，\(v_y \leftarrow \beta v_y\)（\(\beta\)≈0.5）；
2. **\(\theta\) 完全交给陀螺仪**：本帧 \(\theta_{fused} = \theta_{imu}^{cont}\)；
3. 连续 \(N=5\) 帧持续打滑 → 上报 `ODOM_FAULT`，由上层任务决定降速 / 停车；
4. 维护 `slip_counter`，正常时缓慢衰减（避免抖动切换）。

---

## 3.6 完整融合 + 积分流程（核心 C 伪代码）

```c
/* ============= odom_fusion.h ============= */
#ifndef ODOM_FUSION_H
#define ODOM_FUSION_H
#include <stdint.h>

typedef struct {
    /* 几何参数 */
    float L, W, R;          /* 半轴距 / 半轮距 / 轮半径, m */
    float dt;               /* 融合周期, s */
    /* 滤波参数 */
    float alpha;            /* 互补滤波权重, 0.95 推荐 */
    float eps_theta;        /* 角度残差阈值, rad */
    float eps_v;            /* 单轮速度极差阈值, m/s */
    float beta_slip;        /* 打滑时 vx,vy 衰减系数, 0.5 */
    /* 状态量 */
    float X, Y, theta;      /* 世界系位姿 (rad) */
    float vx_b, vy_b;       /* 本体系融合速度 */
    float theta_imu_cont;   /* unwrap 后的 IMU 角度 */
    float theta_imu_last;   /* 上一帧原始 IMU */
    uint8_t imu_initialized;
    uint32_t slip_counter;
    uint8_t fault_flag;
} OdomState_t;

void  Odom_Init(OdomState_t* s, float L, float W, float R, float dt);
void  Odom_OnIMU(OdomState_t* s, float theta_imu_raw_deg, float omega_imu_dps);
void  Odom_OnEncoder(OdomState_t* s, const float v_wheel_mps[4]);
void  Odom_Step(OdomState_t* s);   /* 周期 dt 调用一次 */

#endif

/* ============= odom_fusion.c ============= */
#include "odom_fusion.h"
#include <math.h>

#ifndef DEG2RAD
#define DEG2RAD(d)   ((d) * 0.017453292519943295f)
#endif

/* 内部缓存：本帧 IMU 与编码器最新值，由读取任务写入 */
static float g_theta_imu_raw_rad;
static float g_omega_imu_rad;
static float g_v_wheel[4];

/* ---- IMU 角度去环 (3.1)(3.2) ---- */
static void unwrap_imu(OdomState_t* s, float theta_now_rad)
{
    if (!s->imu_initialized) {
        s->theta_imu_last  = theta_now_rad;
        s->theta_imu_cont  = theta_now_rad;
        s->imu_initialized = 1;
        return;
    }
    float d = theta_now_rad - s->theta_imu_last;
    if      (d >  (float)M_PI)  d -= 2.0f*(float)M_PI;
    else if (d < -(float)M_PI)  d += 2.0f*(float)M_PI;
    s->theta_imu_cont += d;
    s->theta_imu_last  = theta_now_rad;
}

/* ---- 接口：IMU 数据进入 ---- */
void Odom_OnIMU(OdomState_t* s, float theta_imu_raw_deg, float omega_imu_dps)
{
    g_theta_imu_raw_rad = DEG2RAD(theta_imu_raw_deg);
    g_omega_imu_rad     = DEG2RAD(omega_imu_dps);
    unwrap_imu(s, g_theta_imu_raw_rad);
}

/* ---- 接口：4 轮线速度进入 ---- */
void Odom_OnEncoder(OdomState_t* s, const float v_wheel_mps[4])
{
    (void)s;
    for (int i = 0; i < 4; ++i) g_v_wheel[i] = v_wheel_mps[i];
}

/* ---- 一步融合 + 积分 (核心) ---- */
void Odom_Step(OdomState_t* s)
{
    /* 1) 正运动学 (1.3) */
    float vFL = g_v_wheel[0], vFR = g_v_wheel[1];
    float vRL = g_v_wheel[2], vRR = g_v_wheel[3];
    float vx_e   = (vFL + vFR + vRL + vRR) * 0.25f;
    float vy_e   = (-vFL + vFR + vRL - vRR) * 0.25f;
    float w_enc  = (-vFL + vFR - vRL + vRR) / (4.0f * (s->L + s->W));

    /* 2) 残差检测 (3.4)(3.5)(3.6) */
    static float theta_imu_prev = 0.0f;
    float dtheta_imu = s->theta_imu_cont - theta_imu_prev;
    theta_imu_prev   = s->theta_imu_cont;
    float r_theta = w_enc * s->dt - dtheta_imu;

    float vmax = fabsf(vFL), vmin = fabsf(vFL);
    for (int i = 1; i < 4; ++i) {
        float a = fabsf(g_v_wheel[i]);
        if (a > vmax) vmax = a;
        if (a < vmin) vmin = a;
    }
    uint8_t slip = (fabsf(r_theta) > s->eps_theta) || ((vmax - vmin) > s->eps_v);

    if (slip) {
        s->slip_counter++;
        vx_e *= s->beta_slip;
        vy_e *= s->beta_slip;
    } else if (s->slip_counter > 0) {
        s->slip_counter--;
    }
    s->fault_flag = (s->slip_counter >= 5);

    /* 3) 互补滤波 (3.3)：打滑时直接信任 IMU */
    float theta_pred = s->theta + g_omega_imu_rad * s->dt;
    s->theta = slip ? s->theta_imu_cont
                    : s->alpha * theta_pred + (1.0f - s->alpha) * s->theta_imu_cont;

    /* 4) 中点积分 (1.8) */
    float th_mid = s->theta - 0.5f * g_omega_imu_rad * s->dt;   /* 取本帧中点 */
    float c = cosf(th_mid), si = sinf(th_mid);
    s->X    += (vx_e * c - vy_e * si) * s->dt;
    s->Y    += (vx_e * si + vy_e * c) * s->dt;
    s->vx_b  = vx_e;
    s->vy_b  = vy_e;
}

/* ---- 初始化 ---- */
void Odom_Init(OdomState_t* s, float L, float W, float R, float dt)
{
    s->L = L; s->W = W; s->R = R; s->dt = dt;
    s->alpha     = 0.95f;
    s->eps_theta = DEG2RAD(0.5f);
    s->eps_v     = 0.30f;     /* 需根据最大速度标定 */
    s->beta_slip = 0.5f;
    s->X = s->Y = s->theta = 0.0f;
    s->vx_b = s->vy_b = 0.0f;
    s->theta_imu_cont = s->theta_imu_last = 0.0f;
    s->imu_initialized = 0;
    s->slip_counter = 0;
    s->fault_flag   = 0;
}
```

> 该模块对外仅暴露 4 个 API，与 BSP 解耦；`g_*` 由读取任务在临界区/互斥锁内写入。

---

## 3.7 上层调用样例（与 FreeRTOS 任务对接）

```c
/* 100 Hz 周期任务 */
void Task_Odometry(void *arg)
{
    Odom_Init(&g_odom, 0.13f, 0.145f, 0.05f, 0.01f);
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        /* 取最新 IMU */
        float yaw_deg, w_dps;
        IMU_GetLatest(&yaw_deg, &w_dps);
        Odom_OnIMU(&g_odom, yaw_deg, w_dps);

        /* 取 4 轮线速度 */
        float v_wheel[4];
        Encoder_GetWheelSpeeds(v_wheel);   /* 内部含 (1.4)(1.5) */
        Odom_OnEncoder(&g_odom, v_wheel);

        Odom_Step(&g_odom);

        if (g_odom.fault_flag) {
            xEventGroupSetBits(g_event, EV_ODOM_FAULT);
        }
        vTaskDelayUntil(&last, pdMS_TO_TICKS(10));   /* 100 Hz */
    }
}
```

---

## 3.8 后续升级路径：EKF 位姿滤波（可选）

若赛季中后期发现互补 + 残差仍不够，可升级到 EKF：

- 状态：\(\mathbf{x} = [X, Y, \theta]^T\)
- 控制输入：\(\mathbf{u} = [v_x, v_y, \omega_{enc}]^T\)
- 观测：\(\mathbf{z} = \theta_{imu}\)（线性 H = [0,0,1]）
- 预测雅可比：

$$
\mathbf{F} =
\begin{bmatrix}
1 & 0 & -(v_x\sin\theta + v_y\cos\theta)\Delta t \\
0 & 1 & \;\;(v_x\cos\theta - v_y\sin\theta)\Delta t \\
0 & 0 & 1
\end{bmatrix}
$$

- \(\mathbf{Q}\) 由编码器协方差决定，\(\mathbf{R}\) 由 IMU 噪声决定。
- 优势：可以同时估计 \((X,Y)\) 的不确定度，对路径决策更友好。
- 代价：CPU 负担升至 ~100 μs/帧（F4 仍能实时跑），代码量翻倍。

> 工程顺序建议：**先把互补 + 残差版本跑稳，做完赛季 1/3 的实测后再决定是否上 EKF**。
> 2025 项目的 `KaErMan.c` 空文件就是过早工程化的反面教训。

---

## 3.9 验收测试

1. **静止 5 min** 测 \(\theta_{fused}\) 漂移：应 ≤ 0.5°（HWT101CT 自身水平）。
2. **方形闭合**（1×1 m × 4 圈，无打滑）：\((X,Y)\) 闭合误差 ≤ 5 cm，\(\theta\) ≤ 2°。
3. **人为单轮悬空空转 2 s**：`slip_counter` 应快速增长，`vx,vy` 被 \(\beta\) 衰减，\(\theta_{fused}\) 不漂。
4. **快速旋转**（\(\omega = 2\) rad/s 持续 5 s）：\(\theta_{fused}\) 跟随误差 ≤ 1°。

---

下一步阅读：[`04-rtos-architecture.md`](04-rtos-architecture.md)
