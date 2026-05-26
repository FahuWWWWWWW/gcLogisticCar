#ifndef __BSP_CAN_H
#define __BSP_CAN_H

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx.h"

extern CAN_HandleTypeDef hcan1;
extern uint8_t Can_Rx_buf[8];
extern uint8_t Can_Tx_buf[8];

typedef struct
{
  __IO CAN_RxHeaderTypeDef CAN_RxMsg;
  __IO CAN_TxHeaderTypeDef CAN_TxMsg;

  __IO bool rxFrameFlag;
} CAN_t;

typedef struct
{
  uint32_t tx_ok;
  uint32_t tx_fail;
  uint32_t rx_frames;
  uint32_t last_ext_id;
  uint8_t last_motor_id;
  uint8_t last_dlc;
  uint8_t last_data0;
} BSP_CAN_Stats_t;

void can_SendCmd(__IO uint8_t *cmd, uint8_t len);

void BSP_CAN_GetStats(BSP_CAN_Stats_t *stats);
void BSP_CAN_ClearRxFlag(void);
bool BSP_CAN_TakeRxFlag(void);

extern __IO CAN_t can;

#endif
