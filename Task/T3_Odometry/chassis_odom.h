/**
 * @file    chassis_odom.h
 * @brief   极简麦轮 FK + IMU 航向（见 Plan 05-simple-fk）
 */

#ifndef CHASSIS_ODOM_H
#define CHASSIS_ODOM_H

#include <stdint.h>

typedef struct
{
  float L_half_m;
  float W_half_m;
  float wheel_r_m;
  float dt_s;
  float x_m;
  float y_m;
  float theta_rad;
  uint8_t imu_inited;
} ChassisOdom_t;

void ChassisOdom_Init(ChassisOdom_t *odom, float L_half_m, float W_half_m, float wheel_r_m);
void ChassisOdom_SetDt(ChassisOdom_t *odom, float dt_s);
void ChassisOdom_UpdateImu(ChassisOdom_t *odom, float yaw_deg_cont);
void ChassisOdom_UpdateWheels(ChassisOdom_t *odom, const float v_wheel_mps[4]);

#endif
