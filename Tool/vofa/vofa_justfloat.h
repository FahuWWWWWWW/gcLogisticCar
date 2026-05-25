#ifndef __VOFA_JUSTFLOAT_H__
#define __VOFA_JUSTFLOAT_H__

#include <stdint.h>

/**
 * @brief 通过 RTT 或者 串口 发送 VOFA+ JustFloat 协议格式的数据帧
 * @param ch_rtt  RTT 上行通道索引 (例如 2)
 * @param data    浮点数据数组指针
 * @param count   浮点数据个数 (通道数)
 */
void Vofa_SendJustFloatByRTT(unsigned int ch_rtt, float *data, uint16_t count);

#endif /* __VOFA_JUSTFLOAT_H__ */