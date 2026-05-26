/**
 * @file    bsp_can.c
 * @brief   CAN 总线驱动层（适配 Emm_V5 步进电机协议）
 * @note    支持扩展 ID 格式，自动分包发送
 * @warning [已优化未验证] 已清理调试代码、添加错误处理，尚未硬件测试
 */

#include "bsp_can.h"
#include "main.h"

/* CAN 收发缓冲区 */
uint8_t Can_Tx_buf[8];
uint8_t Can_Rx_buf[8];

/* CAN 句柄（由 CubeMX 生成）*/
extern CAN_HandleTypeDef hcan1;

/* CAN 通信结构体 */
__IO CAN_t can = {0};

/**
 * @brief  CAN1 RX0 接收中断回调函数
 * @param  hcan: CAN 句柄指针
 * @retval None
 * @note   在 ISR 中调用，只做数据搬运，不做解析
 */
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
  if (hcan->Instance != CAN1)
  {
    return;
  }

  // 接收一帧数据
  if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, (CAN_RxHeaderTypeDef *)(&can.CAN_RxMsg), Can_Rx_buf) == HAL_OK)
  {
    // 置位帧标志位
    can.rxFrameFlag = true;

    // TODO: P1-② 推入 FreeRTOS 队列供 T2_Encoder_Rx 任务处理
    // 提取电机地址: uint8_t motor_id = (can.CAN_RxMsg.ExtId >> 8) & 0xFF;
    // 根据功能码分发:
    //   if (Can_Rx_buf[0] == 0x35) { /* 速度反馈 → xQueueSendFromISR(Queue_EncoderData, ...) */ }
    //   if (Can_Rx_buf[0] == 0x36) { /* 位置反馈 → xQueueSendFromISR(Queue_PositionData, ...) */ }
  }
}

/**
 * @brief  CAN 发送多字节命令（支持自动分包）
 * @param  cmd: 待发送的命令数据指针
 *              cmd[0] = 电机地址
 *              cmd[1] = 功能码
 *              cmd[2~n] = 数据
 * @param  len: 命令总长度（包括地址和功能码）
 * @retval None
 * @note   扩展 ID 格式：[电机地址(8bit)][包序号(8bit)]
 *         数据格式：[功能码][数据...]
 *         自动分包：每包最多 7 字节数据 + 1 字节功能码
 */
void can_SendCmd(__IO uint8_t *cmd, uint8_t len)
{
  if (cmd == NULL || len < 2)
  {
    return; // 参数检查
  }

  uint8_t motor_addr = cmd[0]; // 电机地址
  uint8_t func_code = cmd[1];  // 功能码
  uint8_t data_len = len - 2;  // 数据长度（除去地址和功能码）
  uint8_t pack_num = 0;        // 包序号
  uint8_t data_idx = 0;        // 数据索引

  can.rxFrameFlag = false;

  // 分包发送
  while (data_idx < data_len)
  {
    uint8_t remain_len = data_len - data_idx;
    uint8_t pack_data_len = (remain_len < 7) ? remain_len : 7; // 每包最多 7 字节数据

    // 构造扩展 ID：[电机地址(8bit)][包序号(8bit)]
    can.CAN_TxMsg.StdId = 0x00;
    can.CAN_TxMsg.ExtId = ((uint32_t)motor_addr << 8) | (uint32_t)pack_num;
    can.CAN_TxMsg.IDE = CAN_ID_EXT;
    can.CAN_TxMsg.RTR = CAN_RTR_DATA;
    can.CAN_TxMsg.DLC = pack_data_len + 1; // 数据长度 + 功能码

    // 填充数据：[功能码][数据...]
    Can_Tx_buf[0] = func_code;
    for (uint8_t i = 0; i < pack_data_len; i++)
    {
      Can_Tx_buf[i + 1] = cmd[data_idx + 2]; // cmd[2] 开始是数据
      data_idx++;
    }

    // 选择空闲邮箱
    uint32_t tx_mailbox = CAN_TX_MAILBOX0;
    if ((hcan1.Instance->TSR & CAN_TSR_TME0) != 0)
    {
      tx_mailbox = CAN_TX_MAILBOX0;
    }
    else if ((hcan1.Instance->TSR & CAN_TSR_TME1) != 0)
    {
      tx_mailbox = CAN_TX_MAILBOX1;
    }
    else if ((hcan1.Instance->TSR & CAN_TSR_TME2) != 0)
    {
      tx_mailbox = CAN_TX_MAILBOX2;
    }

    // 发送数据
    if (HAL_CAN_AddTxMessage(&hcan1, (CAN_TxHeaderTypeDef *)(&can.CAN_TxMsg), Can_Tx_buf, &tx_mailbox) != HAL_OK)
    {
      // 发送失败，可以在这里添加错误处理
      break;
    }

    // 等待邮箱空闲（避免覆盖未发送的数据）
    uint32_t timeout = 0;
    while (HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) != 3)
    {
      if (++timeout > 10000)
      {
        break; // 超时退出
      }
    }

    pack_num++;
  }
}