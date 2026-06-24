#ifndef QR_QUEUE_H
#define QR_QUEUE_H

#include "cmsis_os.h"
#include <stdint.h>

#define QR_MSG_MAX  64

extern osMessageQueueId_t g_qr_queue;

int  QR_Queue_Init(void);
int  QR_Queue_Send(const char *text, uint8_t len);
int  QR_Queue_Recv(char *buf, uint8_t *len, uint32_t timeout_ms);

#endif
