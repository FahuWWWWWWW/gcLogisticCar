#ifndef POSITION_CONTROLLER_H
#define POSITION_CONTROLLER_H

#include <stdint.h>
#include <stdbool.h>

/*
 * 地图边界（m）
 * 比赛场地通常 3m×4m，±10m 留足余量
 */
#define MAP_X_MIN  -10.0f
#define MAP_X_MAX   10.0f
#define MAP_Y_MIN  -10.0f
#define MAP_Y_MAX   10.0f

/*
 * 控制器参数
 *
 * 所有距离/位置单位：米（m）
 * 所有角度单位：弧度（rad）
 * 线速度单位：米/秒（m/s）—— 输出可直接传入 Chassis_SetVelocity(vx, vy, wz)
 */
typedef struct
{
    /* 增益 */
    float kp_v;              /* 前向速度增益 (1/s) */
    float kp_w;              /* 角速度增益 (1/s) */

    /* 限幅 */
    float max_v_linear;      /* 最大线速度 (m/s) */
    float min_v_linear;      /* 最低接近速度 (m/s)，避免惯性冲过 */
    float max_v_angular;     /* 最大角速度 (rad/s) */

    /* 到达判据 */
    float pos_tolerance;     /* 位置容差 (m)，默认 0.1m = 10cm */
    float angle_tolerance;   /* 角度容差 (rad)，默认 0.087rad ≈ 5° */
    float blend_dist;        /* 航向融合起始距离 (m)，距目标小于此值开始转目标航向 */

    /* 内部状态 */
    float target_x;          /* 目标 X (m，世界坐标系) */
    float target_y;          /* 目标 Y (m，世界坐标系) */
    float target_theta;      /* 目标航向 (rad) */
    bool target_valid;       /* 目标已设置 */
    bool reached;            /* 已到达目标容差内 */

} PositionController_t;

void PositionController_Init(PositionController_t *ctrl);

/**
 * 设目标位姿
 * @param x     目标 X (m，世界坐标系)
 * @param y     目标 Y (m，世界坐标系)
 * @param theta 目标航向 (rad)，范围 ±PI
 * @return true=设置成功，false=超出地图边界
 */
bool PositionController_SetTarget(PositionController_t *ctrl, float x, float y, float theta);

/**
 * 纯追踪更新（周期调用，建议 50Hz）
 *
 * 控制律：
 *   dx = target_x - x,  dy = target_y - y
 *   rho = sqrt(dx² + dy²)
 *   theta_des = atan2(dy, dx)，接近时 blend 到 target_theta
 *   theta_err = normalize(theta_des - theta_rad)
 *   若背向目标：原地旋转
 *   否则：vx = clamp(kp_v * rho * cos(theta_err), 0, max_v_linear)
 *         wz = clamp(kp_w * theta_err, -max_v_angular, max_v_angular)
 *         vy = 0（纯前向，无侧移）
 *
 * @param ctrl      控制器实例
 * @param x_m       当前里程计 X (m)
 * @param y_m       当前里程计 Y (m)
 * @param theta_rad 当前航向 (rad)
 * @param vx_out    输出：前向速度 (m/s)，可直接送 Chassis_SetVelocity
 * @param vy_out    输出：侧向速度（始终 0）
 * @param wz_out    输出：角速度 (rad/s)
 * @return true=运动中，false=已到达或无目标
 */
bool PositionController_Update(
    PositionController_t *ctrl,
    float x_m, float y_m, float theta_rad,
    float *vx_out, float *vy_out, float *wz_out
);

bool PositionController_IsReached(const PositionController_t *ctrl);
void PositionController_ClearTarget(PositionController_t *ctrl);
bool PositionController_CheckBounds(float x, float y);

#endif
