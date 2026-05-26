/**
 * @file    bsp_can.c
 * @brief   CAN 总线驱动层（Emm_V5 / X_V2，500 kbps 扩展帧）
 */

#include "bsp_can.h"
#include "main.h"

uint8_t Can_Tx_buf[8];
uint8_t Can_Rx_buf[8];

extern CAN_HandleTypeDef hcan1;

__IO CAN_t can = {0};

static BSP_CAN_Stats_t g_can_stats;

void BSP_CAN_GetStats(BSP_CAN_Stats_t *stats)
{
  if (stats == NULL)
  {
    return;
  }
  *stats = g_can_stats;
}

void BSP_CAN_ClearRxFlag(void)
{
  can.rxFrameFlag = false;
}

bool BSP_CAN_TakeRxFlag(void)
{
  if (!can.rxFrameFlag)
  {
    return false;
  }
  can.rxFrameFlag = false;
  return true;
}

void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
  if (hcan->Instance != CAN1)
  {
    return;
  }

  if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, (CAN_RxHeaderTypeDef *)(&can.CAN_RxMsg), Can_Rx_buf) == HAL_OK)
  {
    g_can_stats.rx_frames++;
    g_can_stats.last_ext_id = can.CAN_RxMsg.ExtId;
    g_can_stats.last_motor_id = (uint8_t)((can.CAN_RxMsg.ExtId >> 8) & 0xFFU);
    g_can_stats.last_dlc = can.CAN_RxMsg.DLC;
    g_can_stats.last_data0 = Can_Rx_buf[0];
    can.rxFrameFlag = true;
  }
}

void can_SendCmd(__IO uint8_t *cmd, uint8_t len)
{
  if (cmd == NULL || len < 2U)
  {
    return;
  }

  uint8_t motor_addr = cmd[0];
  uint8_t func_code = cmd[1];
  uint8_t data_len = (uint8_t)(len - 2U);
  uint8_t pack_num = 0U;
  uint8_t data_idx = 0U;

  can.rxFrameFlag = false;

  while (data_idx < data_len)
  {
    uint8_t remain_len = (uint8_t)(data_len - data_idx);
    uint8_t pack_data_len = (remain_len < 7U) ? remain_len : 7U;

    can.CAN_TxMsg.StdId = 0x00U;
    can.CAN_TxMsg.ExtId = ((uint32_t)motor_addr << 8) | (uint32_t)pack_num;
    can.CAN_TxMsg.IDE = CAN_ID_EXT;
    can.CAN_TxMsg.RTR = CAN_RTR_DATA;
    can.CAN_TxMsg.DLC = (uint32_t)(pack_data_len + 1U);

    Can_Tx_buf[0] = func_code;
    for (uint8_t i = 0U; i < pack_data_len; i++)
    {
      Can_Tx_buf[i + 1U] = cmd[data_idx + 2U];
      data_idx++;
    }

    uint32_t tx_mailbox = CAN_TX_MAILBOX0;
    if ((hcan1.Instance->TSR & CAN_TSR_TME0) != 0U)
    {
      tx_mailbox = CAN_TX_MAILBOX0;
    }
    else if ((hcan1.Instance->TSR & CAN_TSR_TME1) != 0U)
    {
      tx_mailbox = CAN_TX_MAILBOX1;
    }
    else if ((hcan1.Instance->TSR & CAN_TSR_TME2) != 0U)
    {
      tx_mailbox = CAN_TX_MAILBOX2;
    }

    if (HAL_CAN_AddTxMessage(&hcan1, (CAN_TxHeaderTypeDef *)(&can.CAN_TxMsg), Can_Tx_buf, &tx_mailbox) != HAL_OK)
    {
      g_can_stats.tx_fail++;
      break;
    }

    g_can_stats.tx_ok++;

    uint32_t timeout = 0U;
    while (HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) != 3U)
    {
      if (++timeout > 10000U)
      {
        break;
      }
    }

    pack_num++;
  }
}
