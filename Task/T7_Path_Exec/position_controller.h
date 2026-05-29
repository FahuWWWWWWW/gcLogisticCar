/**
 * @file    position_controller.h
 * @brief   位置控制器 - 目标位置 → 速度指令
 * 
 * 功能：
 * - 接收目标位置 (x_target, y_target, theta_target)
 * - 基于当前位姿计算位置误差
 * - 通过 PID 控制器生成速度指令 (vx, vy, wz)
 * - 发送速度指令到 T4 底盘控制
 */

#ifndef POSITION_CONTROLLER_H
#define POSITION_CONTROLLER_H

#include <stdint.h>
#include <stdbool.h>

/* 地图边界限制（可通过宏切换） */
#ifdef USE_COMPETITION_MAP
  #define MAP_X_MIN  0.0f
  #define MAP_X_MAX  4.0f    /* 赛场 4m × 3m */
  #define MAP_Y_MIN  0.0f
  #define MAP_Y_MAX  3.0f
#else
  #define MAP_X_MIN  -10.0f  /* 无限制模式 */
  #define MAP_X_MAX  10.0f
  #define MAP_Y_MIN  -10.0f
  #define MAP_Y_MAX  10.0f
#endif

/* 控制器参数 */
typedef struct
{
  /* PID 参数 */
  float kp_x;              /* X 方向比例系数 */
  float kp_y;              /* Y 方向比例系数 */
  float kp_theta;          /* 角度比例系数 */
  
  /* 速度限制 */
  float max_v_linear;      /* 最大线速度 m/s */
  float max_v_angular;     /* 最大角速度 rad/s */
  
  /* 到达判据 */
  float pos_tolerance;     /* 位置容差 m */
  float angle_tolerance;   /* 角度容差 rad */
  
  /* 内部状态 */
  float target_x;
  float target_y;
  float target_theta;
  bool target_valid;
  bool reached;
  
} PositionController_t;

/* 目标位置命令 */
typedef struct
{
  float x;                 /* 目标 X 坐标 (m) */
  float y;                 /* 目标 Y 坐标 (m) */
  float theta;             /* 目标航向角 (rad) */
  uint8_t seq;             /* 命令序列号 */
  bool valid;              /* 命令有效标志 */
} TargetPose_t;

/**
 * @brief 初始化位置控制器
 * @param ctrl 控制器结构体指针
 */
void PositionController_Init(PositionController_t *ctrl);

/**
 * @brief 设置目标位置
 * @param ctrl 控制器结构体指针
 * @param x 目标 X 坐标 (m)
 * @param y 目标 Y 坐标 (m)
 * @param theta 目标航向角 (rad)
 * @return true=设置成功, false=超出地图边界
 */
bool PositionController_SetTarget(PositionController_t *ctrl, float x, float y, float theta);

/**
 * @brief 位置控制器更新（周期调用）
 * @param ctrl 控制器结构体指针
 * @param x_current 当前 X 坐标 (m)
 * @param y_current 当前 Y 坐标 (m)
 * @param theta_current 当前航向角 (rad)
 * @param vx_out 输出：X 方向速度指令 (m/s)
 * @param vy_out 输出：Y 方向速度指令 (m/s)
 * @param wz_out 输出：角速度指令 (rad/s)
 * @return true=正在控制, false=已到达或无目标
 */
bool PositionController_Update(
    PositionController_t *ctrl,
    float x_current, float y_current, float theta_current,
    float *vx_out, float *vy_out, float *wz_out
);

/**
 * @brief 检查是否到达目标
 * @param ctrl 控制器结构体指针
 * @return true=已到达, false=未到达
 */
bool PositionController_IsReached(const PositionController_t *ctrl);

/**
 * @brief 清除目标
 * @param ctrl 控制器结构体指针
 */
void PositionController_ClearTarget(PositionController_t *ctrl);

/**
 * @brief 检查坐标是否在地图边界内
 * @param x X 坐标
 * @param y Y 坐标
 * @return true=在边界内, false=超出边界
 */
bool PositionController_CheckBounds(float x, float y);

#endif /* POSITION_CONTROLLER_H */
