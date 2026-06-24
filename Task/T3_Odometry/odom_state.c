/**
 * @file    odom_state.c
 * @brief   里程计全局状态共享缓存（线程安全）
 *
 * @details
 *   本模块是里程计数据在多任务之间的"总线"：
 *   - T3_Odometry 负责写入（调用 OdomState_Update）
 *   - T4_Chassis_Ctrl / T7_Path_Exec 等负责读取（调用 OdomState_Get）
 *
 *   所有读写均通过 FreeRTOS Mutex 进行保护，互斥超时上限为 5ms，
 *   防止高频控制环（50~100Hz）因锁竞争而产生优先级反转或死锁。
 *
 * @note    本文件不包含任何运动学计算逻辑，仅负责数据共享。
 */

#include "odom_state.h"
#include "cmsis_os.h"
#include <string.h>

/* ============================================================
 * 模块内部状态（文件作用域）
 * ============================================================ */

/** @brief 里程计数据全局快照，由 T3 写入，T4/T7 读出 */
static OdomState_t g_odom;

/** @brief 外部复位请求标志，由 T7 写入，T3 消费后清零（原子操作，无需加锁） */
static volatile uint8_t g_odom_reset_pending = 0U;

/** @brief FreeRTOS 互斥量句柄，保护 g_odom 的读写竞争 */
static osMutexId_t g_odom_mutex;

/** @brief 静态分配互斥量控制块（避免 FreeRTOS 从堆中动态分配，提升实时可靠性） */
static StaticSemaphore_t g_odom_mutex_cb;

/** @brief 互斥量创建属性（优先级继承，防止优先级反转；静态内存分配） */
static const osMutexAttr_t g_odom_mutex_attr = {
    .name      = "OdomMutex",
    .attr_bits = osMutexPrioInherit,    /* 优先级继承：低优先级任务持锁时临时提升优先级 */
    .cb_mem    = &g_odom_mutex_cb,
    .cb_size   = sizeof(g_odom_mutex_cb),
};

/* ============================================================
 * 公共接口实现
 * ============================================================ */

/**
 * @brief  初始化里程计共享状态模块。
 *
 * @details
 *   在系统启动时，由 T3_Odometry_Task 调用一次。
 *   - 清零全局快照
 *   - 创建互斥量（若尚未创建）
 *
 * @retval 无
 */
void OdomState_Init(void)
{
  memset(&g_odom, 0, sizeof(g_odom));
  if (g_odom_mutex == NULL)
  {
    g_odom_mutex = osMutexNew(&g_odom_mutex_attr);
  }
}

/**
 * @brief  将最新一帧里程计数据写入全局快照（由 T3 在 100Hz 循环中调用）。
 *
 * @param  state: 指向本帧有效的里程计数据的指针，不可为 NULL
 *
 * @note   超时限制为 5ms。若锁竞争超时则直接放弃本帧写入，
 *         避免 T3 100Hz 控制环因锁阻塞而降频。
 *
 * @retval 无
 */
void OdomState_Update(const OdomState_t *state)
{
  if ((state == NULL) || (g_odom_mutex == NULL))
  {
    return;
  }
  /* [FIX] 有限超时替代 osWaitForever，防止 T3 持锁时阻塞其他任务 */
  if (osMutexAcquire(g_odom_mutex, pdMS_TO_TICKS(5)) == osOK)
  {
    g_odom = *state;
    osMutexRelease(g_odom_mutex);
  }
}

/**
 * @brief  发出里程计复位请求（由 T7 PathFollowTest 在起跑前调用）。
 *
 * @details
 *   该函数仅设置一个 volatile 标志位，不直接修改里程计状态。
 *   真正的复位操作由 T3_Odometry_Task 的主循环在下一个 100Hz tick 中消费执行，
 *   从而保证复位与 FK 积分在同一线程中串行完成，避免数据竞争。
 *
 * @retval 无
 */
void OdomState_RequestReset(void)
{
  g_odom_reset_pending = 1U;
}

/**
 * @brief  读取并清除一次复位请求（由 T3 在主循环末尾调用）。
 *
 * @details
 *   "消费" 语义：返回 1 后即自动将标志清零，确保一次请求只触发一次复位。
 *
 * @retval 1 = 存在待执行的复位请求；0 = 无请求
 */
uint8_t OdomState_ConsumeResetPending(void)
{
  uint8_t pending = g_odom_reset_pending;
  g_odom_reset_pending = 0U;
  return pending;
}

/**
 * @brief  读取最新一帧里程计全局快照（供 T4/T7 等消费者任务调用）。
 *
 * @param  state: 调用方提供的输出缓冲区指针，不可为 NULL
 *
 * @note   超时限制为 5ms。若 T3 正持锁写入且超时，则返回 false，
 *         调用方（T7 50Hz 控制环）应在本帧跳过控制输出，下一帧重试。
 *
 * @retval true  = 读取成功且 state->valid == true（数据有效可用）
 * @retval false = 互斥量超时或数据尚未标记为有效
 */
bool OdomState_Get(OdomState_t *state)
{
  if ((state == NULL) || (g_odom_mutex == NULL))
  {
    return false;
  }
  /* [FIX] 有限超时替代 osWaitForever，防止 T7 50Hz 控制环被 T3 互斥锁无限期阻塞 */
  if (osMutexAcquire(g_odom_mutex, pdMS_TO_TICKS(5)) != osOK)
  {
    return false;
  }
  *state = g_odom;
  osMutexRelease(g_odom_mutex);
  return state->valid;
}
