/**
 * @file    pid_controller.h
 * @brief   简单PID控制器（用于姿态控制）
 */

#ifndef PID_CONTROLLER_H
#define PID_CONTROLLER_H

#include <stdint.h>
#include <stdbool.h>

typedef struct
{
  float kp;           /* 比例系数 */
  float ki;           /* 积分系数 */
  float kd;           /* 微分系数 */
  
  float target;       /* 目标值 */
  float integral;     /* 积分累积 */
  float prev_error;   /* 上次误差 */
  
  float integral_max; /* 积分限幅 */
  float output_max;   /* 输出限幅 */
  
  uint8_t initialized; /* 是否已初始化 */
} PID_Controller_t;

/**
 * @brief 初始化PID控制器
 * @param pid PID控制器结构体指针
 * @param kp 比例系数
 * @param ki 积分系数
 * @param kd 微分系数
 * @param integral_max 积分限幅值
 * @param output_max 输出限幅值
 */
void PID_Init(PID_Controller_t *pid, float kp, float ki, float kd, 
              float integral_max, float output_max);

/**
 * @brief 设置目标值
 * @param pid PID控制器结构体指针
 * @param target 目标值
 */
void PID_SetTarget(PID_Controller_t *pid, float target);

/**
 * @brief 计算PID输出
 * @param pid PID控制器结构体指针
 * @param current 当前值
 * @param dt 时间间隔（秒）
 * @return PID输出值
 */
float PID_Calculate(PID_Controller_t *pid, float current, float dt);

/** 由调用方提供已算好的误差（航向等环形量请先 normalize） */
float PID_CalculateError(PID_Controller_t *pid, float error, float dt);

/**
 * @brief 重置PID控制器（清除积分和历史误差）
 * @param pid PID控制器结构体指针
 */
void PID_Reset(PID_Controller_t *pid);

#endif /* PID_CONTROLLER_H */
