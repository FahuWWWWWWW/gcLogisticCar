/**
 * @file    rtt_log.c
 * @brief   snprintf 浮点日志（静态缓冲 + 互斥，避免多任务栈溢出与 printf 重入）
 */

#include "rtt_channel.h"
#include "usart.h"
#include "cmsis_os.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#ifndef GC_LOG_USART1
#define GC_LOG_USART1 1
#endif

static void log_usart1_write(const char *s)
{
#if (GC_LOG_USART1 != 0)
  size_t len;

  if ((__get_IPSR() != 0U) || (s == NULL))
  {
    return;
  }
  len = strlen(s);
  if (len == 0U)
  {
    return;
  }
  (void)HAL_UART_Transmit(&huart1, (const uint8_t *)s, (uint16_t)len, 100U);
#endif
}

#ifndef RTT_LOG_LINE_MAX
#define RTT_LOG_LINE_MAX  128U
#endif

static char g_rtt_line[RTT_LOG_LINE_MAX];
static osMutexId_t g_rtt_mtx;
static StaticSemaphore_t g_rtt_mtx_cb;
static const osMutexAttr_t g_rtt_mtx_attr = {
    .name = "RttLog",
    .attr_bits = osMutexPrioInherit,
    .cb_mem = &g_rtt_mtx_cb,
    .cb_size = sizeof(g_rtt_mtx_cb),
};

void RTT_LogModuleInit(void)
{
  if (g_rtt_mtx == NULL)
  {
    g_rtt_mtx = osMutexNew(&g_rtt_mtx_attr);
  }
}

void RTT_LogPrintfEx(uint8_t terminal, const char *fmt, ...)
{
  va_list ap;

#if (RTT_LOG_OUTPUT_ENABLE == 0U)
  (void)terminal;
  (void)fmt;
  return;
#else
  if ((__get_IPSR() != 0U) || (fmt == NULL))
  {
    return;
  }

  if (g_rtt_mtx != NULL)
  {
    (void)osMutexAcquire(g_rtt_mtx, osWaitForever);
  }

  va_start(ap, fmt);
  (void)vsnprintf(g_rtt_line, sizeof(g_rtt_line), fmt, ap);
  va_end(ap);

  g_rtt_line[sizeof(g_rtt_line) - 1U] = '\0';
  RTT_LogString(terminal, g_rtt_line);
  log_usart1_write(g_rtt_line);

  if (g_rtt_mtx != NULL)
  {
    (void)osMutexRelease(g_rtt_mtx);
  }
#endif
}
