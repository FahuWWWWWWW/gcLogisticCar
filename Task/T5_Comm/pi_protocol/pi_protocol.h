/**
 ******************************************************************************
 * @file    pi_protocol.h
 * @brief   树莓派通讯协议 (USB-CDC) 定义与处理
 *
 * 帧格式：[0xAA][0x55][LEN][CMD][SEQ][PAYLOAD][CRC16]
 * CRC16：CCITT, poly=0x1021, init=0xFFFF
 ******************************************************************************
 */

#ifndef PI_PROTOCOL_H
#define PI_PROTOCOL_H

#include <stdint.h>

/* 帧头 */
#define RPI_PROTO_SYNC1       0xAA
#define RPI_PROTO_SYNC2       0x55
#define RPI_PROTO_MAX_LEN     64
#define RPI_PROTO_TIMEOUT_MS  200
#define RPI_FW_VERSION        0x0001U

/* 系统命令 (0x10–0x1F) */
#define RPI_CMD_SYS_PING        0x10
#define RPI_CMD_SYS_RESET_POSE  0x11
#define RPI_CMD_SYS_GET_STATUS  0x12

/* 运动命令 (0x20–0x2F) */
#define RPI_CMD_MOV_CRUISE_TO   0x20
#define RPI_CMD_MOV_VEL         0x21
#define RPI_CMD_MOV_STOP        0x22
#define RPI_CMD_MOV_ESTOP       0x23
#define RPI_CMD_MOV_SERVO_ERR   0x24

/* 机械臂命令 (0x30–0x3F) */
#define RPI_CMD_ARM_GOTO        0x30
#define RPI_CMD_ARM_GRASP       0x31
#define RPI_CMD_ARM_PLACE       0x32
#define RPI_CMD_ARM_OPEN        0x33
#define RPI_CMD_ARM_CLOSE       0x34

/* 显示命令 (0x40–0x4F) */
#define RPI_CMD_DISP_TASKCODE   0x40
#define RPI_CMD_DISP_STATS      0x41

/* 事件 (0x60–0x7F) */
#define RPI_EVT_POSE            0x60
#define RPI_EVT_ARM_DONE        0x61
#define RPI_EVT_FAULT           0x62
#define RPI_EVT_BATCH_DONE      0x63

/* ACK */
#define RPI_ACK_PING            0x90

typedef struct {
    uint8_t cmd;
    uint8_t seq;
    uint8_t payload[60];
    uint8_t payload_len;
} rpi_proto_frame_t;

typedef enum {
    RPI_STATE_HUNT_AA = 0,
    RPI_STATE_HUNT_55,
    RPI_STATE_LEN,
    RPI_STATE_CMD,
    RPI_STATE_SEQ,
    RPI_STATE_PAYLOAD,
    RPI_STATE_CRC1,
    RPI_STATE_CRC2
} rpi_parse_state_t;

void RPI_Proto_Init(void);
void RPI_Proto_Reset(void);
rpi_proto_frame_t *RPI_Proto_ProcessByte(uint8_t byte);
uint16_t RPI_Proto_SendFrame(const rpi_proto_frame_t *frame);
void RPI_Proto_SendACK(uint8_t cmd, uint8_t seq, uint8_t status);
void RPI_Proto_SendEvent(uint8_t evt_cmd, uint8_t seq, const uint8_t *payload, uint8_t payload_len);
void RPI_Proto_Dispatch(const rpi_proto_frame_t *frame);

uint16_t RPI_CRC16_CCITT(const uint8_t *data, uint8_t len);
void RPI_EncodeFloat(uint8_t *buf, float value);
float RPI_DecodeFloat(const uint8_t *buf);
uint8_t RPI_Proto_NextSeq(void);

#endif /* PI_PROTOCOL_H */
