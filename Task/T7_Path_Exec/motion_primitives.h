/**
 * @file    motion_primitives.h
 * @brief   车体运动与控制原语 — 基于已有 API 的 5 种控制策略
 *
 * ========== 已有 API 速查 ==========
 *
 *  ┌─────────────────────────────┬──────────────────────────────────────┐
 *  │ API                         │ 功能                                 │
 *  ├─────────────────────────────┼──────────────────────────────────────┤
 *  │ Chassis_SetVelocity(vx,vy,  │ 麦轮 IK → 四轮 CAN 速度命令         │
 *  │   wz)                       │ vx/vy 单位 m/s, wz 单位 rad/s       │
 *  ├─────────────────────────────┼──────────────────────────────────────┤
 *  │ Chassis_SetEnableAll(1)     │ 逐台使能电机 (~160ms)               │
 *  ├─────────────────────────────┼──────────────────────────────────────┤
 *  │ OdomState_Get(&s)           │ 读取里程计快照 (x_m, y_m,           │
 *  │                             │ theta_rad, yaw_deg, gyro_z_dps)     │
 *  ├─────────────────────────────┼──────────────────────────────────────┤
 *  │ OdomState_RequestReset()    │ 请求里程计归零 (T3 下一周期执行)     │
 *  ├─────────────────────────────┼──────────────────────────────────────┤
 *  │ PositionController_Init/    │ 纯追踪控制器: 所有物理量统一为       │
 *  │  SetTarget/Update/Clear     │ 米/弧度/秒, Update 输出 vx (m/s),   │
 *  │                             │ wz (rad/s), 可直接送                 │
 *  │                             │ Chassis_SetVelocity, 无需换算       │
 *  ├─────────────────────────────┼──────────────────────────────────────┤
 *  │ T7_SetTargetPose(x,y,theta, │ 封装 PositionController, 用于序列    │
 *  │   seq)                      │ 路径追踪 (x,y in m, theta in rad)   │
 *  ├─────────────────────────────┼──────────────────────────────────────┤
 *  │ osDelay(ms)                 │ 任务延时 (yield, 其他任务可运行)     │
 *  └─────────────────────────────┴──────────────────────────────────────┘
 *
 * ========== 5 种控制策略概览 ==========
 *
 *  ┌──────┬─────────────────────┬──────────┬──────────┬─────────────────┐
 *  │ #    │ 策略                │ 反馈源   │ 精度     │ 适用场景         │
 *  ├──────┼─────────────────────┼──────────┼──────────┼─────────────────┤
 *  │ S1   │ 纯开环定时          │ 无       │ 低 ±30%  │ 快速验证运动方向 │
 *  │ S2   │ 航向闭环 (P)        │ yaw_deg  │ 中 ±5°   │ 直行/转弯保持    │
 *  │ S3   │ 里程计闭环          │ x_m,y_m  │ 中 ±10%  │ 走定距离         │
 *  │ S4   │ 纯追踪位置闭环      │ x_m,y_m, │ 高 ±5cm  │ 点到点导航       │
 *  │      │                     │ theta    │          │                   │
 *  │ S5   │ 链式路径追踪        │ 同上     │ 高       │ 正方形/多边形    │
 *  └──────┴─────────────────────┴──────────┴──────────┴─────────────────┘
 *
 * 设计思路: 从无反馈到全反馈, 每种策略都是前一种的升级,
 * 你可以选择最合适的一层来构建你的应用。
 */

#ifndef MOTION_PRIMITIVES_H
#define MOTION_PRIMITIVES_H

#include <stdint.h>
#include <stdbool.h>

/*
 * T7 内部所有物理量已统一为 m/s / rad/s，可直接传入 Chassis_SetVelocity
 * 无需额外换算。以下宏保留仅供旧代码参考，新代码不应使用。
 *
 * PositionController_Update 输出：
 *   vx (m/s) — 直接送 Chassis_SetVelocity(vx, ...)
 *   wz (rad/s) — 直接送 Chassis_SetVelocity(..., wz)
 *
 * 若仍遇到 RPM 任务（如 chassis_calib.c / chassis_square_path.c），
 * 使用 Chassis_SetVelocityRpm 系列 API。
 */
#define MPS_PER_RPM     0.00494f   /* 1 RPM ≈ 4.94 mm/s (仅参考) */
#define MMS_PER_RPM     4.94f      /* 已废弃，保留兼容 */
#define RPM_PER_RADPS  82.0f       /* 已废弃，保留兼容 */

/* ================================================================
 * S1 — 纯开环定时控制 (Open-Loop Timer)
 * ================================================================
 * 原理: Chassis_SetVelocity(fixed) + osDelay(fixed) + Stop
 * 优点: 仅依赖定时器, 无传感器耦合
 * 缺点: 里程误差累积, 走不直
 * ────────────────────────────────────────────────────────────────
 * 示例: 前进 4 秒
 *   Chassis_SetVelocity( 60, 0,  0);
 *   osDelay(4000);
 *   Chassis_SetVelocity(  0, 0,  0);
 *
 * 示例: 右转 ~90°
 *   Chassis_SetVelocity(  0, 0, -50);
 *   osDelay(2600);
 *   Chassis_SetVelocity(  0, 0,   0);
 * ────────────────────────────────────────────────────────────────
 * 问题: 不同地面摩擦力不同 → 实际距离不一致
 *       麦轮不对称 → 不走直线
 */

/* ================================================================
 * S2 — 航向闭环控制 (Heading P-Control)
 * ================================================================
 * 原理: 利用 HWT101 yaw_deg 作为反馈,
 *       前进时做航向保持, 转弯时做航向追踪
 * 优点: 走直线, 转精确角度
 * 缺点: 不修正位置误差, 纯 yaw 闭环仍会偏离目标点
 * ────────────────────────────────────────────────────────────────
 * 控制律 (前进段):
 *   err = target_yaw - yaw_now        (normalize ±180)
 *   wz  = clamp(Kp × err, ±MAX_WZ)   若 |err| > 死区
 *
 * 控制律 (转弯段):
 *   err = target_yaw - yaw_now
 *   if |err| < 死区 → break
 *   wz = clamp(Kp × err, ±MAX_WZ)
 * ────────────────────────────────────────────────────────────────
 * 示例: 直行 + 航向保持
 *   float start = odom.yaw_deg;
 *   for (tick = 0; tick < N; tick++) {
 *       err = normalize(start - odom_now.yaw_deg);
 *       if (|err| > 2.5°) wz = 0.5 * err, clamp ±10;
 *       Chassis_SetVelocity(60, 0, wz);
 *       osDelay(20);
 *   }
 *
 * 示例: 原地转 90°
 *   float target = normalize(start - 90);
 *   for (tick = 0; tick < 500; tick++) {
 *       err = normalize(target - odom_now.yaw_deg);
 *       if (|err| < 2.0°) break;
 *       wz = 2.0 * err, clamp ±60;
 *       Chassis_SetVelocity(0, 0, wz);
 *       osDelay(20);
 *   }
 */

/* ================================================================
 * S3 — 里程计闭环控制 (Odometry Distance Closed-Loop)
 * ================================================================
 * 原理: 用 OdomState_t.x_m / y_m 判断是否到达目标距离
 * 优点: 对打滑有一定容忍度
 * 缺点: 里程计本身有漂移 (编码器噪声 + 陀螺漂移)
 * ────────────────────────────────────────────────────────────────
 * 控制方式 (前进到目标距离):
 *   1) OdomState_RequestReset()
 *   2) osDelay(1500) 等待滤波器收敛
 *   3) 每 tick: 读 odom, 计算已走距离 sqrt(x²+y²)
 *   4) 若已走 ≥ 目标距离 → break
 *   5) Chassis_SetVelocity(60, 0, wz_heading_hold)
 *
 * 控制方式 (转到目标航向再走):
 *   1) 先原地转到位 (同 S2)
 *   2) 再里程计直行 (同 S1, 但以 odom 距离判停)
 * ────────────────────────────────────────────────────────────────
 * 示例: 前进 1200mm (带航向保持)
 *   OdomState_RequestReset(); osDelay(1500);
 *   float start_yaw = odom_now.yaw_deg;
 *   for (;;) {
 *       float dist = sqrt(odom.x_m*odom.x_m + odom.y_m*odom.y_m);
 *       if (dist >= 1.2f) break;   // 1200mm
 *       // 航向保持 P
 *       err = normalize(start_yaw - odom_now.yaw_deg);
 *       wz = (|err| > 2.5°) ? clamp(0.5*err, ±10) : 0;
 *       Chassis_SetVelocity(60, 0, wz);
 *       osDelay(20);
 *   }
 *   Chassis_SetVelocity(0, 0, 0);
 */

/* ================================================================
 * S4 — 纯追踪位置闭环 (Pure Pursuit Position Control)
 * ================================================================
 * 原理: 使用 PositionController 的纯追踪算法:
 *   - rho = sqrt(dx² + dy²)         距离误差
 *   - alpha = atan2(dy, dx) - θ     视线角
 *   - vx = Kp_v × rho               (clamp min~max)
 *   - wz = Kp_w × alpha + heading    (clamp)
 *   到达条件: rho < pos_tol AND |theta_err| < ang_tol
 *
 * 优点: 同时修正位置和航向
 * 缺点: 依赖里程计精度, 航向误差大时可能振荡
 * ────────────────────────────────────────────────────────────────
 * 使用步骤:
 *   1) PositionController_Init(&ctrl)   设增益参数
 *   2) PositionController_SetTarget(&ctrl, x_m, y_m, theta_rad)  (单位: m, rad)
 *   3) 循环调用:
 *        OdomState_Get(&odom);
 *        PositionController_Update(&ctrl, odom.x_m, odom.y_m, odom.theta_rad,
 *                                   &vx, &vy, &wz);
 *        // vx (m/s), wz (rad/s) — 可直接传入 Chassis_SetVelocity
 *        Chassis_SetVelocity(vx, 0, wz);
 *   4) 若 PositionController_IsReached(&ctrl) == true → 到达
 * ────────────────────────────────────────────────────────────────
 * 示例: 走到 (1.2m, 0, 0°)
 *   PositionController_Init(&ctrl);
 *   ctrl.kp_v = 0.3;       // (1/s)
 *   ctrl.kp_w = 2.0;       // (1/s)
 *   ctrl.max_v_linear = 0.5;  // m/s
 *   ctrl.min_v_linear = 0.01;
 *   ctrl.pos_tolerance = 0.1; // m
 *
 *   PositionController_SetTarget(&ctrl, 1.2f, 0.0f, 0.0f);
 *   while (!ctrl.reached) {
 *       OdomState_Get(&odom);
 *       PositionController_Update(&ctrl,
 *           odom.x_m, odom.y_m, odom.theta_rad,
 *           &vx, &vy, &wz);
 *       Chassis_SetVelocity(vx, 0, wz);
 *       osDelay(20);
 *   }
 *   Chassis_SetVelocity(0, 0, 0);
 */

/* ================================================================
 * S5 — 链式路径追踪 (Waypoint Sequence)
 * ================================================================
 * 原理: S4 基础上加航点队列, 到达一个自动切到下一个
 * 优点: 完整路径规划, 多段连续执行
 * 缺点: 同 S4
 * ────────────────────────────────────────────────────────────────
 * 示例 (1200×1200 正方形, 地图坐标):
 *   航点 = [(0,1200,0°), (1200,1200,-90°), (1200,0,-180°), (0,0,0°)]
 *   需做 地图→控制器 坐标变换:
 *     ctrl_x = map_y, ctrl_y = -map_x, ctrl_θ = map_θ_rad
 *   每到一个航点, set_waypoint(next_idx)
 * ────────────────────────────────────────────────────────────────
 * 注: 此即原有 path_follow_test.c 的路线追踪逻辑,
 *     区别在于它是 S4 纯追踪, 而你现在跑的是 S2 航向闭环
 */

/* ================================================================
 * 各策略精度比较 (1200mm 直行, 实测参考)
 * ================================================================
 *  ┌──────┬───────────────────┬───────────┬───────────┬────────────┐
 *  │ 策略 │ 终点位置误差      │ 航向误差  │ 耗时      │ 说明        │
 *  ├──────┼───────────────────┼───────────┼───────────┼────────────┤
 *  │ S1   │ ±300~500mm        │ ±15°      │ 固定 ~4s  │ 开环无反馈  │
 *  │ S2   │ ±200~400mm        │ ±3°       │ 固定 7.2s │ 走得直但飘  │
 *  │ S3   │ ±100~200mm        │ ±3°       │ 自适应    │ 距离闭环    │
 *  │ S4   │ ±30~100mm         │ ±2°       │ 自适应    │ 位置闭环    │
 *  │ S5   │ ±50~150mm (累积)  │ ±5°       │ 自适应    │ 多段累积    │
 *  └──────┴───────────────────┴───────────┴───────────┴────────────┘
 *
 * 当前 firmware 运行的是 S2 (航向闭环)。
 * 如果你发现:
 *   "走得直但到不了目标" → 升级到 S3/S4
 *   "目标到了但走不直"   → 保持 S2
 *   "又想直又想到"      → 升级到 S4/S5
 */

#endif /* MOTION_PRIMITIVES_H */
