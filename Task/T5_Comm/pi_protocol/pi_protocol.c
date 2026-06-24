/**
 ******************************************************************************
 * @file    pi_protocol.c
 * @brief   树莓派通讯协议：帧编解码与状态机解析
 ******************************************************************************
 */

#include "pi_protocol.h"
#include "usb_cdc_interface.h"
#include "rtt_channel.h"
#include <string.h>

static rpi_parse_state_t g_parse_state = RPI_STATE_HUNT_AA;
static rpi_proto_frame_t g_recv_frame;
static uint8_t g_recv_buf[RPI_PROTO_MAX_LEN];
static uint8_t g_recv_idx;
static uint8_t g_payload_idx;
static uint16_t g_recv_crc;
static uint8_t g_recv_len;
static uint8_t g_seq_counter;

uint16_t RPI_CRC16_CCITT(const uint8_t *data, uint8_t len)
{
    uint16_t crc = 0xFFFFU;

    for (uint8_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (uint8_t j = 0; j < 8; j++) {
            if (crc & 0x8000U) {
                crc = (uint16_t)((crc << 1) ^ 0x1021U);
            } else {
                crc <<= 1;
            }
            crc &= 0xFFFFU;
        }
    }

    return crc;
}

void RPI_Proto_Init(void)
{
    RPI_Proto_Reset();
    g_seq_counter = 0;
    RTT_LogPrintf(RTT_TERM_T5, "[PI] Protocol initialized\r\n");
}

void RPI_Proto_Reset(void)
{
    g_parse_state = RPI_STATE_HUNT_AA;
    g_recv_idx = 0;
    g_payload_idx = 0;
}

rpi_proto_frame_t *RPI_Proto_ProcessByte(uint8_t byte)
{
    rpi_proto_frame_t *delivered = NULL;

    switch (g_parse_state) {
    case RPI_STATE_HUNT_AA:
        if (byte == RPI_PROTO_SYNC1) {
            g_recv_idx = 0;
            g_recv_buf[g_recv_idx++] = byte;
            g_parse_state = RPI_STATE_HUNT_55;
        }
        break;

    case RPI_STATE_HUNT_55:
        if (byte == RPI_PROTO_SYNC2) {
            g_recv_buf[g_recv_idx++] = byte;
            g_parse_state = RPI_STATE_LEN;
        } else if (byte == RPI_PROTO_SYNC1) {
            g_recv_idx = 1;
            g_recv_buf[0] = byte;
        } else {
            g_parse_state = RPI_STATE_HUNT_AA;
        }
        break;

    case RPI_STATE_LEN:
        /* LEN = CMD + SEQ + PAYLOAD（不含 CRC） */
        g_recv_len = byte;
        g_recv_buf[g_recv_idx++] = byte;
        if (g_recv_len < 2U || g_recv_len > (RPI_PROTO_MAX_LEN - 5U)) {
            g_parse_state = RPI_STATE_HUNT_AA;
        } else {
            g_parse_state = RPI_STATE_CMD;
        }
        break;

    case RPI_STATE_CMD:
        g_recv_frame.cmd = byte;
        g_recv_buf[g_recv_idx++] = byte;
        g_parse_state = RPI_STATE_SEQ;
        break;

    case RPI_STATE_SEQ:
        g_recv_frame.seq = byte;
        g_recv_buf[g_recv_idx++] = byte;
        g_recv_frame.payload_len = (uint8_t)(g_recv_len - 2U);
        g_payload_idx = 0;
        if (g_recv_frame.payload_len > 0U) {
            g_parse_state = RPI_STATE_PAYLOAD;
        } else {
            g_parse_state = RPI_STATE_CRC1;
        }
        break;

    case RPI_STATE_PAYLOAD:
        g_recv_frame.payload[g_payload_idx++] = byte;
        g_recv_buf[g_recv_idx++] = byte;
        if (g_payload_idx >= g_recv_frame.payload_len) {
            g_parse_state = RPI_STATE_CRC1;
        }
        break;

    case RPI_STATE_CRC1:
        g_recv_crc = byte;
        g_recv_buf[g_recv_idx++] = byte;
        g_parse_state = RPI_STATE_CRC2;
        break;

    case RPI_STATE_CRC2:
        g_recv_crc |= (uint16_t)((uint16_t)byte << 8);
        g_recv_buf[g_recv_idx++] = byte;

        {
            uint16_t calc_crc = RPI_CRC16_CCITT(&g_recv_buf[3], g_recv_len);
            if (calc_crc == g_recv_crc) {
                delivered = &g_recv_frame;
            } else {
                RTT_LogPrintf(RTT_TERM_T5, "[PI] CRC error: calc=0x%04X recv=0x%04X\r\n",
                              calc_crc, g_recv_crc);
            }
        }
        g_parse_state = RPI_STATE_HUNT_AA;
        break;

    default:
        g_parse_state = RPI_STATE_HUNT_AA;
        break;
    }

    return delivered;
}

uint16_t RPI_Proto_SendFrame(const rpi_proto_frame_t *frame)
{
    uint8_t tx_buf[RPI_PROTO_MAX_LEN];
    uint8_t idx = 0;
    uint8_t len;

    if (frame == NULL) {
        return 0;
    }

    tx_buf[idx++] = RPI_PROTO_SYNC1;
    tx_buf[idx++] = RPI_PROTO_SYNC2;

    len = (uint8_t)(1U + 1U + frame->payload_len);
    tx_buf[idx++] = len;
    tx_buf[idx++] = frame->cmd;
    tx_buf[idx++] = frame->seq;

    if (frame->payload_len > 0U) {
        memcpy(&tx_buf[idx], frame->payload, frame->payload_len);
        idx = (uint8_t)(idx + frame->payload_len);
    }

    {
        uint16_t crc = RPI_CRC16_CCITT(&tx_buf[3], len);
        tx_buf[idx++] = (uint8_t)(crc & 0xFFU);
        tx_buf[idx++] = (uint8_t)((crc >> 8) & 0xFFU);
    }

    size_t sent = USB_CDC_Send(tx_buf, idx, 100);
    if (sent < idx) {
        RTT_LogPrintf(RTT_TERM_T5, "[PI] TX short: %u/%u\r\n", (unsigned)sent, (unsigned)idx);
    }
    return idx;
}

void RPI_Proto_SendACK(uint8_t cmd, uint8_t seq, uint8_t status)
{
    rpi_proto_frame_t ack_frame = {
        .cmd = (uint8_t)(cmd | 0x80U),
        .seq = seq,
        .payload_len = 1U,
    };

    ack_frame.payload[0] = status;
    RPI_Proto_SendFrame(&ack_frame);
}

void RPI_Proto_SendEvent(uint8_t evt_cmd, uint8_t seq, const uint8_t *payload, uint8_t payload_len)
{
    rpi_proto_frame_t evt_frame = {
        .cmd = evt_cmd,
        .seq = seq,
        .payload_len = payload_len,
    };

    if (payload_len > 0U && payload != NULL) {
        memcpy(evt_frame.payload, payload, payload_len);
    }

    RPI_Proto_SendFrame(&evt_frame);
}

uint8_t RPI_Proto_NextSeq(void)
{
    return g_seq_counter++;
}

void RPI_EncodeFloat(uint8_t *buf, float value)
{
    union {
        float f;
        uint32_t u;
    } v;

    v.f = value;
    buf[0] = (uint8_t)(v.u & 0xFFU);
    buf[1] = (uint8_t)((v.u >> 8) & 0xFFU);
    buf[2] = (uint8_t)((v.u >> 16) & 0xFFU);
    buf[3] = (uint8_t)((v.u >> 24) & 0xFFU);
}

float RPI_DecodeFloat(const uint8_t *buf)
{
    union {
        float f;
        uint32_t u;
    } v;

    v.u = (uint32_t)buf[0] | ((uint32_t)buf[1] << 8) | ((uint32_t)buf[2] << 16) |
          ((uint32_t)buf[3] << 24);
    return v.f;
}
