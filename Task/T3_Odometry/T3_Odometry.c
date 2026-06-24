/**
 * @file    T3_Odometry.c
 * @brief   100Hz 里程计主任务：融合读取 T2 轮速正解与 T1 陀螺仪绝对朝向
 */

#include "T3_Odometry.h"
#include "T2_Encoder_Rx.h"
#include "bsp_imu.h"
#include "chassis_odom.h"
#include "odom_state.h"
#include "rtt_channel.h"
#include "waypoint_controller.h"
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

/* ==========================================
 * 里程计独立几何参数 (与 T4_Chassis_Ctrl 相同，标定完需保持一致)
 * ==========================================
 * ODOM_L_HALF_M  : 半轴距 (m)
 * ODOM_W_HALF_M  : 半轮距 (m)
 * ODOM_WHEEL_R_M : 轮半径 (m)
 */
#include "chassis_config.h"

// 里程计解算更新率 (100Hz = 10ms/次)
#define T3_ODOM_HZ           100U
/**
 * @brief  里程计核心 FreeRTOS 任务函数。
 * @param  argument: 任务传入参数 (未使用)
 * @retval 无
 */
void T3_Odometry_Task(void *argument)
{
  (void)argument;

  ChassisOdom_t odom;                         // 里程计正解物理状态机
  TickType_t last_wake = xTaskGetTickCount(); // 记录上一次唤醒时间，用于绝对延时 API
  uint32_t log_tick = (uint32_t)last_wake;    // 辅助记录日志打印时刻
  uint32_t imu_ok = 0U;                       // IMU 成功读取计数器
  uint32_t imu_miss = 0U;                     // IMU 读取丢失计数器

  // 1. 初始化里程计快照共享全局缓存 (供 T4, T7 等其它任务读取)
  OdomState_Init();
  
  // 2. 初始化正运动学解算器配置，并配置解算周期 dt = 0.01s
  ChassisOdom_Init(&odom, ODOM_L_HALF_M, ODOM_W_HALF_M, ODOM_WHEEL_R_M);
  ChassisOdom_SetDt(&odom, 1.0f / (float)T3_ODOM_HZ);

  osDelay(300);

  // 3. 100Hz 主任务解算循环
  for (;;)
  {
    IMU_Data_t imu;                               // 存储陀螺仪姿态临时变量
    OdomState_t snap;                             // 准备写入全局快照的结构体
    float v_wheel[4] = {0.0f, 0.0f, 0.0f, 0.0f};  // 存储 4 轮物理速度的数组 (m/s)

    // 3.1 从 T2 任务的共享线程安全缓冲区获取当前 4 轮的速度值
    (void)T2_GetWheelSpeedMps(v_wheel);

    // 3.2 尝试从 BSP IMU 的 DMA 接收双缓冲中获取绝对朝向 Yaw 数据
    bool has_imu = BSP_IMU_GetPose(&imu);
    if (has_imu)
    {
      imu_ok++;
      
      // 3.2.1 使用高精度陀螺仪绝对 Yaw 弧度更新里程计结构体中的偏航角 (消除轮子打滑漂移)
      ChassisOdom_UpdateImu(&odom, imu.yaw_deg_cont);

      // 3.2.1b 写入 gyro_z 用于旋转检测（在 UpdateWheels 中冻结 FK 的 XY 积分）
      odom.gyro_z_dps = imu.gyro_z_dps;
    }
    else
    {
      imu_miss++; // IMU 无效帧，仅跳过姿态更新
    }

    // 只要 IMU 初始化成功过，不论本次周期 IMU 是否更新，都必须累加车轮正解位移
    if (odom.imu_inited)
    {
      // 3.2.2 传入 4 轮实际速度，执行正运动学 FK 积分计算，求解 X 和 Y 坐标累加
      // 如果当前是纯原地旋转对齐阶段（FINAL_ALIGN），物理上本无平移，
      // 强制使用零线速度进行积分，防止轮子剧烈打滑引入伪平移定位漂移。
      if (Waypoint_GetPhase() == WP_FINAL_ALIGN)
      {
        float zero_v[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        ChassisOdom_UpdateWheels(&odom, zero_v);
      }
      else
      {
        ChassisOdom_UpdateWheels(&odom, v_wheel);
      }

      // 3.2.3 构造本周期的最新位姿快照并更新共享缓存
      snap.x_m = odom.x_m;
      snap.y_m = odom.y_m;
      snap.theta_rad = odom.theta_rad;
      snap.yaw_deg = has_imu ? imu.yaw_deg : (odom.theta_rad * 180.0f / M_PI);
      snap.gyro_z_dps = has_imu ? imu.gyro_z_dps : 0.0f;
      snap.timestamp_ms = has_imu ? imu.timestamp_ms : osKernelGetTickCount();
      snap.valid = true;
      OdomState_Update(&snap);
    }

    // 3.2b 消费外部复位请求（T7 PathFollowTest 启动时请求重置里程计至起点）
    if (OdomState_ConsumeResetPending())
    {
      ChassisOdom_ResetPose(&odom, 0.0f, 0.0f, odom.theta_rad);
      OdomState_t r;
      r.x_m = 0.0f;
      r.y_m = 0.0f;
      r.theta_rad = odom.theta_rad;
      r.yaw_deg = 0.0f;
      r.gyro_z_dps = 0.0f;
      r.timestamp_ms = 0U;
      r.valid = true;
      OdomState_Update(&r);
    }

    // 3.3 周期性打印里程计快照 (T7 ALIVE 已有定位信息, T3 仅保留 IMU 状态)
    {
      uint32_t now = osKernelGetTickCount();
      if ((now - log_tick) >= pdMS_TO_TICKS(2000U))
      {
        log_tick = now;
        RTT_LOG_T3("[T3] ok=%lu miss=%lu x=%d y=%d yaw=%d gz=%d\n",
                   (unsigned long)imu_ok,
                   (unsigned long)imu_miss,
                   (int)(odom.x_m * 1000.0f),
                   (int)(odom.y_m * 1000.0f),
                   (int)(imu.yaw_deg),
                   (int)(imu.gyro_z_dps));
      }
    }

    // 3.4 绝对延时以维持严格的 100Hz 执行主频
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(1000U / T3_ODOM_HZ));
  }
}
