/**
 * @file    waypoint_controller.c
 * @brief   全向麦轮底盘单段点到点（P2P）寻迹控制器
 *
 * @details
 *   本模块实现从当前位置到目标位姿 (x, y, θ) 的自主精确导航，
 *   控制策略分为两个阶段：
 *
 *   【阶段 1：WP_CRUISE（巡航寻迹）】
 *     利用 Cross-Track Error（CTE）横向纠偏算法，沿起点→终点的路径向量
 *     高速行驶，同时通过 YawLock 进行"边走边转"角度平滑插值。
 *     - 纵向：比例减速控制（dist_long * Kp），临近终点切换至爬行速度。
 *     - 横向：CTE 纠偏（P 控制），将路径偏差压回到路径线上。
 *     - 角度：全程按进度比例插值（start_yaw → target_yaw），通过 YawLock 追踪。
 *
 *   【阶段 2：WP_FINAL_ALIGN（终点精对齐）】
 *     位置到达后，原地停车，由 YawLock 对目标角度进行精确闭环旋转对齐。
 *     连续 WP_SETTLE_TICKS 帧误差 < WP_ANG_TOL_DEG 后，判定本段航程完成。
 *
 *   【终点判定逻辑（双重保险）】
 *     - 主条件：绝对距离误差 dist <= WP_POS_TOL_M（4cm 容差圈）
 *     - 备份条件：纵向投影剩余距离 dist_long <= 0.02m（防止高速过点后无法进圈）
 *
 * @note
 *   本模块为单例（全局唯一实例 s_wp），同一时刻只能追踪一个目标点。
 *   下一段的 Waypoint_SetTarget 调用必须在当前段 WP_DONE 后才能成功。
 *
 * @see T7_Path_Exec.c 中的 auto_set_next_waypoint 实现多段串联调度
 * @see chassis_drive.c 中 YawLock 的 IMU PID 闭环实现
 * @see chassis_config.h 中的 WP_* 参数定义
 */

#include "waypoint_controller.h"
#include "chassis_config.h"
#include "rtt_channel.h"
#include "odom_state.h"
#include "chassis_drive.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

/* ============================================================
 * 控制参数（可根据实车调整）
 * ============================================================ */

/** @brief 控制环频率（Hz），需与 T7 任务的 osDelay(20) 一致（50Hz） */
#define WP_CTRL_HZ          50.0f
/** @brief 控制周期（秒） */
#define WP_DT_S             (1.0f / WP_CTRL_HZ)

/** @brief 巡航最高速度（m/s），限制以保证 CTE 纠偏有效（过快时侧向跟不上） */
#define WP_MAX_SPEED_MPS     0.7f
/** @brief 巡航最低速度（m/s），防止车体在临近终点时完全停下来等进圈 */
#define WP_MIN_SPEED_MPS     0.03f
/** @brief 终点减速区爬行速度（m/s），在距终点 WP_BLEND_DIST_M 内切换到此速度 */
#define WP_CRAWL_SPEED       0.15f
/** @brief 终点减速区门限距离（m），进入此范围后降速至 WP_CRAWL_SPEED */
#define WP_BLEND_DIST_M      0.15f
/** @brief 位置到达判定容差（m），dist <= 此值时认为位置到达 */
#define WP_POS_TOL_M         0.04f
/** @brief 角度到达判定容差（度），hdg_err <= 此值时认为对齐成功 */
#define WP_ANG_TOL_DEG       3.0f
/** @brief 角度对齐稳定帧数，连续此帧满足容差才确认到达 */
#define WP_SETTLE_TICKS      5
/** @brief 纵向距离 P 增益，控制巡航加速响应速度（过大会在终点过冲） */
#define WP_DIST_KP           2.5f
/** @brief 航向角 P 增益（当前版本通过 YawLock PID 实现，此参数保留备用） */
#define WP_HEADING_K         0.8f
/** @brief 航向误差死区（度），小于此值不输出旋转修正（防止频繁微抖） */
#define WP_HEADING_DEADBAND  1.0f
/** @brief 航向角速度最大值（rad/s）（备用，当前版本通过 YawLock 限幅） */
#define WP_MAX_WZ_RADPS      1.0f

/* ============================================================
 * 控制器内部状态结构体
 * ============================================================ */

/**
 * @brief  寻迹控制器内部状态（单航段上下文）
 */
typedef struct {
    float   start_x;          /**< 本航段起点的 X 坐标（m，世界坐标系） */
    float   start_y;          /**< 本航段起点的 Y 坐标（m，世界坐标系） */
    float   target_x;         /**< 本航段终点的 X 坐标（m） */
    float   target_y;         /**< 本航段终点的 Y 坐标（m） */
    float   target_theta_rad; /**< 本航段终点的目标航向角（弧度） */
    float   start_yaw_deg;    /**< 本航段起点时的车头朝向（度），用于插值基准 */
    float   total_dist_m;     /**< 本航段总路径长度（m），用于计算进度比例 */

    WaypointPhase_t phase;    /**< 当前控制阶段（IDLE / CRUISE / FINAL_ALIGN / DONE） */
    uint32_t settle_count;    /**< 各阶段的通用超时/稳定计数器（tick 数） */
    uint32_t settle_count2;   /**< FINAL_ALIGN 阶段专用角度稳定帧计数 */
    bool     target_active;   /**< 当前是否有活跃的目标点（false = IDLE 可接受新任务） */
} WaypointCtx_t;

/** @brief 控制器全局唯一实例（文件作用域静态，禁止外部直接访问） */
static WaypointCtx_t s_wp = {0};

/* ============================================================
 * 内部工具函数
 * ============================================================ */

/**
 * @brief  将角度归一化到 (-180, +180] 范围（度）。
 *
 * @param  deg  输入角度（度），范围不限
 * @retval 归一化后的角度
 */
static float wp_normalize_deg(float deg)
{
    while (deg >  180.0f) deg -= 360.0f;
    while (deg < -180.0f) deg += 360.0f;
    return deg;
}

/* ============================================================
 * 公共 API 实现
 * ============================================================ */

/**
 * @brief  初始化寻迹控制器（清空所有状态，进入 IDLE）。
 *
 * @details 在系统上电或路径执行任务启动时调用一次，清除历史残留状态。
 * @retval 无
 */
void Waypoint_Init(void)
{
    memset(&s_wp, 0, sizeof(s_wp));
    s_wp.phase = WP_IDLE;
}

/**
 * @brief  获取当前控制阶段枚举值。
 *
 * @retval 当前 WaypointPhase_t 值（IDLE / CRUISE / FINAL_ALIGN / DONE）
 */
WaypointPhase_t Waypoint_GetPhase(void)
{
    return s_wp.phase;
}

/**
 * @brief  查询当前航点是否已到达（适合外部任务轮询判断）。
 *
 * @retval true  = 当前目标已完成（DONE 状态或无活跃任务）
 * @retval false = 仍在执行中
 */
bool Waypoint_IsReached(void)
{
    return (s_wp.phase == WP_DONE) || (!s_wp.target_active);
}

/**
 * @brief  设置新的目标位姿并启动寻迹（仅在 IDLE/DONE 状态下可接受）。
 *
 * @details
 *   本函数会：
 *   1. 记录当前位置为本航段起点（用于 CTE 横向误差计算）。
 *   2. 计算本航段总路径长度（用于进度比例插值）。
 *   3. 记录当前车头朝向作为插值基准（start_yaw_deg）。
 *   4. 通过 Chassis_YawLock_Enable 初始化 PID 并锁定起始朝向。
 *   5. 将控制阶段切换至 WP_CRUISE，下一次 Waypoint_Update 开始执行。
 *
 * @param  x     目标位置 X（m，世界坐标系）
 * @param  y     目标位置 Y（m，世界坐标系）
 * @param  theta 目标朝向（rad，与里程计 theta_rad 同参考系）
 *
 * @retval true  = 任务接受成功
 * @retval false = 当前正在执行中（busy），请等待 WP_DONE 后再下发
 */
bool Waypoint_SetTarget(float x, float y, float theta)
{
    /* 若当前正在执行，拒绝新任务（防止指令覆盖导致路径突变） */
    if (s_wp.target_active)
        return false;

    s_wp.target_x         = x;
    s_wp.target_y         = y;
    s_wp.target_theta_rad = theta;
    s_wp.settle_count     = 0;
    s_wp.settle_count2    = 0;
    s_wp.target_active    = true;

    /* 记录起点位置：用于 CTE 横向误差（Cross-Track Error）的投影计算 */
    OdomState_t cur = {0};
    if (OdomState_Get(&cur) && cur.valid)
    {
        s_wp.start_x = cur.x_m;
        s_wp.start_y = cur.y_m;

        float dx = x - cur.x_m;
        float dy = y - cur.y_m;
        s_wp.total_dist_m = sqrtf(dx * dx + dy * dy);
    }
    else
    {
        /* 里程计尚未就绪，退化处理：以原点为起点，禁用插值 */
        s_wp.start_x = 0.0f;
        s_wp.start_y = 0.0f;
        s_wp.total_dist_m = 0.0f;
    }

    /* 记录起始 Yaw 角：全向边走边转的插值基准 */
    s_wp.start_yaw_deg = cur.valid ? cur.yaw_deg : (theta * 180.0f / M_PI);
    s_wp.phase = WP_CRUISE;

    /* 初始化 YawLock PID，锁定在出发时的车头朝向 */
    Chassis_YawLock_Enable(s_wp.start_yaw_deg);

    return true;
}

/**
 * @brief  立即清除当前目标，停止底盘并回到 IDLE 状态。
 *
 * @details 强制停车场景（如紧急停止、任务取消）时调用。
 * @retval 无
 */
void Waypoint_ClearTarget(void)
{
    Chassis_YawLock_Disable();
    Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
    memset(&s_wp, 0, sizeof(s_wp));
    s_wp.phase = WP_IDLE;
}

/**
 * @brief  寻迹控制主循环更新函数（由 T7 以 50Hz 速率周期调用）。
 *
 * @details
 *   每次调用执行以下操作（视当前阶段而定）：
 *
 *   【WP_CRUISE 阶段】
 *     1. 计算路径投影向量（纵向 ux/uy，横向 nx/ny）。
 *     2. 计算纵向剩余距离 dist_long 和横向偏离误差 err_lat。
 *     3. 检测超时（500 ticks = 10s）。
 *     4. 检测到达（dist <= 4cm 或 dist_long <= 2cm），切换至 FINAL_ALIGN。
 *     5. 根据进度比例插值目标 Yaw，更新 YawLock 目标（边走边转）。
 *     6. 计算纵向速度（比例减速 + 爬行限速）和横向纠偏速度（CTE P 控制）。
 *     7. 将世界坐标速度旋转至车体坐标，调用 Chassis_SetVelocity 输出。
 *
 *   【WP_FINAL_ALIGN 阶段】
 *     1. 检测超时（250 ticks = 5s）。
 *     2. 首帧调用 Chassis_YawLock_Enable 切换 PID 目标至终点 Yaw（重置积分）。
 *     3. 下发零速，由 YawLock 自动叠加 wz 旋转对齐。
 *     4. 连续 WP_SETTLE_TICKS 帧满足 hdg_err < WP_ANG_TOL_DEG，标记 WP_DONE。
 *
 * @retval true  = 仍在执行中（需要继续调用）
 * @retval false = 当前阶段已结束或无活跃任务
 */
bool Waypoint_Update(void)
{
    if (!s_wp.target_active)
        return false;

    OdomState_t odom;
    if (!OdomState_Get(&odom) || !odom.valid)
    {
        /* 里程计数据无效时，停止底盘防止失控 */
        Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
        return true;
    }

    switch (s_wp.phase)
    {
    case WP_CRUISE:
    {
        /* ── 位置向量与绝对距离 ──────────────────────────────── */
        float dx   = s_wp.target_x - odom.x_m;
        float dy   = s_wp.target_y - odom.y_m;
        float dist = sqrtf(dx * dx + dy * dy);

        /* ── 路径投影向量计算 ─────────────────────────────────
         *   ux/uy：路径切向单位向量（起点→终点方向）
         *   nx/ny：路径法向单位向量（向左为正，用于 CTE 计算）
         */
        float dx_path  = s_wp.target_x - s_wp.start_x;
        float dy_path  = s_wp.target_y - s_wp.start_y;
        float path_len = sqrtf(dx_path * dx_path + dy_path * dy_path);

        float ux = 1.0f, uy = 0.0f;
        float nx = 0.0f, ny = 1.0f;
        if (path_len > 0.01f)
        {
            ux = dx_path / path_len;
            uy = dy_path / path_len;
            nx = -uy;  /* 法向量 = 切向量旋转 +90° */
            ny =  ux;
        }

        /* ── 纵向剩余距离 & 横向偏差（Cross-Track Error）──────
         *   dist_long > 0：还未到达终点投影面
         *   err_lat   > 0：车体在路径左侧偏离；< 0：在右侧偏离
         */
        float dist_long = dx * ux + dy * uy;
        float err_lat   = (odom.x_m - s_wp.start_x) * nx + (odom.y_m - s_wp.start_y) * ny;

        /* ── 巡航超时保护（10s = 500 ticks @ 50Hz）────────────── */
        s_wp.settle_count++;
        if (s_wp.settle_count >= 500U)
        {
            RTT_LOG_T7("[T7] TIMEOUT: cruise not reached, aborting.\n");
            Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
            Chassis_YawLock_Disable();
            s_wp.phase         = WP_DONE;
            s_wp.target_active = false;
            s_wp.settle_count  = 0;
            s_wp.settle_count2 = 0;
            return false;
        }

        /* ── 到达判定（双重保险）──────────────────────────────
         *   条件1：绝对距离 <= 4cm（标准进圈判定）
         *   条件2：纵向剩余 <= 2cm（防止高速越过终点后无法重新进圈）
         */
        if (dist <= WP_POS_TOL_M || dist_long <= 0.02f)
        {
            Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
            RTT_LOG_T7("[T7] Pos OK (dist=%.3f, dlong=%.3f), -> FINAL_ALIGN\n",
                       (double)dist, (double)dist_long);
            s_wp.phase         = WP_FINAL_ALIGN;
            s_wp.settle_count  = 0;
            s_wp.settle_count2 = 0;
            break;
        }

        /* ── 全向边走边转（Holonomic Move-and-Turn）─────────────
         *   根据行程进度 progress ∈ [0, 1] 在 start_yaw 与 target_yaw 之间线性插值，
         *   实时更新 YawLock 的目标角度，让车头平滑旋转，到达终点时恰好对齐目标朝向。
         */
        float progress = 1.0f;
        if (s_wp.total_dist_m > 0.01f)
        {
            progress = 1.0f - (dist_long / s_wp.total_dist_m);
            if (progress < 0.0f) progress = 0.0f;
            if (progress > 1.0f) progress = 1.0f;
        }
        float final_yaw_deg = s_wp.target_theta_rad * 180.0f / M_PI;
        float diff_deg      = wp_normalize_deg(final_yaw_deg - s_wp.start_yaw_deg);
        float interp_yaw    = wp_normalize_deg(s_wp.start_yaw_deg + diff_deg * progress);
        Chassis_YawLock_SetTarget(interp_yaw);

        /* ── 纵向速度控制（比例减速 + 终点爬行限速）───────────── */
        float v_long = WP_DIST_KP * dist_long;
        if (v_long > WP_MAX_SPEED_MPS) v_long = WP_MAX_SPEED_MPS;
        if (v_long < WP_MIN_SPEED_MPS) v_long = WP_MIN_SPEED_MPS;
        /* 进入减速区后切换至爬行速度，保证终点对齐精度 */
        if (dist_long <= WP_BLEND_DIST_M && v_long > WP_CRAWL_SPEED)
            v_long = WP_CRAWL_SPEED;

        /* ── 横向纠偏速度（CTE P 控制）──────────────────────────
         *   err_lat > 0（车体偏左）→ v_lat < 0（向右修正）
         *   限幅 ±0.5 m/s 防止过激纠偏导致蛇形行驶
         */
        float v_lat = -3.0f * err_lat;
        if      (v_lat >  0.50f) v_lat =  0.50f;
        else if (v_lat < -0.50f) v_lat = -0.50f;

        /* ── 世界坐标速度合成 → 车体坐标投影 ────────────────────
         *   先在世界坐标系下合成速度向量（沿路径切向 + 法向），
         *   再通过当前 theta 旋转矩阵投影到车体前向/侧向，供 IK 使用。
         */
        float vx_w = v_long * ux + v_lat * nx;
        float vy_w = v_long * uy + v_lat * ny;

        float c    = cosf(odom.theta_rad);
        float s    = sinf(odom.theta_rad);
        float vx_b = (vx_w * c + vy_w * s);   /* 车体前进方向（X轴） */
        float vy_b = (-vx_w * s + vy_w * c);  /* 车体横移方向（Y轴） */

        Chassis_SetVelocity(vx_b, vy_b, 0.0f);
        break;
    }

    case WP_FINAL_ALIGN:
    {
        /* 计算当前航向与目标航向的有符号误差（归一化到 ±180°） */
        float target_deg       = s_wp.target_theta_rad * 180.0f / M_PI;
        float hdg_err_signed   = wp_normalize_deg(target_deg - odom.yaw_deg);
        float hdg_err          = fabsf(hdg_err_signed);

        /* ── 对齐超时保护（5s = 250 ticks @ 50Hz）────────────── */
        s_wp.settle_count++;
        if (s_wp.settle_count >= 250U)
        {
            RTT_LOG_T7("[T7] FINAL_ALIGN TIMEOUT: err=%.1f deg, force done.\n",
                       (double)hdg_err);
            Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
            Chassis_YawLock_Disable();
            s_wp.phase         = WP_DONE;
            s_wp.target_active = false;
            return false;
        }

        /* ── 首帧初始化：重新 Enable YawLock 并清零 PID 积分 ─────
         *   WP_CRUISE 阶段用的是 SetTarget（保留积分）；
         *   进入 FINAL_ALIGN 后需要 Enable（重置积分），以最快速度对准终点 Yaw。
         */
        if (s_wp.settle_count == 1U)
        {
            Chassis_YawLock_Enable(target_deg);
            RTT_LOG_T7("[T7] FINAL_ALIGN: target=%.1f cur=%.1f err=%.1f deg\n",
                       (double)target_deg, (double)odom.yaw_deg, (double)hdg_err);
        }

        /* vx=vy=0，YawLock 内部自动叠加 wz 让车头旋转对准目标角度 */
        Chassis_SetVelocity(0.0f, 0.0f, 0.0f);

        /* ── 稳定判定：连续 WP_SETTLE_TICKS 帧误差达标才确认到达 ─ */
        if (hdg_err <= WP_ANG_TOL_DEG)
        {
            s_wp.settle_count2++;
            if (s_wp.settle_count2 >= (uint32_t)WP_SETTLE_TICKS)
            {
                RTT_LOG_T7("[T7] FINAL_ALIGN done: err=%.1f deg\n", (double)hdg_err);
                Chassis_YawLock_Disable();
                s_wp.phase         = WP_DONE;
                s_wp.target_active = false;
                s_wp.settle_count2 = 0;
                return false;
            }
        }
        else
        {
            /* 误差超标则重置稳定计数，防止抖动时误触发 */
            s_wp.settle_count2 = 0;
        }
        break;
    }

    case WP_DONE:
    case WP_IDLE:
    default:
        break;
    }

    return true;
}
