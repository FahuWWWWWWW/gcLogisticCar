#ifndef CHASSIS_DRIVE_H
#define CHASSIS_DRIVE_H

#include <stdbool.h>
#include <stdint.h>

#define CHASSIS_MOTOR_COUNT 4U
#define CHASSIS_MOTOR_FL 0x01U
#define CHASSIS_MOTOR_FR 0x02U
#define CHASSIS_MOTOR_RL 0x03U
#define CHASSIS_MOTOR_RR 0x04U

#define CHASSIS_DEFAULT_ACC 0U /* Emm 加速度档 0~255 */

/** Emm F6 dir：0=CW，1=CCW（轴端视角）。与 IK 轮速符号无关，仅映射正/反转。 */
#ifndef CHASSIS_MOTOR_DIR_INVERT_FL
#define CHASSIS_MOTOR_DIR_INVERT_FL 0U
#endif
#ifndef CHASSIS_MOTOR_DIR_INVERT_FR
#define CHASSIS_MOTOR_DIR_INVERT_FR 1U
#endif
#ifndef CHASSIS_MOTOR_DIR_INVERT_RL
#define CHASSIS_MOTOR_DIR_INVERT_RL 0U
#endif
#ifndef CHASSIS_MOTOR_DIR_INVERT_RR
#define CHASSIS_MOTOR_DIR_INVERT_RR 1U
#endif

/** 四轮地址表（FL, FR, RL, RR） */
const uint8_t *Chassis_GetMotorIds(void);

/** 麦轮 IK：vx/vy (m/s) wz (rad/s) → 四轮 RPM，含 (L+W) 因子；所有 L/W/R/π 均为理论值 */
void Chassis_SetVelocity(float vx, float vy, float wz);

/** 麦轮 IK：带 Emm 加速度档位 */
void Chassis_SetVelocityEx(float vx, float vy, float wz, uint8_t acc);

/** 保留 RPM 版本兼容 bench/calib（内部 ×0.004032 转 m/s） */
void Chassis_SetVelocityRpm(float vx_rpm, float vy_rpm, float wz_rpm);
void Chassis_SetVelocityExRpm(float vx_rpm, float vy_rpm, float wz_rpm, uint8_t acc);

void Chassis_EStop(void);

/** 逐台 F3 使能/失能（运动前调用一次即可） */
void Chassis_SetEnableAll(bool enable);

/**
 * 四轮同速同步：F6 缓存 + 广播 FF（本车实测可靠路径，手册 §4.7）
 * @param rpm 四轮相同转速；方向由 dir_cw 指定（0=CW）
 */
void Chassis_DriveSyncSameRpm(uint16_t rpm, uint8_t dir_cw);

/** 单电机速度（立即执行，snF=0） */
void Chassis_DriveOne(uint8_t motor_id, uint8_t dir, uint16_t rpm, uint8_t acc);

void Chassis_StopOne(uint8_t motor_id);

uint16_t Chassis_AbsRpm(float v);

/* ---- Yaw 轴位置闭环（航向锁定） ----
 * 启用后 Chassis_SetVelocityEx 将自动读取 IMU Yaw 并叠加 PID 补偿 wz。
 * 外部只需传入 vx/vy，wz 参数将被内部视为附加为点。
 */
/** 启用航向锁定，target_yaw_deg 为目标连续航向角（单位°，来自 BSP_IMU_GetYawContinuous） */
void Chassis_YawLock_Enable(float target_yaw_deg);
/** 更新锁定目标（转弯后调用以设定新航向） */
void Chassis_YawLock_SetTarget(float target_yaw_deg);
/** 关闭航向锁定 */
void Chassis_YawLock_Disable(void);
/** 查询当前航向锁定状态 */
bool Chassis_YawLock_IsEnabled(void);

#endif
