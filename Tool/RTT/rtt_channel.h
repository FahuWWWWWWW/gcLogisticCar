#ifndef __RTT_CHANNEL_H__
#define __RTT_CHANNEL_H__

#include <stdint.h>
#include <stdarg.h>
#include "stm32f4xx.h"
#include "SEGGER_RTT.h"

/*
 * 常见误区说明：
 * J-Link RTT Viewer 里的 "Terminal 0", "Terminal 1" 标签页并不是独立的物理通道（RTT_UpBuffer 1, 2）。
 * 而是利用特殊的终端控制码（如 "\xFF\x01"）全都在【物理通道 0】(Up-Buffer 0)上进行的复用分发！
 *
 * 若要让 Shell、LOG、EVENT 各自在不同的 Terminal 标签页输出，
 * 我们需要指定它们各自的终端(Terminal) ID，但统一通过底层辅助函数向物理通道 0 发送。
 */

/**
 * @brief RTT 虚拟终端编号定义。
 */
#define RTT_TERM_SHELL 0U
#define RTT_TERM_LOG   1U
#define RTT_TERM_EVENT 2U
#define RTT_TERM_ADC   3U
#define RTT_TERM_TASK  4U
#define RTT_TERM_DEBUG 5U

/**
 * @brief RTT 物理上行通道编号（统一使用通道 0）。
 */
#define RTT_PHY_CH_0 0U

#ifndef RTT_LOG_OUTPUT_ENABLE
#define RTT_LOG_OUTPUT_ENABLE 1U
#endif

/**
 * @brief 向指定 RTT 终端输出字符串。
 * @param terminal 目标虚拟终端
 * @param s        待输出字符串
 * @note 默认可由 RTT_LOG_OUTPUT_ENABLE 全局关闭。
 */
static inline void RTT_LogString(uint8_t terminal, const char *s)
{
#if (RTT_LOG_OUTPUT_ENABLE == 0U)
    (void)terminal;
    (void)s;
    return;
#else
    if (__get_IPSR() != 0U)
        return;
    // 切换到目标Terminal -> 向物理通道0发数据 -> 切回 Shell 所在的 Terminal 0
    SEGGER_RTT_SetTerminal(terminal);
    SEGGER_RTT_WriteString(RTT_PHY_CH_0, s);
    SEGGER_RTT_SetTerminal(RTT_TERM_SHELL);
#endif
}

/**
 * @brief 向指定 RTT 终端格式化输出字符串。
 * @param terminal 目标虚拟终端
 * @param sFormat  printf 风格格式串
 * @note 默认可由 RTT_LOG_OUTPUT_ENABLE 全局关闭。
 */
static inline void RTT_LogPrintf(uint8_t terminal, const char *sFormat, ...)
{
#if (RTT_LOG_OUTPUT_ENABLE == 0U)
    (void)terminal;
    (void)sFormat;
    return;
#else
    if (__get_IPSR() != 0U)
        return;
    va_list paramList;
    va_start(paramList, sFormat);

    SEGGER_RTT_SetTerminal(terminal);
    SEGGER_RTT_vprintf(RTT_PHY_CH_0, sFormat, &paramList);
    SEGGER_RTT_SetTerminal(RTT_TERM_SHELL);

    va_end(paramList);
#endif
}

#endif /* __RTT_CHANNEL_H__ */
