/**
 * @file    chassis_odom.c
 * @brief   极简麦克纳姆轮正运动学 (FK) 与里程计解算实现
 */

#include "chassis_odom.h"
#include <math.h>
#include "chassis_config.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

// 角度转弧度系数
#define DEG2RAD (M_PI / 180.0f)

/**
 * @brief  里程计初始化函数，设定底盘几何常数并清除累计位姿。
 * @param  odom:       里程计结构体指针
 * @param  L_half_m:   半轴距 (m)
 * @param  W_half_m:   半轮距 (m)
 * @param  wheel_r_m:  麦轮滚动半径 (m)
 * @retval 无
 */
void ChassisOdom_Init(ChassisOdom_t *odom, float L_half_m, float W_half_m, float wheel_r_m)
{
  if (odom == NULL)
  {
    return;
  }
  odom->L_half_m = L_half_m;
  odom->W_half_m = W_half_m;
  odom->wheel_r_m = wheel_r_m;
  odom->dt_s = 0.01f;        // 默认更新周期 100Hz = 0.01秒
  odom->x_m = 0.0f;          // 清零世界坐标系 X
  odom->y_m = 0.0f;          // 清零世界坐标系 Y
  odom->theta_rad = 0.0f;    // 清零绝对偏航角 theta
  odom->gyro_z_dps = 0.0f;   // 初始化陀螺仪角速度
  odom->imu_inited = 0U;     // 初始状态置为等待 IMU 零点就绪
}

/**
 * @brief  设定里程计采样更新周期。
 * @param  odom: 里程计结构体指针
 * @param  dt_s: 采样周期 (秒)，100Hz 对应 0.01f
 * @retval 无
 */
void ChassisOdom_SetDt(ChassisOdom_t *odom, float dt_s)
{
  if ((odom != NULL) && (dt_s > 0.0f))
  {
    odom->dt_s = dt_s;
  }
}

/**
 * @brief  通过陀螺仪传感器更新里程计的绝对偏航角 θ。
 * @param  odom:         里程计结构体指针
 * @param  yaw_deg_cont: 连续航向角值（已消除 ±180° 翻转跳变，单位：度）
 * @retval 无
 */
void ChassisOdom_UpdateImu(ChassisOdom_t *odom, float yaw_deg_cont)
{
  if (odom == NULL)
  {
    return;
  }

  // 将角度转为弧度直接存入 theta_rad 变量中，主导坐标系旋转变换
  odom->theta_rad = yaw_deg_cont * DEG2RAD;
  odom->imu_inited = 1U; // 标记 IMU 数据已成功初始化，允许里程计累加
}

/**
 * @brief  输入 4 轮的物理线速度，通过正运动学 (FK) 解算并更新世界系下的 X/Y 位姿。
 * @param  odom:        里程计结构体指针
 * @param  v_wheel_mps: 四个轮子的线速度数组 (FL, FR, RL, RR)，单位：m/s
 * @note   调用此函数前必须确保已调用过 ChassisOdom_UpdateImu。
 * @retval 无
 */
void ChassisOdom_UpdateWheels(ChassisOdom_t *odom, const float v_wheel_mps[4])
{
  float vx_b; // 车体系下的前进方向速度 vx (m/s)
  float vy_b; // 车体系下的平移方向速度 vy (m/s)
  float c;    // cos(theta)
  float s;    // sin(theta)

  // 保护校验：必须有合法指针，且 IMU 角度输入已就绪，防止上电阶段坐标方向错乱
  if ((odom == NULL) || (v_wheel_mps == NULL) || !odom->imu_inited)
  {
    return;
  }

  /* =========================================================================
   * 1. 麦克纳姆轮正运动学 (FK) 公式 (Raw)
   * =========================================================================
   */
  float vx_raw = (v_wheel_mps[0] + v_wheel_mps[1] + v_wheel_mps[2] + v_wheel_mps[3]) * 0.25f;
  float vy_raw = (-v_wheel_mps[0] + v_wheel_mps[1] + v_wheel_mps[2] - v_wheel_mps[3]) * 0.25f;
  float wz_raw = (-v_wheel_mps[0] + v_wheel_mps[1] - v_wheel_mps[2] + v_wheel_mps[3]) / (4.0f * (odom->L_half_m + odom->W_half_m));

  /* 3x3 运动学解耦标定矩阵变换 (计算真实物理速度) */
  vx_b = CHASSIS_K_XX * vx_raw + CHASSIS_K_XY * vy_raw + CHASSIS_K_XW * wz_raw;
  vy_b = CHASSIS_K_YX * vx_raw + CHASSIS_K_YY * vy_raw + CHASSIS_K_YW * wz_raw;

  /* 2026-06-24: 信任因子已禁用，参见 T7 2.5m 过冲修复 */

  /* =========================================================================
   * 2. 世界坐标系投影与一阶积分累加
   * =========================================================================
   * 将车体系下的速度向量旋转 theta 弧度投影到世界坐标系下：
   * dX = vx_b * cos(theta) - vy_b * sin(theta)
   * dY = vx_b * sin(theta) + vy_b * cos(theta)
   */
  c = cosf(odom->theta_rad);
  s = sinf(odom->theta_rad);
  
  odom->x_m += (vx_b * c - vy_b * s) * odom->dt_s; // 累加世界坐标系 X
  odom->y_m += (vx_b * s + vy_b * c) * odom->dt_s; // 累加世界坐标系 Y
}

void ChassisOdom_ResetPose(ChassisOdom_t *odom, float x_m, float y_m, float theta_rad)
{
  if (odom == NULL) return;
  odom->x_m = x_m;
  odom->y_m = y_m;
  odom->theta_rad = theta_rad;
  odom->imu_inited = 1U;
}
