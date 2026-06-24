#include "position_controller.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

static float normalize_angle(float a)
{
    while (a > M_PI) a -= 2.0f * M_PI;
    while (a < -M_PI) a += 2.0f * M_PI;
    return a;
}

static float clamp(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

void PositionController_Init(PositionController_t *ctrl)
{
    if (ctrl == NULL) return;

    /*
     * 所有物理量已统一为 米(m) / 弧度(rad) / 秒(s)
     * 增益 kp_v / kp_w 的量纲为 (1/s)，不受单位换算影响
     *
     * 速度限幅：
     *   max_v_linear = 0.5 m/s — 比赛典型巡航速度
     *   min_v_linear = 0.01 m/s — 接近目标时最低速度，防止积分步长冲过
     *   max_v_angular = 1.0 rad/s ≈ 57°/s — 转弯速度
     *
     * 到达判据：
     *   pos_tolerance = 0.1 m (10cm) — 位置闭环精度
     *   angle_tolerance = 0.087 rad (5°) — 航向到位精度
     *   blend_dist = 0.2 m — 距目标 20cm 内开始提前转目标航向
     */
    ctrl->kp_v = 0.3f;
    ctrl->kp_w = 1.5f;

    ctrl->max_v_linear = 0.5f;
    ctrl->min_v_linear = 0.01f;
    ctrl->max_v_angular = 1.0f;

    ctrl->pos_tolerance = 0.1f;
    ctrl->angle_tolerance = 0.087f;
    ctrl->blend_dist = 0.2f;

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
    if (!PositionController_CheckBounds(x, y)) return false;

    ctrl->target_x = x;
    ctrl->target_y = y;
    ctrl->target_theta = normalize_angle(theta);
    ctrl->target_valid = true;
    ctrl->reached = false;
    return true;
}

bool PositionController_Update(
    PositionController_t *ctrl,
    float x_m, float y_m, float theta_rad,
    float *vx_out, float *vy_out, float *wz_out)
{
    if (ctrl == NULL || vx_out == NULL || vy_out == NULL || wz_out == NULL)
    {
        return false;
    }
    if (!ctrl->target_valid || ctrl->reached)
    {
        *vx_out = 0.0f; *vy_out = 0.0f; *wz_out = 0.0f;
        return false;
    }

    float dx = ctrl->target_x - x_m;
    float dy = ctrl->target_y - y_m;
    float rho = sqrtf(dx * dx + dy * dy);
    float theta_app = atan2f(dy, dx);

    /* Blend heading toward target_theta when close to arrival */
    float theta_des;
    if (rho < ctrl->blend_dist)
    {
        float alpha = rho / ctrl->blend_dist;
        float d = normalize_angle(ctrl->target_theta - theta_app);
        theta_des = normalize_angle(theta_app + alpha * d);
    }
    else
    {
        theta_des = theta_app;
    }

    float theta_err = normalize_angle(theta_des - theta_rad);

    /* If facing away from target, rotate in place */
    if (fabsf(theta_err) > M_PI / 2.0f)
    {
        *vx_out = 0.0f;
        *wz_out = clamp(ctrl->kp_w * theta_err, -ctrl->max_v_angular, ctrl->max_v_angular);
    }
    else
    {
        *vx_out = clamp(ctrl->kp_v * rho * cosf(theta_err),
                        0.0f, ctrl->max_v_linear);
        if (*vx_out > 0.0f && *vx_out < ctrl->min_v_linear) {
            *vx_out = ctrl->min_v_linear;
        }
        *wz_out = clamp(ctrl->kp_w * theta_err,
                        -ctrl->max_v_angular, ctrl->max_v_angular);
    }
    *vy_out = 0.0f;

    if (rho < ctrl->pos_tolerance && fabsf(theta_err) < ctrl->angle_tolerance)
    {
        ctrl->reached = true;
        *vx_out = 0.0f; *vy_out = 0.0f; *wz_out = 0.0f;
        return false;
    }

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
