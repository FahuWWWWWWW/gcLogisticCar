#include "bsp_can.h"
#include "stdio.h"
#include "main.h"

uint8_t Can_Tx_buf[8];
uint8_t Can_Rx_buf[8];
extern CAN_HandleTypeDef hcan1;
__IO CAN_t can = {0};
uint8_t m = 0, n = 0, Can_Rx_flag = 0;

/**
 * HAL_CAN_RxFifo0MsgPendingCallback - CAN1_RX0接收中断回调函数
 * @param  hcan: CAN句柄指针
 * @retval None
 */
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
  uint8_t a = 0;

  // 接收一包数据
  if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, (CAN_RxHeaderTypeDef *)(&can.CAN_RxMsg), Can_Rx_buf) == HAL_OK)
  {
    //		n++;
    //		if(Can_Rx_buf[0] == 0x36 && Can_Rx_buf[6] == 0x6B)
    //	    {
    //		    locate_now = ((uint32_t)Can_Rx_buf[2]<<24)+((uint32_t)Can_Rx_buf[3]<<16)
    //						+((uint32_t)Can_Rx_buf[4]<<8)+((uint32_t)Can_Rx_buf[5]);
    //		    Ang_now = locate_now / 65536.00 * 360;
    //		    steps_now = Ang_now * 3200 / 360;
    //		    if(Can_Rx_buf[1] == 0x00) steps_now = steps_now;
    //		    else if(Can_Rx_buf[1] == 0x01) steps_now = -steps_now;
    //		    memset(Can_Rx_buf, 0, sizeof(Can_Rx_buf));
    //			Can_Rx_flag = 1;
    //	    }
  }
  a = Can_Rx_buf[0];
  // 一帧数据接收完成，置位帧标志位
  can.rxFrameFlag = true;
  HAL_CAN_AddTxMessage(&hcan1, (CAN_TxHeaderTypeDef *)(&can.CAN_TxMsg), &a, (uint32_t *)CAN_TX_MAILBOX0);
}

/**
 * can_SendCmd - CAN发送多个字节
 * @param  cmd: 待发送的命令数据指针
 * @param  len: 数据长度
 * @retval None
 */
uint8_t a = 0, b = 0;
void can_SendCmd(__IO uint8_t *cmd, uint8_t len)
{
  __IO uint8_t i = 0, j = 0, k = 0, l = 0, packNum = 0;
  // 除去ID地址和功能码后的数据长度
  j = len - 2;
  uint32_t TxMailboxX = CAN_TX_MAILBOX0;
  can.rxFrameFlag = false;

  // 发送数据
  while (i < j)
  {
    // 数据个数

    k = j - i;

    // 填充缓存
    can.CAN_TxMsg.StdId = 0x00;
    // 修复扩展ID构造，确保所有电机地址都能正确发送命令
    can.CAN_TxMsg.ExtId = ((uint32_t)cmd[0] << 8) | (uint32_t)packNum;
    Can_Tx_buf[0] = cmd[1];
    can.CAN_TxMsg.IDE = CAN_ID_EXT;
    can.CAN_TxMsg.RTR = CAN_RTR_DATA;
    a = 1;
    // 小于8字节命令
    if (k < 8)
    {
      a = 2;
      for (l = 0; l < k; l++, i++)
      {
        Can_Tx_buf[l + 1] = cmd[i + 2];
      }
      can.CAN_TxMsg.DLC = k + 1;
    }
    // 大于8字节命令，分包发送，每包数据最多发送8个字节
    else
    {
      a = 3;
      for (l = 0; l < 7; l++, i++)
      {
        Can_Tx_buf[l + 1] = cmd[i + 2];
      }
      can.CAN_TxMsg.DLC = 8;
    }

    if ((hcan1.Instance->TSR & CAN_TSR_TME0) != RESET)
    {
      // 检查发送邮箱0状态 如果邮箱0空闲就将待发送数据放入FIFO0
      TxMailboxX = CAN_TX_MAILBOX0;
    }
    else if ((hcan1.Instance->TSR & CAN_TSR_TME1) != RESET)
    {
      TxMailboxX = CAN_TX_MAILBOX1;
    }
    else if ((hcan1.Instance->TSR & CAN_TSR_TME2) != RESET)
    {
      TxMailboxX = CAN_TX_MAILBOX2;
    }
    a = 4;

    b++;
    // 发送数据
    a = HAL_CAN_AddTxMessage(&hcan1, (CAN_TxHeaderTypeDef *)(&can.CAN_TxMsg), Can_Tx_buf, (uint32_t *)TxMailboxX);
    //		a = 5;

    // 记录发送的第几包的数据
    ++packNum;

    while (HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) != 3)
    {
      m++;
    }
  }
}