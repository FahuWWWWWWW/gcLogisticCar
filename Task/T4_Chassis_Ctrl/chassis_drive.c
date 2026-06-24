/**
 * @file    chassis_drive.c
 * @brief   麦克纳姆轮底盘驱动层：运动学逆解（IK）、Yaw 轴闭环与电机指令下发
 *
 * @details
 *   本文件实现底盘运动控制的核心逻辑，职责如下：
 *
 *   【1. 运动学逆解 (IK)】
 *     接收车体坐标系下的速度指令 (vx, vy, wz) → 精确解算出 4 轮目标转速。
 *     为消除机械装配误差导致的轴间耦合（如直行时产生侧滑），采用 3×3 运动学
 *     解耦标定矩阵，通过 Cramer's Rule 精确求逆，而非近似计算。
 *
 *   【2. Yaw 轴 IMU 闭环（YawLock）】
 *     在 Chassis_SetVelocityEx 中叠加 IMU 反馈的 PID 角速度补偿，
 *     确保底盘在平移运动时车头保持严格平行于目标航向，消除扭矩引起的航向漂移。
 *
 *   【3. 电机指令下发】
 *     将解算后的各轮转速通过 CAN 总线依次发送给 4 个 Emm V5 步进电机控制器，
 *     最后发出广播同步帧以确保 4 轮同步启动。
 *
 * @note
 *   Emm V5 驱动方向定义：0 = CW（顺时针），1 = CCW（逆时针）。
 *   由于 FR（前右）和 RR（后右）电机安装方向与 FL/RL 镜像，
 *   对应的方向标志位需要在 k_chassis_dir_invert 数组中取反。
 *
 * @see chassis_config.h 中的 3x3 K 矩阵参数定义
 * @see pid_controller.c 中的 PID 计算实现
 */

#include "chassis_drive.h"
#include "bsp_zdt_motor.h"
#include "bsp_imu.h"
#include "pid_controller.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include "chassis_config.h"
#include <math.h>

/* ============================================================
 * 电机方向反转配置（#ifndef 允许外部 CMakeLists 强制覆盖）
 * ============================================================
 * 由于麦轮底盘左右两侧电机安装方向镜像，
 * FR（前右）和 RR（后右）需要反转逻辑方向以保证 IK 公式正确。
 * 值为 1 = 反转该电机的 dir 信号；0 = 不反转。
 */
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

/** @brief 4 轮电机的 CAN ID 表，顺序为 FL, FR, RL, RR */
static const uint8_t k_chassis_motor_ids[CHASSIS_MOTOR_COUNT] = {
    CHASSIS_MOTOR_FL,
    CHASSIS_MOTOR_FR,
    CHASSIS_MOTOR_RL,
    CHASSIS_MOTOR_RR,
};

/** @brief 各电机方向反转标志表，与 k_chassis_motor_ids 顺序一一对应 */
static const uint8_t k_chassis_dir_invert[CHASSIS_MOTOR_COUNT] = {
    CHASSIS_MOTOR_DIR_INVERT_FL,
    CHASSIS_MOTOR_DIR_INVERT_FR,
    CHASSIS_MOTOR_DIR_INVERT_RL,
    CHASSIS_MOTOR_DIR_INVERT_RR,
};

/* ============================================================
 * 内部工具函数
 * ============================================================ */

/**
 * @brief  返回电机 CAN ID 数组的只读指针（供外部模块遍历电机列表）。
 * @retval 指向 k_chassis_motor_ids 的只读指针
 */
const uint8_t *Chassis_GetMotorIds(void)
{
  return k_chassis_motor_ids;
}

/**
 * @brief  将浮点速度值（m/s 或 RPM）转换为 Emm V5 期望的无符号 RPM 整数。
 *
 * @details
 *   取绝对值后四舍五入，并硬限幅到 5000 RPM（Emm V5 的实测最大安全转速）。
 *
 * @param  v  输入浮点速度（正负均可）
 * @retval 对应的 RPM 无符号整数，范围 [0, 5000]
 */
uint16_t Chassis_AbsRpm(float v)
{
  float    a = (v >= 0.0f) ? v : -v;
  uint32_t r = (uint32_t)(a + 0.5f);

  if (r > 5000U)
  {
    r = 5000U;
  }
  return (uint16_t)r;
}

/**
 * @brief  根据线速度符号与电机安装方向，计算 Emm V5 的方向信号。
 *
 * @details
 *   Emm V5 驱动方向定义：v >= 0 → dir = 0 (CW)；v < 0 → dir = 1 (CCW)。
 *   若该电机在 k_chassis_dir_invert 中标记为反转（安装镜像），则对 dir 异或 1。
 *
 * @param  v         该轮的目标线速度（正负号代表方向）
 * @param  motor_idx 电机索引（0=FL, 1=FR, 2=RL, 3=RR）
 * @retval 0 = CW（顺时针）；1 = CCW（逆时针）
 */
static uint8_t Chassis_MotorDir(float v, uint8_t motor_idx)
{
  uint8_t dir = (v >= 0.0f) ? 0U : 1U;

  if ((motor_idx < CHASSIS_MOTOR_COUNT) && (k_chassis_dir_invert[motor_idx] != 0U))
  {
    dir ^= 1U;
  }
  return dir;
}

/* ============================================================
 * 电机使能与基础驱动 API
 * ============================================================ */

/**
 * @brief  批量使能或失能全部 4 个底盘电机。
 *
 * @details
 *   每个电机之间有 40ms 间隔，避免 CAN 总线瞬时电流冲击（4 轮同时上电高达 ~4A）。
 *   上电后电机进入速度模式，等待下一条速度指令。
 *
 * @param  enable true = 使能（上电）；false = 失能（自由转动）
 * @retval 无
 */
void Chassis_SetEnableAll(bool enable)
{
  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    Emm_V5_En_Control(k_chassis_motor_ids[i], enable, false);
    osDelay(40);
  }
}

/**
 * @brief  对全部 4 个电机施加相同转速，并发出同步广播帧（测试/标定用）。
 *
 * @param  rpm     目标转速（RPM，无符号）
 * @param  dir_cw  逻辑方向：0 = CW，1 = CCW（方向反转规则自动应用）
 *
 * @retval 无
 */
void Chassis_DriveSyncSameRpm(uint16_t rpm, uint8_t dir_cw)
{
  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    uint8_t dir = dir_cw;

    if (k_chassis_dir_invert[i] != 0U)
    {
      dir ^= 1U;
    }
    Emm_V5_Vel_Control(k_chassis_motor_ids[i], dir, rpm, CHASSIS_DEFAULT_ACC, true);
  }
  Emm_V5_Synchronous_motion(0x00U);
}

/**
 * @brief  单独驱动一个电机（标定/测试场景，绕过 IK 计算）。
 *
 * @param  motor_id 电机 CAN ID
 * @param  dir      驱动方向：0 = CW，1 = CCW
 * @param  rpm      目标转速（RPM）
 * @param  acc      加速度档位（0~255）
 * @retval 无
 */
void Chassis_DriveOne(uint8_t motor_id, uint8_t dir, uint16_t rpm, uint8_t acc)
{
  Emm_V5_Vel_Control(motor_id, dir, rpm, acc, false);
}

/**
 * @brief  立即停止单个电机（先下发零速，再发急停命令）。
 *
 * @param  motor_id 目标电机 CAN ID
 * @retval 无
 */
void Chassis_StopOne(uint8_t motor_id)
{
  Emm_V5_Vel_Control(motor_id, 0U, 0U, CHASSIS_DEFAULT_ACC, false);
  Emm_V5_Stop_Now(motor_id, false);
}

/* ============================================================
 * Yaw 轴 IMU 闭环（YawLock）模块
 * ============================================================
 *
 * 设计思路：
 *   底盘在平移运动（vx/vy ≠ 0）时，由于轮子与地面的摩擦非线性，
 *   车头会随时间产生角度漂移。YawLock 通过在每次 Chassis_SetVelocityEx 调用时
 *   实时读取 IMU 绝对 Yaw 角，用 PID 计算修正角速度 wz_comp 并叠加进去，
 *   从而让车头主动锁定在目标航向上，实现"边平移边保持朝向"的全向控制效果。
 */

/** @brief YawLock PID 控制器实例（模块内部私有） */
static PID_Controller_t s_yaw_pid;
/** @brief YawLock 使能标志，0 = 关闭，非零 = 启用 */
static uint8_t          s_yaw_lock_en   = 0U;
/** @brief 上次 PID 计算时的系统 tick，用于计算 dt */
static uint32_t         s_yaw_last_tick = 0U;
/** @brief 上次打印禁用日志时的 tick（防止高频重复打印） */
static uint32_t         s_yaw_log_tick  = 0U;

/**
 * @brief  将角度归一化到 (-180, +180] 范围内（内部工具函数）。
 *
 * @param  a  输入角度（度），取值范围不限
 * @retval 归一化后的角度，范围 (-180, +180]
 */
static float yaw_normalize(float a)
{
  while (a >  180.0f) { a -= 360.0f; }
  while (a < -180.0f) { a += 360.0f; }
  return a;
}

/**
 * @brief  启用 Yaw 轴闭环锁定（初始化 PID 并设定目标航向角）。
 *
 * @details
 *   每次从新的运动阶段启动时调用，会完整重置 PID 状态（积分、微分历史清零），
 *   避免历史积分突变导致车体抖动。
 *
 * @param  target_yaw_deg 目标锁定的航向角（度，连续值，与 IMU 输出同参考系）
 * @retval 无
 */
void Chassis_YawLock_Enable(float target_yaw_deg)
{
  PID_Init(&s_yaw_pid,
           YAW_PID_KP, YAW_PID_KI, YAW_PID_KD,
           YAW_PID_I_MAX, YAW_PID_OUT_MAX_RPM);
  PID_SetTarget(&s_yaw_pid, target_yaw_deg);
  s_yaw_last_tick = osKernelGetTickCount();
  s_yaw_lock_en   = 1U;
}

/**
 * @brief  动态更新 Yaw 锁定的目标角度（不重置 PID 状态）。
 *
 * @details
 *   用于"全向边走边转"场景：在 WP_CRUISE 阶段，T7 每 20ms 调用一次，
 *   根据进度比例插值出当前应转到的朝向，传入本接口持续滑动更新 PID 目标。
 *   相比于 Enable（会重置 PID），本接口保留积分与微分历史，保证控制连续性。
 *
 * @param  target_yaw_deg 新的目标锁定角度（度）
 * @retval 无
 */
void Chassis_YawLock_SetTarget(float target_yaw_deg)
{
  if (s_yaw_lock_en)
  {
    PID_SetTarget(&s_yaw_pid, target_yaw_deg);
  }
}

/**
 * @brief  关闭 Yaw 轴闭环锁定（重置 PID 并清除使能标志）。
 *
 * @details
 *   在以下情况下调用：
 *   - 航点已全部到达，底盘进入原地保持状态
 *   - 外部清除目标（Waypoint_ClearTarget）
 *   - 巡航/对齐超时，强制跳过当前航点
 *
 * @retval 无
 */
void Chassis_YawLock_Disable(void)
{
  s_yaw_lock_en = 0U;
  PID_Reset(&s_yaw_pid);
  uint32_t now = osKernelGetTickCount();
  if (now - s_yaw_log_tick > 500)
  {
    s_yaw_log_tick = now;
    RTT_LOG_T4("[T4] YawLock disabled\n");
  }
}

/**
 * @brief  查询 Yaw 轴闭环是否当前处于启用状态。
 *
 * @retval true  = YawLock 正在运行；false = 已关闭
 */
bool Chassis_YawLock_IsEnabled(void)
{
  return s_yaw_lock_en != 0U;
}

/* ============================================================
 * 运动学逆解（IK）常量（派生自 chassis_config.h 的物理参数）
 * ============================================================ */

/** @brief 圆周率，用于 IK 计算 */
#define IK_PI              3.14159265f
/** @brief 旋转力矩因子 L+W（单位：m），用于自转角速度 → 轮速换算 */
#define IK_LW_M            ODOM_L_PLUS_W_M
/** @brief 线速度（m/s）→ 转速（RPM）换算系数：RPM = v * (60 / (2π·R)) */
#define IK_RPM_PER_MPS     (60.0f / (2.0f * IK_PI * ODOM_WHEEL_R_M))
/** @brief 转速（RPM）→ 线速度（m/s）换算系数（IK_RPM_PER_MPS 的倒数） */
#define IK_MPS_PER_RPM     (1.0f / IK_RPM_PER_MPS)
/** @brief 角速度（rad/s）→ 各轮 RPM 贡献换算系数（约 0.01618 rad/s per RPM） */
#define IK_RADPS_PER_RPM_WZ (1.0f / (IK_LW_M * IK_RPM_PER_MPS))

/* ============================================================
 * 核心底盘控制 API 实现
 * ============================================================ */

/**
 * @brief  全功能底盘速度控制接口（含 YawLock、3×3 IK 矩阵与 CAN 下发）。
 *
 * @details
 *   执行流程：
 *   1. 若 YawLock 启用，从 IMU 读取实际 Yaw，通过 PID 计算角速度补偿量叠加到 wz。
 *   2. 对叠加后的 wz 进行硬限幅（防止 T7 wz + PID 超量导致失控自转）。
 *   3. 通过 Cramer's Rule 精确求解 3×3 标定矩阵的逆变换，
 *      将补偿后的 (vx, vy, wz) 映射回物理轮速空间的 (vx_cmd, vy_cmd, wz_cmd)。
 *   4. 应用麦轮 IK 公式将 vx_cmd/vy_cmd/wz_cmd 分解为 4 轮转速。
 *   5. 通过 CAN 总线依次发送 4 帧速度控制帧 + 1 帧同步广播帧。
 *
 * @param  vx   车体系下前进方向速度（m/s，正向 = 前进）
 * @param  vy   车体系下横向速度（m/s，正向 = 向左横移）
 * @param  wz   车体系下角速度（rad/s，正向 = CCW 逆时针）
 * @param  acc  加速度档位（0~255，传给 Emm V5，值越大加速越猛）
 *
 * @retval 无
 */
void Chassis_SetVelocityEx(float vx, float vy, float wz, uint8_t acc)
{
  /* ── 步骤 1：YawLock IMU 闭环补偿 ─────────────────────────── */
  if (s_yaw_lock_en)
  {
    IMU_Data_t imu_data;
    if (BSP_IMU_GetData(&imu_data) && imu_data.valid)
    {
      uint32_t now = osKernelGetTickCount();
      float dt = (float)(now - s_yaw_last_tick) * 0.001f;
      /* 限制 dt 范围，防止初始化时 dt=0 或长阻塞后 dt 爆大导致 PID D 项突变 */
      if (dt < 0.001f) { dt = 0.001f; }
      if (dt > 0.100f) { dt = 0.100f; }
      s_yaw_last_tick = now;

      /* 角度误差需要归一化，防止 ±180° 附近的换向跳变导致误差突变至 360° */
      float err = yaw_normalize(s_yaw_pid.target - imu_data.yaw_deg_cont);
      if (fabsf(err) > YAW_PID_DEADBAND_DEG)
      {
        float wz_rpm = PID_CalculateError(&s_yaw_pid, err, dt);
        wz += wz_rpm * IK_RADPS_PER_RPM_WZ;  /* RPM → rad/s 换算并叠加 */
      }
    }
  }

  /* ── 步骤 2：wz 硬限幅（防止 YawLock + T7 wz 叠加超量） ────── */
#define WZ_HARD_LIMIT_RADPS 1.5f
  if      (wz >  WZ_HARD_LIMIT_RADPS) { wz =  WZ_HARD_LIMIT_RADPS; }
  else if (wz < -WZ_HARD_LIMIT_RADPS) { wz = -WZ_HARD_LIMIT_RADPS; }

  /* ── 步骤 3：3×3 标定矩阵精确求逆（Cramer's Rule） ───────────
   *
   *   标定矩阵 K 定义在 chassis_config.h 中，物理含义：
   *     V_physical = K * V_cmd
   *   因此要找到一组 V_cmd 使得 V_physical = 用户输入的 (vx, vy, wz)，
   *   需要求解 V_cmd = K^{-1} * [vx, vy, wz]^T
   *
   *   为避免浮点精度损失，不用高斯消元，而是用 Cramer's Rule 展开计算代数余子式。
   */
  float k11 = CHASSIS_K_XX, k12 = CHASSIS_K_XY, k13 = CHASSIS_K_XW;
  float k21 = CHASSIS_K_YX, k22 = CHASSIS_K_YY, k23 = CHASSIS_K_YW;
  float k31 = CHASSIS_K_WX, k32 = CHASSIS_K_WY, k33 = CHASSIS_K_WW;

  /* 代数余子式（cofactor matrix 的第一行） */
  float inv11 = k22 * k33 - k23 * k32;
  float inv12 = k13 * k32 - k12 * k33;
  float inv13 = k12 * k23 - k13 * k22;

  float inv21 = k23 * k31 - k21 * k33;
  float inv22 = k11 * k33 - k13 * k31;
  float inv23 = k13 * k21 - k11 * k23;

  float inv31 = k21 * k32 - k22 * k31;
  float inv32 = k12 * k31 - k11 * k32;
  float inv33 = k11 * k22 - k12 * k21;

  /* 行列式（det(K)，用于归一化逆矩阵） */
  float det = k11 * inv11 + k12 * inv21 + k13 * inv31;
  if (det > -1e-6f && det < 1e-6f) det = 1.0f; /* 防除零保护（奇异矩阵退化） */

  /* 逆变换：[vx_cmd, vy_cmd, wz_cmd]^T = K^{-1} * [vx, vy, wz]^T */
  float vx_cmd = (inv11 * vx + inv12 * vy + inv13 * wz) / det;
  float vy_cmd = (inv21 * vx + inv22 * vy + inv23 * wz) / det;
  float wz_cmd = (inv31 * vx + inv32 * vy + inv33 * wz) / det;

  /* ── 步骤 4：麦轮 IK 公式分解为 4 轮转速 ─────────────────────
   *
   *   标准麦克纳姆轮逆运动学（车体坐标系，x=前，y=左，z=上）：
   *     v_FL = vx - vy - (L+W)·wz
   *     v_FR = vx + vy + (L+W)·wz
   *     v_RL = vx + vy - (L+W)·wz
   *     v_RR = vx - vy + (L+W)·wz
   */
  const float lw          = IK_LW_M;
  const float rpm_per_mps = IK_RPM_PER_MPS;
  float v_fl = vx_cmd - vy_cmd - lw * wz_cmd;
  float v_fr = vx_cmd + vy_cmd + lw * wz_cmd;
  float v_rl = vx_cmd + vy_cmd - lw * wz_cmd;
  float v_rr = vx_cmd - vy_cmd + lw * wz_cmd;

  /* 线速度（m/s）→ RPM 转换并取绝对值（方向由 dir 信号控制） */
  uint16_t rpm_fl = Chassis_AbsRpm(v_fl * rpm_per_mps);
  uint16_t rpm_fr = Chassis_AbsRpm(v_fr * rpm_per_mps);
  uint16_t rpm_rl = Chassis_AbsRpm(v_rl * rpm_per_mps);
  uint16_t rpm_rr = Chassis_AbsRpm(v_rr * rpm_per_mps);

  /* 计算各轮驱动方向（含安装方向反转） */
  uint8_t dir_fl = Chassis_MotorDir(v_fl, 0U);
  uint8_t dir_fr = Chassis_MotorDir(v_fr, 1U);
  uint8_t dir_rl = Chassis_MotorDir(v_rl, 2U);
  uint8_t dir_rr = Chassis_MotorDir(v_rr, 3U);

  /* ── 步骤 5：CAN 下发速度帧 + 同步广播 ────────────────────────
   *
   *   [FIX] 去除帧间 osDelay：4 帧 CAN 连续发送 + 1 次广播前 2ms 等待。
   *   原设计有 2+2+2+5+5=16ms 阻塞，导致 T7 50Hz 控制环退化至 ~27Hz。
   *   CAN 500kbps 单帧 ~0.1ms，4 帧总线占用 <0.5ms，无需帧间延时。
   */
  Emm_V5_Vel_Control(CHASSIS_MOTOR_FL, dir_fl, rpm_fl, acc, true);
  Emm_V5_Vel_Control(CHASSIS_MOTOR_FR, dir_fr, rpm_fr, acc, true);
  Emm_V5_Vel_Control(CHASSIS_MOTOR_RL, dir_rl, rpm_rl, acc, true);
  Emm_V5_Vel_Control(CHASSIS_MOTOR_RR, dir_rr, rpm_rr, acc, true);
  osDelay(2);  /* 等待最后一帧进入 CAN TX FIFO 后再发同步广播 */
  Emm_V5_Synchronous_motion(0x00U);
}

/**
 * @brief  标准底盘速度控制接口（使用默认加速度）。
 *
 * @details
 *   封装 Chassis_SetVelocityEx，使用 chassis_config.h 中的 CHASSIS_DEFAULT_ACC，
 *   是 T7_Path_Exec 和大多数上层模块调用底盘控制的首选接口。
 *
 * @param  vx  前进速度（m/s）
 * @param  vy  横移速度（m/s）
 * @param  wz  角速度（rad/s）
 * @retval 无
 */
void Chassis_SetVelocity(float vx, float vy, float wz)
{
  Chassis_SetVelocityEx(vx, vy, wz, CHASSIS_DEFAULT_ACC);
}

#ifndef GC_CHASSIS_IK_RTT_LOG
#define GC_CHASSIS_IK_RTT_LOG 0
#endif

/**
 * @brief  以 RPM 为单位输入的速度控制接口（标定/测试用）。
 *
 * @details
 *   将 RPM 单位换算为 m/s 后调用 Chassis_SetVelocityEx，
 *   方便在标定场景中直接按电机圈数/分钟来指定运动速度。
 *
 * @param  vx_rpm  前进方向等效 RPM
 * @param  vy_rpm  横移方向等效 RPM
 * @param  wz_rpm  自转方向等效 RPM（按角速度）
 * @retval 无
 */
void Chassis_SetVelocityRpm(float vx_rpm, float vy_rpm, float wz_rpm)
{
  Chassis_SetVelocityEx(vx_rpm * IK_MPS_PER_RPM,
                        vy_rpm * IK_MPS_PER_RPM,
                        wz_rpm * IK_RADPS_PER_RPM_WZ,
                        CHASSIS_DEFAULT_ACC);
}

/**
 * @brief  以 RPM 为单位输入的速度控制接口（含自定义加速度）。
 *
 * @param  vx_rpm  前进方向等效 RPM
 * @param  vy_rpm  横移方向等效 RPM
 * @param  wz_rpm  自转方向等效 RPM
 * @param  acc     加速度档位（0~255）
 * @retval 无
 */
void Chassis_SetVelocityExRpm(float vx_rpm, float vy_rpm, float wz_rpm, uint8_t acc)
{
  Chassis_SetVelocityEx(vx_rpm * IK_MPS_PER_RPM,
                        vy_rpm * IK_MPS_PER_RPM,
                        wz_rpm * IK_RADPS_PER_RPM_WZ,
                        acc);
}

/**
 * @brief  底盘紧急停止（EStop）：立即停止全部电机并断开使能。
 *
 * @details
 *   先对每个电机发送零速+急停命令，再关闭所有电机的使能，
 *   让电机在最短时间内从运动状态过渡到自由停转，防止冲撞或硬件损伤。
 *
 * @retval 无
 */
void Chassis_EStop(void)
{
  for (uint8_t i = 0U; i < CHASSIS_MOTOR_COUNT; i++)
  {
    Chassis_StopOne(k_chassis_motor_ids[i]);
  }
  Chassis_SetEnableAll(false);
}
