#include "hmi_protocol.h"
#include "hmi_uart.h"
#include "rtt_channel.h"
#include <string.h>
#include <stdio.h>

#define FRAME_END  0xFF
#define FRAME_HEAD 0x55

/* TX (MCU→屏): 三个 0xFF 结尾; RX (屏→MCU): 单个 0xFF 结尾 */

enum {
    ST_IDLE,
    ST_DATA,
};

static struct {
    uint8_t buf[HMI_RX_BUF_SIZE];
    uint8_t len;
    uint8_t state;
} s_rx;

static struct {
    HMI_Event_t ev[HMI_EVENT_QUEUE];
    uint8_t head;
    uint8_t tail;
    uint8_t count;
} s_evq;

static struct {
    uint8_t buf[HMI_RX_BUF_SIZE];
    uint8_t len;
    int     ready;
} s_raw;

static uint8_t s_tx_buf[64];

static void push_event(uint8_t page, uint8_t ctrl, uint8_t event)
{
    if (s_evq.count < HMI_EVENT_QUEUE) {
        s_evq.ev[s_evq.tail].page  = page;
        s_evq.ev[s_evq.tail].ctrl  = ctrl;
        s_evq.ev[s_evq.tail].event = event;
        s_evq.tail = (s_evq.tail + 1) % HMI_EVENT_QUEUE;
        s_evq.count++;
    }
}

int HMI_Proto_GetRaw(uint8_t *buf, size_t *len)
{
    if (!s_raw.ready) return 0;
    size_t copy_len = s_raw.len;
    if (*len < copy_len) copy_len = *len;
    memcpy(buf, s_raw.buf, copy_len);
    *len = copy_len;
    s_raw.ready = 0;
    return 1;
}

void HMI_Proto_Init(void)
{
    s_rx.state = ST_IDLE;
    s_rx.len = 0;
    s_evq.head = 0;
    s_evq.tail = 0;
    s_evq.count = 0;
    s_raw.ready = 0;
    s_raw.len = 0;
}

void HMI_Proto_FeedByte(uint8_t byte)
{
    switch (s_rx.state) {
    case ST_IDLE:
        if (byte == FRAME_HEAD) {
            s_rx.state = ST_DATA;
            s_rx.len = 0;
        }
        break;

    case ST_DATA:
        if (byte == FRAME_END) {
            s_raw.len = s_rx.len;
            if (s_raw.len > HMI_RX_BUF_SIZE) s_raw.len = HMI_RX_BUF_SIZE;
            memcpy(s_raw.buf, s_rx.buf, s_raw.len);
            s_raw.ready = 1;
            if (s_rx.len >= 3) {
                push_event(s_rx.buf[0], s_rx.buf[1], s_rx.buf[2]);
            }
            s_rx.state = ST_IDLE;
        } else {
            if (s_rx.len < HMI_RX_BUF_SIZE) {
                s_rx.buf[s_rx.len++] = byte;
            }
        }
        break;
    }
}

int HMI_Proto_GetEvent(HMI_Event_t *ev)
{
    if (s_evq.count == 0) return 0;
    *ev = s_evq.ev[s_evq.head];
    s_evq.head = (s_evq.head + 1) % HMI_EVENT_QUEUE;
    s_evq.count--;
    return 1;
}

int HMI_Proto_GetRawCode(uint8_t code)
{
    uint8_t raw[4];
    size_t len = sizeof(raw);
    if (HMI_Proto_GetRaw(raw, &len)) {
        return (len >= 1 && raw[0] == code);
    }
    return 0;
}

static void send_frame(uint8_t cmd, const uint8_t *payload, uint8_t plen)
{
    uint8_t i = 0;
    s_tx_buf[i++] = FRAME_HEAD;
    s_tx_buf[i++] = cmd;
    for (uint8_t j = 0; j < plen; j++) {
        s_tx_buf[i++] = payload[j];
    }
    s_tx_buf[i++] = FRAME_END;
    s_tx_buf[i++] = FRAME_END;
    s_tx_buf[i++] = FRAME_END;
    /* TX hex dump */
    char hex[128];
    int pos = 0;
    for (uint8_t k = 0; k < i && pos < (int)sizeof(hex) - 8; k++) {
        pos += snprintf(hex + pos, sizeof(hex) - pos, " %02X", s_tx_buf[k]);
    }
    RTT_LOG_T8("[TX]%s\n", hex);
    HMI_UART_Send(s_tx_buf, i);
}

void HMI_SendText(uint8_t page, uint8_t ctrl, const char *text)
{
    uint8_t payload[2 + 32];
    payload[0] = page;
    payload[1] = ctrl;
    size_t slen = strlen(text);
    if (slen > 30) slen = 30;
    memcpy(&payload[2], text, slen);
    send_frame(HMI_CMD_TXT, payload, 2 + slen);
}

void HMI_SendNum(uint8_t page, uint8_t ctrl, int32_t val)
{
    uint8_t payload[6];
    payload[0] = page;
    payload[1] = ctrl;
    payload[2] = (uint8_t)(val & 0xFF);
    payload[3] = (uint8_t)((val >> 8) & 0xFF);
    payload[4] = (uint8_t)((val >> 16) & 0xFF);
    payload[5] = (uint8_t)((val >> 24) & 0xFF);
    send_frame(HMI_CMD_NUM, payload, 6);
}

void HMI_SendVisible(uint8_t page, uint8_t ctrl, uint8_t visible)
{
    uint8_t payload[3];
    payload[0] = page;
    payload[1] = ctrl;
    payload[2] = visible ? 1 : 0;
    send_frame(HMI_CMD_VIS, payload, 3);
}

void HMI_SendCmd(const char *cmd)
{
    size_t len = strlen(cmd);
    if (len > sizeof(s_tx_buf) - 3) len = sizeof(s_tx_buf) - 3;
    memcpy(s_tx_buf, cmd, len);
    s_tx_buf[len]     = FRAME_END;
    s_tx_buf[len + 1] = FRAME_END;
    s_tx_buf[len + 2] = FRAME_END;
    RTT_LOG_T8("[TX] %s\n", cmd);
    HMI_UART_Send(s_tx_buf, len + 3);
}
