/**
 * @file    chassis_odom.c
 * @brief   麦轮 FK + 互补滤波 + 打滑检测（见 Plan 03-fusion-algorithm）
 */

#include "chassis_odom.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

#define DEG2RAD (M_PI / 180.0f)

/* ---- IMU 角度去环 (3.1)(3.2) ---- */
static void unwrap_imu(ChassisOdom_t *odom, float theta_now_rad)
{
  if (!odom->imu_inited)
  {
    odom->theta_imu_last = theta_now_rad;
    odom->theta_imu_cont = theta_now_rad;
    odom->theta_imu_prev = theta_now_rad;
    odom->imu_inited = 1U;
    return;
  }
  float d = theta_now_rad - odom->theta_imu_last;
  if (d > M_PI)
  {
    d -= 2.0f * M_PI;
  }
  else if (d < -M_PI)
  {
    d += 2.0f * M_PI;
  }
  odom->theta_imu_cont += d;
  odom->theta_imu_last = theta_now_rad;
}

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

  /* 滤波参数（Plan 推荐值） */
  odom->alpha = 0.95f;
  odom->eps_theta_rad = DEG2RAD * 0.5f; /* 0.5° */
  odom->eps_v_mps = 0.044f;             /* C4 2026-05-31: 0.3*max(vx,vy), vmax≈0.145 m/s */
  odom->beta_slip = 0.5f;

  /* 状态量初始化 */
  odom->x_m = 0.0f;
  odom->y_m = 0.0f;
  odom->theta_rad = 0.0f;
  odom->vx_b = 0.0f;
  odom->vy_b = 0.0f;

  /* IMU unwrap 状态 */
  odom->theta_imu_cont = 0.0f;
  odom->theta_imu_last = 0.0f;
  odom->theta_imu_prev = 0.0f;
  odom->omega_imu_rad = 0.0f;
  odom->imu_inited = 0U;

  /* 打滑检测 */
  odom->slip_counter = 0U;
  odom->fault_flag = 0U;

  /* 内部缓存 */
  for (int i = 0; i < 4; i++)
  {
    odom->v_wheel[i] = 0.0f;
  }
}

void ChassisOdom_SetDt(ChassisOdom_t *odom, float dt_s)
{
  if ((odom != NULL) && (dt_s > 0.0f))
  {
    odom->dt_s = dt_s;
  }
}

void ChassisOdom_ResetPose(ChassisOdom_t *odom, float x_m, float y_m, float theta_rad)
{
  if (odom == NULL)
  {
    return;
  }
  odom->x_m = x_m;
  odom->y_m = y_m;
  odom->theta_rad = theta_rad;
  odom->vx_b = 0.0f;
  odom->vy_b = 0.0f;
  odom->slip_counter = 0U;
  odom->fault_flag = 0U;
}

void ChassisOdom_UpdateImu(ChassisOdom_t *odom, float yaw_deg_cont, float omega_dps)
{
  if (odom == NULL)
  {
    return;
  }

  float theta_now_rad = yaw_deg_cont * DEG2RAD;
  odom->omega_imu_rad = omega_dps * DEG2RAD;
  unwrap_imu(odom, theta_now_rad);
}

void ChassisOdom_UpdateWheels(ChassisOdom_t *odom, const float v_wheel_mps[4])
{
  if ((odom == NULL) || (v_wheel_mps == NULL))
  {
    return;
  }

  for (int i = 0; i < 4; i++)
  {
    odom->v_wheel[i] = v_wheel_mps[i];
  }
}

void ChassisOdom_Step(ChassisOdom_t *odom)
{
  if ((odom == NULL) || !odom->imu_inited)
  {
    return;
  }

  /* 1) 正运动学 (1.3) */
  float vFL = odom->v_wheel[0];
  float vFR = odom->v_wheel[1];
  float vRL = odom->v_wheel[2];
  float vRR = odom->v_wheel[3];

  float vx_e = (vFL + vFR + vRL + vRR) * 0.25f;
  float vy_e = (-vFL + vFR + vRL - vRR) * 0.25f;
  float w_enc = (-vFL + vFR - vRL + vRR) / (4.0f * (odom->L_half_m + odom->W_half_m));

  /* 2) 残差检测 (3.4)(3.5)(3.6) */
  float dtheta_imu = odom->theta_imu_cont - odom->theta_imu_prev;
  odom->theta_imu_prev = odom->theta_imu_cont;
  float r_theta = w_enc * odom->dt_s - dtheta_imu;

  float vmax = fabsf(vFL);
  float vmin = fabsf(vFL);
  for (int i = 1; i < 4; i++)
  {
    float a = fabsf(odom->v_wheel[i]);
    if (a > vmax)
      vmax = a;
    if (a < vmin)
      vmin = a;
  }

  uint8_t slip = (fabsf(r_theta) > odom->eps_theta_rad) || ((vmax - vmin) > odom->eps_v_mps);

  if (slip)
  {
    odom->slip_counter++;
    vx_e *= odom->beta_slip;
    vy_e *= odom->beta_slip;
  }
  else if (odom->slip_counter > 0U)
  {
    odom->slip_counter--;
  }
  odom->fault_flag = (odom->slip_counter >= 5U) ? 1U : 0U;

  /* 3) 互补滤波 (3.3)：打滑时直接信任 IMU */
  float theta_pred = odom->theta_rad + odom->omega_imu_rad * odom->dt_s;
  if (slip)
  {
    odom->theta_rad = odom->theta_imu_cont;
  }
  else
  {
    odom->theta_rad = odom->alpha * theta_pred + (1.0f - odom->alpha) * odom->theta_imu_cont;
  }

  /* 4) 中点积分 (1.8) */
  float th_mid = odom->theta_rad - 0.5f * odom->omega_imu_rad * odom->dt_s;
  float c = cosf(th_mid);
  float s = sinf(th_mid);
  odom->x_m += (vx_e * c - vy_e * s) * odom->dt_s;
  odom->y_m += (vx_e * s + vy_e * c) * odom->dt_s;
  odom->vx_b = vx_e;
  odom->vy_b = vy_e;
}
