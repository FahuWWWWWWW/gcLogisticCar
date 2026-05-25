/**
 * ============================================================================
 * @file    shell_port_rtt.c
 * @brief   Letter-Shell 的 RTT 端口：把 shell 的 read/write 绑定到 SEGGER RTT。
 * ============================================================================
 * 运行模型：
 * - UserShell_Task() 在主循环中轮询读取 RTT down-buffer 的字符流，逐字喂给 shellHandler().
 * - write() 直接写 RTT up-buffer。
 *
 * 注意事项：
 * - RTT 物理通道与“Viewer 里的 Terminal 标签页”是两回事：本工程将日志/事件等用虚拟终端复用。
 * - down-buffer 采用 BLOCK_IF_FIFO_FULL：如果上位机不读取，写入可能阻塞；
 *   现场高频日志建议走 RTT_TERM_LOG/ADC 等分流并控制频率。
 */

#include "shell_port_rtt.h"
#include "SEGGER_RTT.h"
#include "rtt_channel.h"
#include "shell.h"

// 声明我们要用的 RTT 物理通道
#define RTT_SHELL_INDEX RTT_PHY_CH_0

Shell shell;
char shellBuffer[512];

/**
 * @brief RTT 写入字符接口
 */
signed short userShellWrite(char *data, unsigned short len)
{
    // 关键点：letter-shell 的输出走 write()，如果不显式切回 Terminal0，
    // 上位机可能会把输出归类到上一次被切换到的 Terminal（从而 Terminal0 看起来“空白”）。
    (void)SEGGER_RTT_SetTerminal(RTT_TERM_SHELL);
    return (signed short)SEGGER_RTT_Write(RTT_SHELL_INDEX, data, len);
}

/**
 * @brief RTT 读取字符接口
 */
signed short userShellRead(char *data, unsigned short len)
{
    unsigned bytes = SEGGER_RTT_Read(RTT_SHELL_INDEX, data, len);
    if (bytes > 0)
        return bytes;
    return 0; // 没有读到时返回 0 或 -1 取决于 letter shell 配置
}

void UserShell_Init(void)
{
    shell.write = userShellWrite;
    shell.read = userShellRead;
    (void)SEGGER_RTT_SetFlagsDownBuffer(RTT_SHELL_INDEX, SEGGER_RTT_MODE_BLOCK_IF_FIFO_FULL);
    shellInit(&shell, shellBuffer, 512);
}

/**
 * @brief 可以放入 while(1) 或定时器调用的处理函数
 */
void UserShell_Task(void)
{
    char data = 0;
    while (SEGGER_RTT_Read(RTT_SHELL_INDEX, &data, 1) > 0)
    {
        shellHandler(&shell, data);
    }
}
