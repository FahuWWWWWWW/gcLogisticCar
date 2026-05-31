/**
 * @file    odom_state.c
 */

#include "odom_state.h"
#include "cmsis_os.h"
#include <string.h>

static OdomState_t g_odom;
static volatile uint8_t g_odom_reset_pending = 0U;
static osMutexId_t g_odom_mutex;
static StaticSemaphore_t g_odom_mutex_cb;
static const osMutexAttr_t g_odom_mutex_attr = {
    .name = "OdomMutex",
    .attr_bits = osMutexPrioInherit,
    .cb_mem = &g_odom_mutex_cb,
    .cb_size = sizeof(g_odom_mutex_cb),
};

void OdomState_Init(void)
{
  memset(&g_odom, 0, sizeof(g_odom));
  if (g_odom_mutex == NULL)
  {
    g_odom_mutex = osMutexNew(&g_odom_mutex_attr);
  }
}

void OdomState_Update(const OdomState_t *state)
{
  if ((state == NULL) || (g_odom_mutex == NULL))
  {
    return;
  }
  if (osMutexAcquire(g_odom_mutex, osWaitForever) == osOK)
  {
    g_odom = *state;
    osMutexRelease(g_odom_mutex);
  }
}

void OdomState_RequestReset(void)
{
  g_odom_reset_pending = 1U;
}

uint8_t OdomState_ConsumeResetPending(void)
{
  uint8_t pending = g_odom_reset_pending;
  g_odom_reset_pending = 0U;
  return pending;
}

bool OdomState_Get(OdomState_t *state)
{
  if ((state == NULL) || (g_odom_mutex == NULL))
  {
    return false;
  }
  if (osMutexAcquire(g_odom_mutex, osWaitForever) != osOK)
  {
    return false;
  }
  *state = g_odom;
  osMutexRelease(g_odom_mutex);
  return state->valid;
}
