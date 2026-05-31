/**
 * @file    odom_state.h
 * @brief   里程计快照（T3 写，T4/T7 读）
 */

#ifndef ODOM_STATE_H
#define ODOM_STATE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
  float x_m;
  float y_m;
  float theta_rad;
  float yaw_deg;
  float gyro_z_dps;
  uint32_t timestamp_ms;
  bool valid;
} OdomState_t;

void OdomState_Init(void);
void OdomState_Update(const OdomState_t *state);
bool OdomState_Get(OdomState_t *state);

/** T4/C5：请求 T3 将积分位姿清零（下一周期生效） */
void OdomState_RequestReset(void);
uint8_t OdomState_ConsumeResetPending(void);

#endif
