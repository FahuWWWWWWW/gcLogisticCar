/**
 * @file    bsp_can.c
 * @brief   CAN 总线驱动层（Emm / ZDT_Lib，500 kbps 扩展帧）
 */

#include "bsp_can.h"
#include "can.h"
#include "main.h"
#include "task_queues.h"
#include "FreeRTOS.h"
#include "queue.h"

uint8_t Can_Tx_buf[8];
uint8_t Can_Rx_buf[8];

extern CAN_HandleTypeDef hcan1;
extern osMessageQueueId_t Queue_EncoderDataHandle;

__IO CAN_t can = {0};

static BSP_CAN_Stats_t g_can_stats;
static uint8_t g_can_bus_started;

static BSP_CAN_WireFrame_t g_last_tx_wire;
static BSP_CAN_WireFrame_t g_last_rx_wire;
static BSP_CAN_LogicalCmd_t g_last_logical_cmd;
static uint8_t g_last_snap_valid;

volatile CAN_BusMonitor_t g_can_bus_monitor;

static void bsp_can_store_wire_tx(void)
{
  g_last_tx_wire.ext_id = can.CAN_TxMsg.ExtId;
  g_last_tx_wire.dlc = (uint8_t)can.CAN_TxMsg.DLC;
  for (uint8_t i = 0U; i < 8U; i++)
  {
    g_last_tx_wire.data[i] = Can_Tx_buf[i];
  }
}

static void bsp_can_store_wire_rx(void)
{
  g_last_rx_wire.ext_id = can.CAN_RxMsg.ExtId;
  g_last_rx_wire.dlc = (uint8_t)can.CAN_RxMsg.DLC;
  for (uint8_t i = 0U; i < 8U; i++)
  {
    g_last_rx_wire.data[i] = Can_Rx_buf[i];
  }
  g_last_snap_valid = 1U;
}

bool BSP_CAN_GetLastTxWire(BSP_CAN_WireFrame_t *out)
{
  if (out == NULL)
  {
    return false;
  }
  *out = g_last_tx_wire;
  return true;
}

bool BSP_CAN_GetLastRxWire(BSP_CAN_WireFrame_t *out)
{
  if (out == NULL || g_last_snap_valid == 0U)
  {
    return false;
  }
  *out = g_last_rx_wire;
  return true;
}

bool BSP_CAN_GetLastLogicalCmd(BSP_CAN_LogicalCmd_t *out)
{
  if (out == NULL || g_last_logical_cmd.len == 0U)
  {
    return false;
  }
  *out = g_last_logical_cmd;
  return true;
}

void BSP_CAN_RefreshMonitor(void)
{
  BSP_CAN_Stats_t snap;
  BSP_CAN_GetStats(&snap);

  g_can_bus_monitor.tx_ok = snap.tx_ok;
  g_can_bus_monitor.tx_fail = snap.tx_fail;
  g_can_bus_monitor.rx_frames = snap.rx_frames;
  g_can_bus_monitor.hal_state = (uint8_t)hcan1.State;
  g_can_bus_monitor.bus_started = g_can_bus_started;
  g_can_bus_monitor.inak = ((hcan1.Instance->MSR & CAN_MSR_INAK) != 0U) ? 1U : 0U;
  g_can_bus_monitor.bus_off = BSP_CAN_IsBusOff() ? 1U : 0U;
  g_can_bus_monitor.msr = hcan1.Instance->MSR;
  g_can_bus_monitor.esr = hcan1.Instance->ESR;
  g_can_bus_monitor.tsr = hcan1.Instance->TSR;
}

bool BSP_CAN_IsBusOff(void)
{
  return ((hcan1.Instance->ESR & CAN_ESR_BOFF) != 0U);
}

/** ESR[6:4] Last Error Code：0=无 1=Stuff 2=Form 3=Ack 4=Bit1 5=Bit0 6=CRC */
uint8_t BSP_CAN_GetLastErrorCode(void)
{
  return (uint8_t)((hcan1.Instance->ESR >> CAN_ESR_LEC_Pos) & 0x7U);
}

/** 释放被 AutoRetransmission 占住的 TX 邮箱（无总线 ACK 时常见 LEC=3） */
void BSP_CAN_AbortPendingTx(void)
{
  uint32_t pending = 0U;

  if (HAL_CAN_IsTxMessagePending(&hcan1, CAN_TX_MAILBOX0) != 0U)
  {
    pending |= CAN_TX_MAILBOX0;
  }
  if (HAL_CAN_IsTxMessagePending(&hcan1, CAN_TX_MAILBOX1) != 0U)
  {
    pending |= CAN_TX_MAILBOX1;
  }
  if (HAL_CAN_IsTxMessagePending(&hcan1, CAN_TX_MAILBOX2) != 0U)
  {
    pending |= CAN_TX_MAILBOX2;
  }
  if (pending != 0U)
  {
    (void)HAL_CAN_AbortTxRequest(&hcan1, pending);
  }
}

static bool bsp_can_mailboxes_all_busy(void)
{
  return ((hcan1.Instance->TSR & (CAN_TSR_TME0 | CAN_TSR_TME1 | CAN_TSR_TME2)) ==
          0U);
}

static void bsp_can_force_leave_init(void)
{
  if ((hcan1.Instance->MSR & CAN_MSR_INAK) != 0U)
  {
    CLEAR_BIT(hcan1.Instance->MCR, CAN_MCR_INRQ);
    uint32_t t0 = HAL_GetTick();
    while ((hcan1.Instance->MSR & CAN_MSR_INAK) != 0U)
    {
      if ((HAL_GetTick() - t0) > 100U)
      {
        break;
      }
    }
  }
}

void BSP_CAN_FullRestart(void)
{
  g_can_bus_started = 0U;
  (void)HAL_CAN_DeInit(&hcan1);
  MX_CAN1_Init();
}

void BSP_CAN_RecoverBus(void)
{
  if (BSP_CAN_IsBusOff() || (hcan1.State == HAL_CAN_STATE_ERROR))
  {
    BSP_CAN_FullRestart();
    (void)BSP_CAN_StartBus();
    return;
  }

  if (!g_can_bus_started)
  {
    (void)BSP_CAN_StartBus();
    return;
  }

  /* 先中止挂起发送，避免无 ACK 时邮箱占满导致 tx_fail 飙升 */
  BSP_CAN_AbortPendingTx();

  if (bsp_can_mailboxes_all_busy())
  {
    BSP_CAN_AbortPendingTx();
  }

  if (!bsp_can_mailboxes_all_busy())
  {
    (void)HAL_CAN_ActivateNotification(&hcan1, CAN_IT_RX_FIFO0_MSG_PENDING);
    return;
  }

  bsp_can_force_leave_init();
  (void)HAL_CAN_Stop(&hcan1);
  hcan1.State = HAL_CAN_STATE_READY;
  (void)HAL_CAN_Start(&hcan1);
  (void)HAL_CAN_ActivateNotification(&hcan1, CAN_IT_RX_FIFO0_MSG_PENDING);
  g_can_bus_started = 1U;
}

bool BSP_CAN_StartBus(void)
{
  if ((hcan1.State == HAL_CAN_STATE_LISTENING) && ((hcan1.Instance->MSR & CAN_MSR_INAK) == 0U))
  {
    /* 幂等激活 RX FIFO0 通知：Stop→Start 路径下避免丢中断 */
    (void)HAL_CAN_ActivateNotification(&hcan1, CAN_IT_RX_FIFO0_MSG_PENDING);
    g_can_bus_started = 1U;
    return true;
  }

  if (hcan1.State == HAL_CAN_STATE_READY)
  {
    if (HAL_CAN_Start(&hcan1) == HAL_OK)
    {
      (void)HAL_CAN_ActivateNotification(&hcan1, CAN_IT_RX_FIFO0_MSG_PENDING);
      g_can_bus_started = 1U;
      return true;
    }
  }

  if (hcan1.State == HAL_CAN_STATE_ERROR)
  {
    BSP_CAN_FullRestart();
    if ((hcan1.State == HAL_CAN_STATE_LISTENING) && ((hcan1.Instance->MSR & CAN_MSR_INAK) == 0U))
    {
      g_can_bus_started = 1U;
      return true;
    }
  }

  return false;
}

void BSP_CAN_SendWireTestBeacon(void)
{
  if (!g_can_bus_started)
  {
    (void)BSP_CAN_StartBus();
  }

  if (BSP_CAN_IsBusOff())
  {
    BSP_CAN_RecoverBus();
  }

  CAN_TxHeaderTypeDef hdr = {0};
  uint8_t data[8] = {0x24U, 0x00U, 0U, 0U, 0U, 0U, 0U, 0U};
  uint32_t mailbox;

  hdr.ExtId = 0x00000100U;
  hdr.IDE = CAN_ID_EXT;
  hdr.RTR = CAN_RTR_DATA;
  hdr.DLC = 2U;

  if (HAL_CAN_AddTxMessage(&hcan1, &hdr, data, &mailbox) == HAL_OK)
  {
    g_can_stats.tx_ok++;
  }
  else
  {
    g_can_stats.tx_fail++;
    BSP_CAN_RecoverBus();
  }
}

static uint32_t bsp_can_pick_tx_mailbox(void)
{
  if ((hcan1.Instance->TSR & CAN_TSR_TME0) != 0U)
  {
    return CAN_TX_MAILBOX0;
  }
  if ((hcan1.Instance->TSR & CAN_TSR_TME1) != 0U)
  {
    return CAN_TX_MAILBOX1;
  }
  if ((hcan1.Instance->TSR & CAN_TSR_TME2) != 0U)
  {
    return CAN_TX_MAILBOX2;
  }
  return 0xFFFFFFFFU;
}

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

  /* 一次中断可能积压多帧；只读最后一帧会丢 0x02/0x04 的 S_VEL 回包 */
  while (HAL_CAN_GetRxFifoFillLevel(hcan, CAN_RX_FIFO0) > 0U)
  {
    if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, (CAN_RxHeaderTypeDef *)(&can.CAN_RxMsg), Can_Rx_buf) != HAL_OK)
    {
      break;
    }

    g_can_stats.rx_frames++;
    g_can_stats.last_ext_id = can.CAN_RxMsg.ExtId;
    g_can_stats.last_motor_id = (uint8_t)((can.CAN_RxMsg.ExtId >> 8) & 0xFFU);
    g_can_stats.last_dlc = can.CAN_RxMsg.DLC;
    g_can_stats.last_data0 = Can_Rx_buf[0];
    bsp_can_store_wire_rx();
    can.rxFrameFlag = true;

    if ((Can_Rx_buf[0] == 0x35U) && (can.CAN_RxMsg.DLC >= 4U))
    {
      uint8_t motor_id = (uint8_t)((can.CAN_RxMsg.ExtId >> 8) & 0xFFU);
      if ((motor_id >= 0x01U) && (motor_id <= 0x04U) && (Queue_EncoderDataHandle != NULL))
      {
        EncoderData_t enc = {
            .motor_id = motor_id,
            .direction = Can_Rx_buf[1],
            .velocity_rpm = (uint16_t)(((uint16_t)Can_Rx_buf[2] << 8) | Can_Rx_buf[3]),
            .timestamp_ms = HAL_GetTick(),
        };
        BaseType_t woken = pdFALSE;
        (void)xQueueSendFromISR((QueueHandle_t)Queue_EncoderDataHandle, &enc, &woken);
        portYIELD_FROM_ISR(woken);
      }
    }
  }
}

void can_SendCmd(__IO uint8_t *cmd, uint8_t len)
{
  if (cmd == NULL || len < 2U)
  {
    return;
  }

  if (!g_can_bus_started)
  {
    (void)BSP_CAN_StartBus();
  }

  if (BSP_CAN_IsBusOff())
  {
    BSP_CAN_RecoverBus();
  }
  else if (bsp_can_mailboxes_all_busy())
  {
    BSP_CAN_AbortPendingTx();
  }

  uint8_t motor_addr = cmd[0];
  uint8_t func_code = cmd[1];
  uint8_t data_len = (uint8_t)(len - 2U);
  uint8_t pack_num = 0U;
  uint8_t data_idx = 0U;

  can.rxFrameFlag = false;

  g_last_logical_cmd.len = (len <= sizeof(g_last_logical_cmd.bytes)) ? len : sizeof(g_last_logical_cmd.bytes);
  for (uint8_t k = 0U; k < g_last_logical_cmd.len; k++)
  {
    g_last_logical_cmd.bytes[k] = cmd[k];
  }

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

    uint32_t tx_mailbox = bsp_can_pick_tx_mailbox();
    if (tx_mailbox == 0xFFFFFFFFU)
    {
      BSP_CAN_AbortPendingTx();
      tx_mailbox = bsp_can_pick_tx_mailbox();
      if (tx_mailbox == 0xFFFFFFFFU)
      {
        g_can_stats.tx_fail++;
        break;
      }
    }

    if (HAL_CAN_AddTxMessage(&hcan1, (CAN_TxHeaderTypeDef *)(&can.CAN_TxMsg), Can_Tx_buf, &tx_mailbox) != HAL_OK)
    {
      BSP_CAN_AbortPendingTx();
      if (HAL_CAN_AddTxMessage(&hcan1, (CAN_TxHeaderTypeDef *)(&can.CAN_TxMsg), Can_Tx_buf, &tx_mailbox) != HAL_OK)
      {
        g_can_stats.tx_fail++;
        break;
      }
    }

    g_can_stats.tx_ok++;
    bsp_can_store_wire_tx();

    /* 等待本邮箱发送完成；超时则 Abort，防止 AutoRetransmission 永久占坑 */
    uint32_t timeout = 0U;
    while (HAL_CAN_IsTxMessagePending(&hcan1, tx_mailbox) != 0U)
    {
      if (++timeout > 200000U)
      {
        (void)HAL_CAN_AbortTxRequest(&hcan1, tx_mailbox);
        break;
      }
    }

    pack_num++;
  }
}
