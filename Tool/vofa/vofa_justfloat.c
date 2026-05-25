#include "vofa_justfloat.h"
#include "SEGGER_RTT.h"
#include <string.h>

void Vofa_SendJustFloatByRTT(unsigned int ch_rtt, float *data, uint16_t count)
{
    // 每次发送 4字节的 float
    SEGGER_RTT_Write(ch_rtt, data, count * sizeof(float));
    
    // 发送 JustFloat 协议帧尾: 0x00, 0x00, 0x80, 0x7F
    const uint8_t tail[4] = {0x00, 0x00, 0x80, 0x7F};
    SEGGER_RTT_Write(ch_rtt, tail, sizeof(tail));
}