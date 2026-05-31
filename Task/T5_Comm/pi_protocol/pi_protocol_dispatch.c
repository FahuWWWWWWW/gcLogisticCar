/**
 ******************************************************************************
 * @file    pi_protocol_dispatch.c
 * @brief   树莓派协议命令分发（Pi -> STM32）
 ******************************************************************************
 */

#include "pi_protocol.h"
#include "comm_led.h"
#include "chassis_drive.h"
#include "rtt_channel.h"
#include <string.h>

static uint8_t s_chassis_enabled = 0U;

void RPI_Proto_Dispatch(const rpi_proto_frame_t *frame)
{
    if (frame == NULL) {
        return;
    }

    RTT_LogPrintf(RTT_TERM_TASK, "[PI] RX CMD=0x%02X SEQ=%u LEN=%u\r\n",
                  frame->cmd, frame->seq, frame->payload_len);

    CommLed_OnFrameReceived();

    switch (frame->cmd) {
    case RPI_CMD_SYS_PING: {
        rpi_proto_frame_t pong = {
            .cmd = RPI_ACK_PING,
            .seq = frame->seq,
            .payload_len = 2U,
        };
        pong.payload[0] = (uint8_t)(RPI_FW_VERSION & 0xFFU);
        pong.payload[1] = (uint8_t)((RPI_FW_VERSION >> 8) & 0xFFU);
        RPI_Proto_SendFrame(&pong);
        CommLed_OnPingOk();
        break;
    }

    case RPI_CMD_SYS_RESET_POSE:
        if (frame->payload_len >= 12U) {
            float x = RPI_DecodeFloat(&frame->payload[0]);
            float y = RPI_DecodeFloat(&frame->payload[4]);
            float theta = RPI_DecodeFloat(&frame->payload[8]);
            RTT_LogPrintf(RTT_TERM_TASK, "[PI] RESET_POSE X=%.2f Y=%.2f th=%.2f\r\n", x, y, theta);
        }
        RPI_Proto_SendACK(frame->cmd, frame->seq, 0);
        break;

    case RPI_CMD_SYS_GET_STATUS:
        RPI_Proto_SendACK(frame->cmd, frame->seq, 0);
        break;

    case RPI_CMD_MOV_CRUISE_TO:
        if (frame->payload_len >= 16U) {
            RTT_LogPrintf(RTT_TERM_TASK, "[PI] CRUISE X=%.2f Y=%.2f\r\n",
                          RPI_DecodeFloat(&frame->payload[0]),
                          RPI_DecodeFloat(&frame->payload[4]));
        }
        RPI_Proto_SendACK(frame->cmd, frame->seq, 0);
        break;

    case RPI_CMD_MOV_VEL:
        if (frame->payload_len >= 12U) {
            float vx = RPI_DecodeFloat(&frame->payload[0]);
            float vy = RPI_DecodeFloat(&frame->payload[4]);
            float wz = RPI_DecodeFloat(&frame->payload[8]);
            if (s_chassis_enabled == 0U) {
                Chassis_SetEnableAll(true);
                s_chassis_enabled = 1U;
            }
            Chassis_SetVelocity(vx, vy, wz);
            RTT_LogPrintf(RTT_TERM_TASK,
                          "[PI] MOV_VEL vx=%.1f vy=%.1f wz=%.1f (RPM)\r\n",
                          (double)vx, (double)vy, (double)wz);
        }
        RPI_Proto_SendACK(frame->cmd, frame->seq, 0);
        break;

    case RPI_CMD_MOV_STOP:
        Chassis_SetVelocity(0.0f, 0.0f, 0.0f);
        RTT_LogPrintf(RTT_TERM_TASK, "[PI] MOV_STOP\r\n");
        RPI_Proto_SendACK(frame->cmd, frame->seq, 0);
        break;

    case RPI_CMD_MOV_ESTOP:
        Chassis_EStop();
        s_chassis_enabled = 0U;
        RTT_LogPrintf(RTT_TERM_TASK, "[PI] MOV_ESTOP\r\n");
        RPI_Proto_SendACK(frame->cmd, frame->seq, 0);
        break;

    case RPI_CMD_MOV_SERVO_ERR:
        RPI_Proto_SendACK(frame->cmd, frame->seq, 0);
        break;

    case RPI_CMD_ARM_GOTO:
    case RPI_CMD_ARM_GRASP:
    case RPI_CMD_ARM_PLACE:
    case RPI_CMD_ARM_OPEN:
    case RPI_CMD_ARM_CLOSE:
        RPI_Proto_SendACK(frame->cmd, frame->seq, 0);
        break;

    case RPI_CMD_DISP_TASKCODE:
    case RPI_CMD_DISP_STATS:
        RPI_Proto_SendACK(frame->cmd, frame->seq, 0);
        break;

    default:
        RPI_Proto_SendACK(frame->cmd, frame->seq, 0xFFU);
        break;
    }
}
