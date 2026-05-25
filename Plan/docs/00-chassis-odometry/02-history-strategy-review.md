# 第 2 部分 · 历史策略复盘对比

> 横向对比 **2024_GC_P / 2025_GC_C / 2026_GC_P** 三届项目的底盘控制、闭环策略、速度平滑、打滑补偿；
> 并指出与目标开源项目 *物流车开源* 中"定位轮里程计"思想的核心差异。

---

## 2.1 三届项目要素总览

| 维度 | 2024 _JUTMXIXI_ | 2025 _HA9_0_ | 2026 _GC_TEST3_ |
| --- | --- | --- | --- |
| 操作系统 | 裸机 + `HAL_Delay` | **FreeRTOS** | **RT‑Thread Nano** + BSP 分层 |
| 主控/驱动 | STM32F4 + 步进驱动 | STM32F4 + Emm_V5 (CAN) | STM32F4 + Emm_V5 (CAN) |
| 电机控制层 | TIM_PWM + IT 计步 | CAN 速度模式/位置模式 | CAN 速度模式（PWM 形式包装） |
| 运动学 | 无（按方向单独发 PWM） | 无（按距离换算脉冲数） | **有逆运动学 IK** ✅ |
| 正运动学 (FK) | ❌ | ❌ | ❌ |
| 里程计积分 | ❌ | ❌ | ❌ |
| 陀螺仪 | 文件几乎为空（占位） | HWT101 类协议 + Yaw_tl | HWT101CT + `Get_yaw()` + `Yaw_tl()` |
| 航向闭环 | ❌ | 简单 PD：`ZKp=6, Kd=3.5` | PID：`Kp=2, Ki=0.05, Kd=0.8` + 死区 2° |
| 速度平滑/限幅 | ❌（固定 PWM） | 距离-脉冲一次到位 | **轮速归一化限幅** ✅ |
| 打滑补偿 | ❌ | ❌ | ❌ |
| 上位机/动作组 | `my_action_group.c`（脉冲序列） | 动作组 + 状态机 | MSH 命令 + 多线程动作组 |
| 调试可视化 | UART printf | UART printf | `rt_kprintf` + MSH shell |

---

## 2.2 2024 项目 (JUTMXIXI) —— 纯开环时代

### 关键代码（`my_stepper_motor.c`）
```c
void PWM_go_straight(void) { Motor1_pwm_Set(1000); ... HAL_Delay(3000); }
void calculate_road_PWM_num(int road_distance) {
    float pulses_float = (float)road_distance * (3200/240);
    steps = (int)round(pulses_float);
}
```

### 控制范式
- **方向 + PWM 频率 + 时间延迟** 三件套，类似数控开环。
- `HAL_TIM_PWM_PulseFinishedCallback` 在脉冲计数到 `road_PWM_num` 时停 PWM，做"指定距离"。
- `my_gyro.c` 仅有 4 行 `#include`，**陀螺仪未真正参与控制**。

### 缺陷
1. 无任何反馈环 → 累计误差迅速发散
2. `HAL_Delay(3000)` 阻塞主循环 → 控制系统失去时间分辨率
3. 没有 \((v_x, v_y)\) 概念 → **不可能做麦轮平移、斜走**

> **历史欠债 1**：从这里开始，"位姿"概念缺席，导致后续所有改造都在做"补位姿"。

---

## 2.3 2025 项目 (HA9_0) —— RTOS + CAN 闭环时代

### 关键代码（`pid.c`）
```c
float ZKp = 6;
float ZKi = 0;
float ZKd = 3.5;
int16_t ZXH_pid(float *meas, float *targ, uint8_t *dir) {
    err = *meas - *targ;
    err_difference = err - last_err;
    last_err = err;
    if (ZKp*err + ZKd*err_difference > 0) *dir = 1; else *dir = 0;
    return ZKp*err + ZKd*err_difference;
}
```

### 控制范式
- **FreeRTOS 多任务**：陀螺仪、动作组、CAN 接收分线程。
- 用 Emm_V5 的 **位置闭环**（按距离 → 步数 → 一次到位），等待"到位标志"。
- 航向上叠 **PD 修正**（无 I 项），把陀螺仪 yaw 拉回目标。
- `KaErMan.c`（卡尔曼）**为空文件** —— 表明当时计划做但未落地。

### 进步
- ✅ 引入了 RTOS 多任务调度
- ✅ 用陀螺仪闭环抑制航向漂移
- ✅ Emm_V5 闭环步进保证不丢步

### 缺陷
1. **仍是"距离-脉冲数"指令式**，不是连续速度环 → 加减速曲线由步进驱动器内部完成，主控感知不到
2. PD 修正只在"动作执行中段"工作，**起停瞬间**容易累计角度偏差
3. 卡尔曼/EKF 空架子，**没有位姿状态变量** \((X, Y, \theta)\)
4. 打滑/丢步检测：完全依赖 Emm_V5 的堵转保护，不区分"机械打滑"

> **历史欠债 2**：航向闭环 ≠ 位姿闭环。能"走直"但仍不知"走到哪里"。

---

## 2.4 2026 项目 (GC_TEST3) —— 麦轮运动学时代

### 关键代码（`Chassis_control.c`）
```c
static void Mecanum_Kinematics(float vx, float vy, float omega) {
    float L = CHASSIS_LENGTH/2.0f, W = CHASSIS_WIDTH/2.0f, R = WHEEL_RADIUS;
    float rpm_factor = 60.0f / (2.0f * M_PI * R);
    wheel_speeds[FL] = -(vx - vy - (L+W)*omega) * rpm_factor;
    /* ...其它 3 个轮... */
    /* 限幅归一化：max_speed > max_speed_rpm 时整体缩放 */
}
static float Yaw_PID_Compute(float current_yaw) {
    /* 角度差归一化到 [-180,180] */
    /* 死区 allowed_error=2°，输出限幅 output_limit=2.0 rad/s */
}
```

### 进步
- ✅ **真正的麦轮逆运动学** —— 第一次把 \((v_x, v_y, \omega)\) 解耦下发到 4 轮
- ✅ **轮速归一化限幅** —— 解决了 IK 给出的 `wheel_speeds` 单轮超限问题
- ✅ Yaw PID 加 **积分项 + 死区 + 限幅**，比 2025 的纯 PD 更稳
- ✅ BSP 分层 (`bsp_can/bsp_stepper/bsp_tasks`)，可移植性强
- ✅ 多线程化（GYRO_Thread / KEY_Thread / Arm_Sync_Thread / Gimbal_Sync_Thread）

### 缺陷（核心欠债）
1. **没有正向运动学 FK**，没有从 \(\omega_i\) 反推 \((v_x, v_y, \omega_{enc})\)
2. **没有位姿积分**，`chassis_control.ch_current_yaw` 仅持有当前瞬时角，不含 \((X, Y)\)
3. `main_control.c` 主线程入口体被整段注释掉 —— 运动控制循环未启用
4. `Emm_V5_Get_Nowlocate` 是**轮询阻塞式** + `while(1)` 等待 CAN 消息，不能用作高频里程计采样
5. Yaw PID 频率与陀螺仪线程 50 ms 周期耦合 → **20 Hz 控制带宽偏低**
6. 仍然没有打滑/丢步补偿

> **历史欠债 3**：万事俱备只欠"反推 + 积分"两步 —— 这正是本届要补齐的最后一公里。

---

## 2.5 与开源项目"定位轮里程计"思想的核心差异

开源项目顶层目录揭示其设计哲学：

```
定位轮打印件 / 物流车核心配件 / 色环识别 / 视频 / 轮式里程计（定位轮）解释
```

| 维度 | 开源项目（定位轮方案） | 我方历史项目 | 差异本质 |
| --- | --- | --- | --- |
| 速度来源 | **被动从动轮** + 编码器 | 驱动轮（步进） | 开源天然抗打滑 |
| 位姿状态 | **\((X, Y, \theta)\)** 全程连续维护 | 只有当前 \(\theta\) | 历史方案"动作组化"，开源"状态化" |
| 控制对象 | **位姿目标点 / 路径** | 距离-脉冲段 / 速度指令 | 开源是 *目标驱动*，历史是 *动作驱动* |
| 角度源 | 陀螺仪 + 定位轮一致性 | 仅陀螺仪 | 开源做了双源校验 |
| 失效模式 | 定位轮悬空时降级 | 没有降级，只有"卡死" | 开源具备故障感知 |

### 思想迁移（本届方案）
我们不安装独立定位轮，必须做以下"等价替换"：

1. **平动 \(v_x, v_y\) 来源迁移**：4 个驱动轮 FK 平均 → 用 (1.3) 求 \(v_x, v_y\)；
   叠加 **残差打滑门限**（见第 3 部分）来检测异常轮。
2. **角度 \(\theta\) 来源迁移**：HWT101CT **直接主导**，不走编码器 \(\omega_{enc}\) 积分；
   编码器 \(\omega_{enc}\) 只用作"打滑残差"的旁证。
3. **位姿状态化**：建立 `OdomState_t {x, y, theta, vx, vy, omega}` 全局结构，
   100 Hz 节拍连续维护，**任何上层动作都从位姿读取**，不再靠"等待到位"。
4. **故障降级**：当连续 N 帧残差超阈值时，自动切换到"陀螺仪 + 上一帧速度估计"模式。

---

## 2.6 演进轨迹一图

```
2024:  PWM + Delay  ──→  无位姿
              │
              ▼ 引入 RTOS、CAN 闭环
2025:  距离-脉冲 + PD 航向 ──→  有航向修正,无位姿
              │
              ▼ 引入麦轮 IK、PID
2026:  vx,vy,ω 下发 + Yaw PID ──→  有速度指令,无位姿反馈
              │
              ▼ 补 FK + 积分 + 融合 + 打滑检测【本届目标】
2027:  Encoder→FK→Fusion→Integrate ──→  全场连续 (X,Y,θ) 闭环
```

---

## 2.7 直接复用 / 必须重写 / 新增模块清单

| 模块 | 来源 | 处理 |
| --- | --- | --- |
| `Chassis_control.c::Mecanum_Kinematics` (IK) | 2026 | **复用**（仅修电机极性到统一 IK） |
| `Algo_gyrouse.c::Get_yaw / Yaw_tl` | 2026 | **复用**（DMA 改造接收） |
| `bsp_can.c` / Emm_V5 协议 | 2026 | **复用**，新增 `Emm_V5_Read_Speed (0x35)` |
| `Yaw_PID_Compute` | 2026 | **改造**：把输入从 `Get_Current_Yaw` 改为 `θ_fused`，频率提到 100 Hz |
| `Emm_V5_Get_Nowlocate` 阻塞 while | 2026 | **重写**：异步，由 CAN 接收回调更新 |
| `pid.c::ZXH_pid` | 2025 | 弃用 |
| `KaErMan.c` 空文件 | 2025 | 弃用，改在 `fusion.c` 实现互补滤波 |
| `odom.c / odom.h` (FK + 积分) | — | **新增** |
| `fusion.c / fusion.h` (互补 + 残差检测) | — | **新增** |
| `freertos_app_tasks.c` | — | **新增**（任务清单见第 4 部分） |

---

下一步阅读：[`03-fusion-algorithm.md`](03-fusion-algorithm.md)
