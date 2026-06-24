/**
 * @file    chassis_odom.h
 * @brief   麦轮 FK + 互补滤波 + 打滑检测（见 Plan 03-fusion-algorithm）
 */

#ifndef CHASSIS_ODOM_H
#define CHASSIS_ODOM_H

#include <stdint.h>
#include <stdbool.h>

typedef struct
{
  /* 几何参数 */
  float L_half_m;
  float W_half_m;
  float wheel_r_m;
  float dt_s;

  /* 滤波参数 */
  float alpha;         /* 互补滤波权重, 0.95 推荐 */
  float eps_theta_rad; /* 角度残差阈值, rad */
  float eps_v_mps;     /* 单轮速度极差阈值, m/s */
  float beta_slip;     /* 打滑时 vx,vy 衰减系数, 0.5 */

  /* 状态量 */
  float x_m;
  float y_m;
  float theta_rad; /* 融合后的航向角 */
  float vx_b;      /* 本体系融合速度 */
  float vy_b;

  /* IMU unwrap 状态 */
  float theta_imu_cont; /* unwrap 后的 IMU 角度 */
  float theta_imu_last; /* 上一帧原始 IMU */
  float omega_imu_rad;  /* 当前帧 IMU 角速度 */
  uint8_t imu_inited;

  /* 打滑检测 */
  uint32_t slip_counter;
  uint8_t fault_flag;

  /* 内部缓存 */
  float v_wheel[4];       /* 最新轮速 */
  float theta_imu_prev;   /* 用于计算 dtheta_imu */

  /* 旋转检测：gyro_z 超过此阈值时冻结 FK 的 XY 积分 */
  float gyro_z_dps;
} ChassisOdom_t;

void ChassisOdom_Init(ChassisOdom_t *odom, float L_half_m, float W_half_m, float wheel_r_m);
void ChassisOdom_SetDt(ChassisOdom_t *odom, float dt_s);
void ChassisOdom_UpdateImu(ChassisOdom_t *odom, float yaw_deg_cont);
void ChassisOdom_UpdateWheels(ChassisOdom_t *odom, const float v_wheel_mps[4]);
void ChassisOdom_Step(ChassisOdom_t *odom);

/** 将位姿重置为给定值（不破坏 IMU unwrap 状态） */
void ChassisOdom_ResetPose(ChassisOdom_t *odom, float x_m, float y_m, float theta_rad);

#endif
