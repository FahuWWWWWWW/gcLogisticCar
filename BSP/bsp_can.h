#ifndef __BSP_CAN_H
#define __BSP_CAN_H

#include <stdbool.h>
#include "bsp_fifo.h"
#include "stm32f4xx.h" // Device header

extern CAN_HandleTypeDef hcan1;
extern uint8_t Can_Rx_buf[8];
extern uint8_t Can_Tx_buf[8];

/**
 * CAN_t - CAN通信结构体定义
 * @note 在调试模式下，CAN通信可能会受到调试器的影响，建议在调试配置中启用DBG_CAN1_STOP位
 *       以确保调试时CAN控制器暂停工作，避免通信干扰
 */
typedef struct
{
  __IO CAN_RxHeaderTypeDef CAN_RxMsg;
  __IO CAN_TxHeaderTypeDef CAN_TxMsg;

  __IO bool rxFrameFlag;
} CAN_t;

/**
 * can_SendCmd - CAN发送多个字节
 * @param  cmd: 待发送的命令数据指针
 * @param  len: 数据长度
 * @retval None
 */
void can_SendCmd(__IO uint8_t *cmd, uint8_t len);

extern __IO CAN_t can;

#endif