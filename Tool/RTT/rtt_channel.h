/**
 * @file    rtt_channel.h
 * @brief   RTT 虚拟终端分流 + 浮点友好日志
 *
 * J-Link RTT Viewer：在窗口菜单或标签区选择 **Terminal 0 ~ 15**，
 * 各任务日志写入不同 Terminal ID，避免挤在同一页。
 *
 * 带小数的日志请用 RTT_LogPrintfEx / RTT_LOG_T1(...) 等宏（内部 snprintf）。
 * 旧版 RTT_LogPrintf 仅支持整数格式（SEGGER 内建 printf）。
 */

#ifndef __RTT_CHANNEL_H__
#define __RTT_CHANNEL_H__

#include <stdint.h>
#include <stdarg.h>
#include "stm32f4xx.h"
#include "SEGGER_RTT.h"

/* 虚拟 Terminal ID（对应 RTT Viewer 的 Terminal N 页） */
#define RTT_TERM_SHELL   0U
#define RTT_TERM_LOG     1U  /* USB/CDC 细节 */
#define RTT_TERM_EVENT   2U  /* 按键等 */
#define RTT_TERM_ADC     3U
#define RTT_TERM_T1      4U  /* IMU */
#define RTT_TERM_T2      5U  /* CAN / 编码器 */
#define RTT_TERM_T3      6U  /* 里程计 */
#define RTT_TERM_T4      7U  /* 底盘 */
#define RTT_TERM_T5      8U  /* 通信 / USB */
#define RTT_TERM_T6      9U  /* 机械臂控制 */
#define RTT_TERM_T7      10U /* 路径跟踪 */
#define RTT_TERM_T8      11U /* OLED 显示 */
#define RTT_TERM_T9      12U /* 看门狗 \ FSM */
#define RTT_TERM_T10     13U /* GM65 扫码 */
#define RTT_TERM_DEBUG   14U

/** @deprecated 历史遗留 — 误指向 T1(IMU)，请勿使用；T5 相关日志已改为 RTT_TERM_T5 */
#define RTT_TERM_TASK    RTT_TERM_T1

#define RTT_PHY_CH_0     0U

#ifndef RTT_LOG_OUTPUT_ENABLE
#define RTT_LOG_OUTPUT_ENABLE 1U
#endif

static inline void RTT_LogString(uint8_t terminal, const char *s)
{
#if (RTT_LOG_OUTPUT_ENABLE == 0U)
  (void)terminal;
  (void)s;
  return;
#else
  if ((__get_IPSR() != 0U) || (s == NULL))
  {
    return;
  }
  SEGGER_RTT_SetTerminal(terminal);
  SEGGER_RTT_WriteString(RTT_PHY_CH_0, s);
  SEGGER_RTT_SetTerminal(RTT_TERM_SHELL);
#endif
}

static inline void RTT_LogPrintf(uint8_t terminal, const char *sFormat, ...)
{
#if (RTT_LOG_OUTPUT_ENABLE == 0U)
  (void)terminal;
  (void)sFormat;
  return;
#else
  va_list paramList;

  if ((__get_IPSR() != 0U) || (sFormat == NULL))
  {
    return;
  }
  va_start(paramList, sFormat);
  SEGGER_RTT_SetTerminal(terminal);
  SEGGER_RTT_vprintf(RTT_PHY_CH_0, sFormat, &paramList);
  SEGGER_RTT_SetTerminal(RTT_TERM_SHELL);
  va_end(paramList);
#endif
}

/** 在 osKernelStart 之前调用一次（创建 RTT 日志互斥） */
void RTT_LogModuleInit(void);

/** 支持 %f 的格式化输出（任务上下文使用，勿在 ISR 调用） */
void RTT_LogPrintfEx(uint8_t terminal, const char *fmt, ...);

#define RTT_LOG_T1(fmt, ...)  RTT_LogPrintfEx(RTT_TERM_T1, fmt, ##__VA_ARGS__)
#define RTT_LOG_T2(fmt, ...)  RTT_LogPrintfEx(RTT_TERM_T2, fmt, ##__VA_ARGS__)
#define RTT_LOG_T3(fmt, ...)  RTT_LogPrintfEx(RTT_TERM_T3, fmt, ##__VA_ARGS__)
#define RTT_LOG_T4(fmt, ...)  RTT_LogPrintfEx(RTT_TERM_T4, fmt, ##__VA_ARGS__)
#define RTT_LOG_T5(fmt, ...)  RTT_LogPrintfEx(RTT_TERM_T5, fmt, ##__VA_ARGS__)
#define RTT_LOG_T6(fmt, ...)  RTT_LogPrintfEx(RTT_TERM_T6, fmt, ##__VA_ARGS__)
#define RTT_LOG_T7(fmt, ...)  RTT_LogPrintfEx(RTT_TERM_T7, fmt, ##__VA_ARGS__)
#define RTT_LOG_T8(fmt, ...)  RTT_LogPrintfEx(RTT_TERM_T8, fmt, ##__VA_ARGS__)
#define RTT_LOG_T9(fmt, ...)  RTT_LogPrintfEx(RTT_TERM_T9, fmt, ##__VA_ARGS__)
#define RTT_LOG_T10(fmt, ...) RTT_LogPrintfEx(RTT_TERM_T10, fmt, ##__VA_ARGS__)
#define RTT_LOG_CDC(fmt, ...) RTT_LogPrintfEx(RTT_TERM_LOG, fmt, ##__VA_ARGS__)

#endif /* __RTT_CHANNEL_H__ */
