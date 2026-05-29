/**
 * @file    position_controller.c
 * @brief   位置控制器实现
 */

#include "position_controller.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

/* 角度归一化到 [-π, π] */
static float normalize_angle(float angle)
{
    while (angle > M_PI) angle -= 2.0f * M_PI;
    while (angle < -M_PI) angle += 2.0f * M_PI;
    return angle;
}

/* 限幅函数 */
static float clamp(float value, float min_val, float max_val)
{
    if (value > max_val) return max_val;
    if (value < min_val) return min_val;
    return value;
}

void PositionController_Init(PositionController_t *ctrl)
{
    if (ctrl == NULL) return;
    
    /* 默认 PID 参数（需根据实车调整） */
    ctrl->kp_x = 0.5f;           /* X 方向比例系数 */
    ctrl->kp_y = 0.5f;           /* Y 方向比例系数 */
    ctrl->kp_theta = 1.0f;       /* 角度比例系数 */
    
    /* 速度限制 */
    ctrl->max_v_linear = 0.5f;   /* 最大线速度 0.5 m/s */
    ctrl->max_v_angular = 1.0f;  /* 最大角速度 1.0 rad/s (~57°/s) */
    
    /* 到达判据 */
    ctrl->pos_tolerance = 0.05f;    /* 位置容差 5 cm */
    ctrl->angle_tolerance = 0.087f; /* 角度容差 5° */
    
    /* 状态初始化 */
    ctrl->target_x = 0.0f;
    ctrl->target_y = 0.0f;
    ctrl->target_theta = 0.0f;
    ctrl->target_valid = false;
    ctrl->reached = false;
}

bool PositionController_CheckBounds(float x, float y)
{
    return (x >= MAP_X_MIN && x <= MAP_X_MAX &&
            y >= MAP_Y_MIN && y <= MAP_Y_MAX);
}

bool PositionController_SetTarget(PositionController_t *ctrl, float x, float y, float theta)
{
    if (ctrl == NULL) return false;
    
    /* 检查边界 */
    if (!PositionController_CheckBounds(x, y)) {
        return false;
    }
    
    ctrl->target_x = x;
    ctrl->target_y = y;
    ctrl->target_theta = normalize_angle(theta);
    ctrl->target_valid = true;
    ctrl->reached = false;
    
    return true;
}

bool PositionController_Update(
    PositionController_t *ctrl,
    float x_current, float y_current, float theta_current,
    float *vx_out, float *vy_out, float *wz_out
)
{
    if (ctrl == NULL || vx_out == NULL || vy_out == NULL || wz_out == NULL) {
        return false;
    }
    
    /* 无目标或已到达 */
    if (!ctrl->target_valid || ctrl->reached) {
        *vx_out = 0.0f;
        *vy_out = 0.0f;
        *wz_out = 0.0f;
        return false;
    }
    
    /* 计算位置误差（世界坐标系） */
    float error_x_world = ctrl->target_x - x_current;
    float error_y_world = ctrl->target_y - y_current;
    float error_theta = normalize_angle(ctrl->target_theta - theta_current);
    
    /* 计算位置误差距离 */
    float error_dist = sqrtf(error_x_world * error_x_world + error_y_world * error_y_world);
    
    /* 到达判据 */
    if (error_dist < ctrl->pos_tolerance && fabsf(error_theta) < ctrl->angle_tolerance) {
        ctrl->reached = true;
        *vx_out = 0.0f;
        *vy_out = 0.0f;
        *wz_out = 0.0f;
        return false;
    }
    
    /* 将世界坐标系误差转换到车体坐标系 */
    float cos_theta = cosf(theta_current);
    float sin_theta = sinf(theta_current);
    float error_x_body = error_x_world * cos_theta + error_y_world * sin_theta;
    float error_y_body = -error_x_world * sin_theta + error_y_world * cos_theta;
    
    /* PID 控制（简化为 P 控制） */
    float vx_cmd = ctrl->kp_x * error_x_body;
    float vy_cmd = ctrl->kp_y * error_y_body;
    float wz_cmd = ctrl->kp_theta * error_theta;
    
    /* 速度限幅 */
    float v_linear = sqrtf(vx_cmd * vx_cmd + vy_cmd * vy_cmd);
    if (v_linear > ctrl->max_v_linear) {
        float scale = ctrl->max_v_linear / v_linear;
        vx_cmd *= scale;
        vy_cmd *= scale;
    }
    wz_cmd = clamp(wz_cmd, -ctrl->max_v_angular, ctrl->max_v_angular);
    
    /* 输出速度指令 */
    *vx_out = vx_cmd;
    *vy_out = vy_cmd;
    *wz_out = wz_cmd;
    
    return true;
}

bool PositionController_IsReached(const PositionController_t *ctrl)
{
    if (ctrl == NULL) return false;
    return ctrl->reached;
}

void PositionController_ClearTarget(PositionController_t *ctrl)
{
    if (ctrl == NULL) return;
    ctrl->target_valid = false;
    ctrl->reached = false;
}
