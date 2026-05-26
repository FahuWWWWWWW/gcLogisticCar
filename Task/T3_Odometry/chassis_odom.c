/**
 * @file    chassis_odom.c
 */

#include "chassis_odom.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

#define DEG2RAD (M_PI / 180.0f)

void ChassisOdom_Init(ChassisOdom_t *odom, float L_half_m, float W_half_m, float wheel_r_m)
{
  if (odom == NULL)
  {
    return;
  }
  odom->L_half_m = L_half_m;
  odom->W_half_m = W_half_m;
  odom->wheel_r_m = wheel_r_m;
  odom->dt_s = 0.01f;
  odom->x_m = 0.0f;
  odom->y_m = 0.0f;
  odom->theta_rad = 0.0f;
  odom->imu_inited = 0U;
}

void ChassisOdom_SetDt(ChassisOdom_t *odom, float dt_s)
{
  if ((odom != NULL) && (dt_s > 0.0f))
  {
    odom->dt_s = dt_s;
  }
}

void ChassisOdom_UpdateImu(ChassisOdom_t *odom, float yaw_deg_cont)
{
  if (odom == NULL)
  {
    return;
  }

  odom->theta_rad = yaw_deg_cont * DEG2RAD;
  odom->imu_inited = 1U;
}

void ChassisOdom_UpdateWheels(ChassisOdom_t *odom, const float v_wheel_mps[4])
{
  float vx_b;
  float vy_b;
  float c;
  float s;

  if ((odom == NULL) || (v_wheel_mps == NULL) || !odom->imu_inited)
  {
    return;
  }

  vx_b = (v_wheel_mps[0] + v_wheel_mps[1] + v_wheel_mps[2] + v_wheel_mps[3]) * 0.25f;
  vy_b = (-v_wheel_mps[0] + v_wheel_mps[1] + v_wheel_mps[2] - v_wheel_mps[3]) * 0.25f;

  c = cosf(odom->theta_rad);
  s = sinf(odom->theta_rad);
  odom->x_m += (vx_b * c - vy_b * s) * odom->dt_s;
  odom->y_m += (vx_b * s + vy_b * c) * odom->dt_s;
}
