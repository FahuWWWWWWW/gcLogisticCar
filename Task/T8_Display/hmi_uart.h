#ifndef HMI_UART_H
#define HMI_UART_H

#include <stdint.h>
#include <stddef.h>

void HMI_UART_Init(void);
void HMI_UART_Send(const uint8_t *data, size_t len);

#endif
