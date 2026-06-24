#include "qr_queue.h"
#include <string.h>

#define QR_QUEUE_LEN  4

static uint8_t s_qr_buf[QR_QUEUE_LEN * QR_MSG_MAX];
static StaticSemaphore_t s_qr_cb;
static const osMessageQueueAttr_t s_qr_attr = {
    .name = "QR_Queue",
    .cb_mem  = &s_qr_cb,
    .cb_size = sizeof(s_qr_cb),
    .mq_mem  = &s_qr_buf,
    .mq_size = sizeof(s_qr_buf),
};

osMessageQueueId_t g_qr_queue;

int QR_Queue_Init(void)
{
    g_qr_queue = osMessageQueueNew(QR_QUEUE_LEN, QR_MSG_MAX, &s_qr_attr);
    return (g_qr_queue != NULL) ? 0 : -1;
}

int QR_Queue_Send(const char *text, uint8_t len)
{
    if (g_qr_queue == NULL) return -1;
    if (len > QR_MSG_MAX) len = QR_MSG_MAX;
    return (osMessageQueuePut(g_qr_queue, text, 0, 0) == osOK) ? 0 : -1;
}

int QR_Queue_Recv(char *buf, uint8_t *len, uint32_t timeout_ms)
{
    char tmp[QR_MSG_MAX];
    if (g_qr_queue == NULL) return -1;
    if (osMessageQueueGet(g_qr_queue, tmp, NULL, timeout_ms) != osOK) return -1;
    size_t slen = strnlen(tmp, QR_MSG_MAX);
    if (len) *len = (uint8_t)slen;
    memcpy(buf, tmp, slen);
    buf[slen] = '\0';
    return 0;
}
