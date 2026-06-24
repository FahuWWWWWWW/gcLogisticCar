/**
 * @file    T7_Path_Exec.c
 * @brief   T7 任务：多航点自动路径执行与点到点（P2P）导航调度
 *
 * @details
 *   本文件是路径执行层的顶层调度器，职责如下：
 *
 *   【编译开关模式】
 *   - 若定义了宏 T7_PATH_FOLLOW_TEST_ON_BOOT：
 *     上电后 7 秒等待 IMU 稳定，然后自动顺序执行 g_test_waypoints[] 中的全部航点。
 *     适用于调试/比赛自动跑图模式。
 *   - 若未定义（默认）：
 *     T7 任务进入纯等待循环，不执行任何运动。
 *     外部可通过 T7_SetTargetPose() 逐一下发目标点（Pi 控制模式）。
 *
 *   【主控制循环（50Hz）】
 *   每个控制 tick 执行：
 *     1. 检查里程计有效性。
 *     2. 调用 Waypoint_Update() 执行当前航段的 CTE 寻迹控制。
 *     3. 若 Waypoint_GetPhase() == WP_DONE，自动调度下一个航点。
 *     4. 全部航点完成后，启用 YawLock 保持当前朝向，停止底盘。
 *
 * @note
 *   本任务与 T4_Chassis_Ctrl 任务由 freertos.c 同时创建。
 *   T7 负责路径规划与速度下发，T4 负责上电初始化与标定，二者并行运行。
 *
 * @see waypoint_controller.c 中的 WP_CRUISE / WP_FINAL_ALIGN 状态机实现
 * @see chassis_drive.c 中的 YawLock IMU 闭环实现
 */

#include "T7_Path_Exec.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include "odom_state.h"
#include "waypoint_controller.h"
#include "chassis_drive.h"
#include "path_follow_test.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

/* ============================================================
 * 目标位姿类型定义
 * ============================================================ */

/**
 * @brief  单个航点的目标位姿描述（坐标单位：m；朝向单位：rad）
 */
typedef struct
{
  float x_m;      /**< 目标 X 坐标（m，世界坐标系，以起点为原点） */
  float y_m;      /**< 目标 Y 坐标（m，世界坐标系） */
  float yaw_rad;  /**< 到达时的目标朝向角（rad，0 = 正前方，CCW 为正） */
} TargetPose_t;

/* ============================================================
 * 全局航点序列状态
 * ============================================================ */

/**
 * @brief  当前正在执行的航点序号。
 *   - -1 = 没有活跃任务（全部完成或未启动）
 *   - 0~N = 当前正在执行第 N 个航点
 */
static int g_current_seq = -1;

/* ============================================================
 * 比赛路径航点表（仅在 T7_PATH_FOLLOW_TEST_ON_BOOT 模式下编译）
 * ============================================================ */

#if defined(T7_PATH_FOLLOW_TEST_ON_BOOT)

/**
 * @brief  比赛路径航点列表（共 15 个目标位姿）
 *
 * @details
 *   坐标系约定：
 *   - 原点 (0, 0) 为小车上电起跑点
 *   - X 轴正方向 = 小车初始朝向（前进方向）
 *   - Y 轴正方向 = 小车左侧（向左横移）
 *   - yaw_rad = 0 → 车头朝向 +X 轴；M_PI/2 → 朝向 +Y 轴（左转 90°）
 *
 *   航点列表格式：(x_m, y_m, yaw_deg→rad)
 */
static const TargetPose_t g_test_waypoints[] = {
    {.x_m = 0.15f, .y_m = 0.15f, .yaw_rad = 0.0f},                     /* WP0:  起始准备点 */
    {.x_m = 0.75f, .y_m = 0.15f, .yaw_rad = 0.0f},                     /* WP1:  沿 +X 前进 */
    {.x_m = 1.75f, .y_m = 0.15f, .yaw_rad = 0.0f},                     /* WP2:  继续前进 */
    {.x_m = 1.75f, .y_m = 0.15f, .yaw_rad = 90.0f  * M_PI / 180.0f},  /* WP3:  原地左转 90° */
    {.x_m = 1.05f, .y_m = 0.15f, .yaw_rad = 90.0f  * M_PI / 180.0f},  /* WP4:  向左平移 */
    {.x_m = 1.05f, .y_m = 2.05f, .yaw_rad = 90.0f  * M_PI / 180.0f},  /* WP5:  沿 +Y 前进 2m */
    {.x_m = 1.05f, .y_m = 2.05f, .yaw_rad = 180.0f * M_PI / 180.0f},  /* WP6:  原地左转 180° */
    {.x_m = 1.05f, .y_m = 2.05f, .yaw_rad = 90.0f  * M_PI / 180.0f},  /* WP7:  恢复朝向 90° */
    {.x_m = 2.05f, .y_m = 2.05f, .yaw_rad = 90.0f  * M_PI / 180.0f},  /* WP8:  向右横移 */
    {.x_m = 2.05f, .y_m = 1.05f, .yaw_rad = 90.0f  * M_PI / 180.0f},  /* WP9:  沿 -Y 退回 */
    {.x_m = 2.05f, .y_m = 0.15f, .yaw_rad = 0.0f},                     /* WP10: 继续 -Y 并调整朝向 */
    {.x_m = 1.75f, .y_m = 0.15f, .yaw_rad = 0.0f},                     /* WP11: 沿 -X 退回 */
    {.x_m = 1.75f, .y_m = 0.15f, .yaw_rad = 90.0f  * M_PI / 180.0f},  /* WP12: 原地左转 90° */
    {.x_m = 1.05f, .y_m = 0.15f, .yaw_rad = 90.0f  * M_PI / 180.0f},  /* WP13: 向左平移 */
    {.x_m = 1.05f, .y_m = 2.05f, .yaw_rad = 90.0f  * M_PI / 180.0f},  /* WP14: 沿 +Y 前进 2m */
    {.x_m = 1.05f, .y_m = 2.05f, .yaw_rad = 180.0f * M_PI / 180.0f},  /* WP15: 原地左转 180° */
    {.x_m = 1.05f, .y_m = 2.05f, .yaw_rad = 90.0f  * M_PI / 180.0f},  /* WP16: 恢复朝向 90° */
    {.x_m = 2.05f, .y_m = 2.05f, .yaw_rad = 90.0f  * M_PI / 180.0f},  /* WP17: 向右横移 */
    {.x_m = 2.05f, .y_m = 1.05f, .yaw_rad = 90.0f  * M_PI / 180.0f},  /* WP18: 沿 -Y 退回 */
    {.x_m = 0.15f, .y_m = 1.05f, .yaw_rad = 0.0f},                     /* WP19: 斜向返回 */
    {.x_m = 0.00f, .y_m = 0.00f, .yaw_rad = 0.0f},                     /* WP20: 回到起点 */
};
/** @brief 航点总数（由编译器自动计算） */
static const int g_test_num_waypoints =
    sizeof(g_test_waypoints) / sizeof(g_test_waypoints[0]);

/**
 * @brief  自动调度下一个航点（内部辅助函数）。
 *
 * @details
 *   若当前序号尚未到达最后一个航点，则将序号递增并下发下一个目标点。
 *   若已到达最后一个航点，将 g_current_seq 置为 -1，标记全部完成。
 *
 * @retval 无
 */
static void auto_set_next_waypoint(void)
{
  int next = g_current_seq + 1;
  if (next < g_test_num_waypoints)
  {
    const TargetPose_t *wp = &g_test_waypoints[next];
    (void)Waypoint_SetTarget(wp->x_m, wp->y_m, wp->yaw_rad);
    g_current_seq = next;
  }
  else
  {
    RTT_LOG_T7("[T7] All waypoints complete!\n");
    g_current_seq = -1;
  }
}
#endif /* T7_PATH_FOLLOW_TEST_ON_BOOT */

/* ============================================================
 * 外部 API 接口（供 Pi / 上位机 通过 T5_Comm 调用）
 * ============================================================ */

/**
 * @brief  从外部直接下发单个目标位姿（Pi 控制模式）。
 *
 * @details
 *   当 T7_PATH_FOLLOW_TEST_ON_BOOT 未定义时，T7 任务不会自动执行任何路径，
 *   而是等待 Pi 通过串口协议调用本接口下发目标点。
 *   每次调用会尝试让 WaypointController 接受新的目标点。
 *
 * @param  x     目标 X 坐标（m）
 * @param  y     目标 Y 坐标（m）
 * @param  theta 目标朝向角（rad）
 * @param  seq   序号（用于日志追踪，无实际控制意义）
 *
 * @retval true  = 目标接受成功，开始执行
 * @retval false = 当前正忙（前一个目标尚未完成），本次下发被拒绝
 */
bool T7_SetTargetPose(float x, float y, float theta, uint8_t seq)
{
  bool ok = Waypoint_SetTarget(x, y, theta);
  if (ok)
  {
    g_current_seq = (int)seq;
    RTT_LOG_T7("[T7] Target accepted, seq=%d\n", g_current_seq);
  }
  else
  {
    RTT_LOG_T7("[T7] Target REJECTED (busy or invalid)\n");
  }
  return ok;
}

/**
 * @brief  强制停止当前路径执行并清除目标（由外部急停或任务取消时调用）。
 *
 * @retval 无
 */
void T7_ClearTarget(void)
{
  Waypoint_ClearTarget();
  g_current_seq = -1;
  RTT_LOG_T7("[T7] Target cleared, chassis stopped.\n");
}

/* ============================================================
 * T7 主任务函数
 * ============================================================ */

/**
 * @brief  T7_Path_Exec FreeRTOS 任务入口（由 freertos.c 创建）。
 *
 * @details
 *   【启动流程（仅在 T7_PATH_FOLLOW_TEST_ON_BOOT 模式下执行）】
 *   1. 等待 7 秒（确保 T1/T2/T3/T4 各传感器任务均已上电稳定）。
 *   2. 初始化 WaypointController 内部状态。
 *   3. 发出里程计清零请求（T3 消费后将 x/y 置零，以当前位置为坐标原点）。
 *   4. 等待 IMU 陀螺仪角速度稳定（连续 10 帧 |gyro_z| < 5 dps）。
 *   5. 等待 IMU Yaw 角稳定（两次间隔 500ms 读取，差值 < 5°）。
 *   6. 启动路径跟踪测试记录器（path_follow_test）。
 *   7. 下发第一个航点，进入 50Hz 控制主循环。
 *
 *   【50Hz 控制主循环】
 *   每 20ms 执行一次：
 *   - Step1：确认里程计有效，否则停车等待。
 *   - Step2：调用 Waypoint_Update() 执行当前航段控制。
 *   - Step3：若 WP_DONE，记录到达数据并自动调度下一航点。
 *   - Step4：全部航点完成后（g_current_seq < 0），停车并保持 YawLock。
 *
 * @param  argument FreeRTOS 任务参数（未使用，置 void）
 * @retval 无（任务函数永不返回）
 */
void T7_Path_Exec_Task(void *argument)
{
#if !defined(T7_PATH_FOLLOW_TEST_ON_BOOT)
  /* ── 非自动模式：空转等待外部 API 调用 ──────────────────────── */
  (void)argument;
  for (;;)
  {
    osDelay(1000);
  }
#else
  (void)argument;

  RTT_LOG_T7("[T7] Path Exec task initializing...\n");
  /* 等待所有传感器任务（T1 IMU / T2 编码器 / T3 里程计）完成上电初始化 */
  osDelay(3000);

  /* ── 初始化 WaypointController 状态机 ──────────────────────── */
  Waypoint_Init();

  /* ── 请求里程计归零（设起跑点为世界坐标系原点）─────────────── */
  OdomState_RequestReset();
  osDelay(200);

  /* ── 等待陀螺仪角速度稳定（连续 10 帧 |gyro_z| < 5 dps）────── */
  {
    OdomState_t odom_start;
    int stable_count = 0;
    for (int i = 0; i < 100; i++)
    {
      if (OdomState_Get(&odom_start) && odom_start.valid)
      {
        if (fabsf(odom_start.gyro_z_dps) < 5.0f)
        {
          stable_count++;
          if (stable_count >= 10)
            break;
        }
        else
        {
          stable_count = 0;
        }
      }
      osDelay(20);
    }
  }

  /* ── 等待 IMU Yaw 角稳定（两次采样差值 < 5°）──────────────────
   *   IMU 内部 SW-zero 归零后 Yaw 可能还在漂移，
   *   通过两次间隔 500ms 的读取来判断是否已稳定。
   */
  {
    int yaw_ok = 0;
    for (int retry = 0; retry < 5 && !yaw_ok; retry++)
    {
      OdomState_t s1, s2;
      if (!OdomState_Get(&s1) || !s1.valid)
      {
        osDelay(500);
        continue;
      }
      osDelay(500);
      if (!OdomState_Get(&s2) || !s2.valid)
      {
        continue;
      }
      /* 计算两次读数的角度差（处理 ±180° 换向） */
      float dy = fabsf(s2.yaw_deg - s1.yaw_deg);
      if (dy > 180.0f)
        dy = 360.0f - dy;
      if (dy < 5.0f)
      {
        yaw_ok = 1;
      }
    }
    if (!yaw_ok)
    {
      RTT_LOG_T7("[T7] Yaw did not fully stabilize, proceeding anyway\n");
    }
  }

  /* ── 启动路径跟踪测试记录器 ─────────────────────────────────── */
  T7_PathFollowTest_Start();

  /* ── 下发第一个航点，启动自动寻迹 ──────────────────────────── */
  auto_set_next_waypoint();

  RTT_LOG_T7("[T7] Entering control loop at 50Hz (WaypointController).\n");

  uint32_t heartbeat = 0;  /**< 主循环 tick 计数器（调试用，可通过 RTT 观测） */

  /*
   * =====================================================================
   * 50Hz 主控制循环
   *
   * 每个 tick 执行：
   *   Step1: 检查里程计有效性 → 无效则停车并跳过本帧
   *   Step2: 调用 Waypoint_Update() → 控制层自动下发速度指令
   *   Step3: 若当前航段已完成（WP_DONE），自动调度下一个航点
   *   Step4: 全部航点完成后停车并保持 YawLock（原地保持最终朝向）
   *   Step5: osDelay(20) 维持严格的 50Hz 频率
   * =====================================================================
   */
  for (;;)
  {
    OdomState_t odom;

    /* ── Step1：检查里程计有效性 ─────────────────────────────── */
    if (!OdomState_Get(&odom) || !odom.valid)
    {
      /* 里程计无效时紧急停车，等待下一帧重试 */
      Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
      osDelay(20);
      continue;
    }

    /* ── Step2：执行当前航段的 WaypointController 寻迹控制 ────── */
    (void)Waypoint_Update();

    /* ── Step3：检测航段完成，自动调度下一个航点 ────────────────
     *   g_current_seq >= 0：还有活跃任务。
     *   Waypoint_GetPhase() == WP_DONE：当前航段刚完成。
     */
    if (Waypoint_GetPhase() == WP_DONE && g_current_seq >= 0)
    {
      /* 记录本航段到达数据（用于路径精度分析） */
      T7_PathFollowTest_OnArrived(odom.x_m, odom.y_m, odom.theta_rad);

      /* 调度下一航点（若已是最后一个则 g_current_seq 置为 -1） */
      auto_set_next_waypoint();

      /* 全部完成时启动 YawLock 保持最终朝向（防止停车后因扰动转动） */
      if (g_current_seq < 0)
      {
        OdomState_t odom_now;
        if (OdomState_Get(&odom_now) && odom_now.valid)
          Chassis_YawLock_Enable(odom_now.yaw_deg);
      }

      /* 在两个航点之间暂停 100ms，让电机有时间稳定（抑制惯性超调） */
      osDelay(100);
    }

    /* ── Step4：全部任务完成 → 停车保持 ─────────────────────── */
    if (g_current_seq < 0)
    {
      Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
    }

    heartbeat++;

    /* ── Step5：等待 20ms 维持 50Hz 控制频率 ────────────────── */
    osDelay(20);
  }
#endif /* T7_PATH_FOLLOW_TEST_ON_BOOT */
}
