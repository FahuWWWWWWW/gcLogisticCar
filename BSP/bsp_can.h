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

/** 最近一次 CAN 线上帧（T2 RTT 跟踪用） */
typedef struct
{
  uint32_t ext_id;
  uint8_t dlc;
  uint8_t data[8];
} BSP_CAN_WireFrame_t;

/** 最近一次经 can_SendCmd 发送的逻辑命令字节 */
typedef struct
{
  uint8_t len;
  uint8_t bytes[16];
} BSP_CAN_LogicalCmd_t;

bool BSP_CAN_GetLastTxWire(BSP_CAN_WireFrame_t *out);
bool BSP_CAN_GetLastRxWire(BSP_CAN_WireFrame_t *out);
bool BSP_CAN_GetLastLogicalCmd(BSP_CAN_LogicalCmd_t *out);

void can_SendCmd(__IO uint8_t *cmd, uint8_t len);

/** 离开 Init 并开 RX 中断；可重复调用，已启动则直接返回 true */
bool BSP_CAN_StartBus(void);
/** Bus-Off 或发送失败时尝试 Stop→Start 恢复 */
void BSP_CAN_RecoverBus(void);
/** DeInit + MX_CAN1_Init（State=ERROR 或硬件卡 INIT 时） */
void BSP_CAN_FullRestart(void);
bool BSP_CAN_IsBusOff(void);
/** ESR[6:4] Last Error Code（3=Ack 错误常见于无应答） */
uint8_t BSP_CAN_GetLastErrorCode(void);
/** 中止挂起的 TX 邮箱，释放无 ACK 时占满的 mailbox */
void BSP_CAN_AbortPendingTx(void);

void BSP_CAN_GetStats(BSP_CAN_Stats_t *stats);
void BSP_CAN_ClearRxFlag(void);
bool BSP_CAN_TakeRxFlag(void);

/** J-Link / 联调用：周期刷新，供 Mem32 读取 */
typedef struct
{
  uint32_t tx_ok;
  uint32_t tx_fail;
  uint32_t rx_frames;
  uint8_t hal_state;
  uint8_t bus_started;
  uint8_t inak;
  uint8_t bus_off;
  uint32_t msr;
  uint32_t esr;
  uint32_t tsr;
} CAN_BusMonitor_t;

extern volatile CAN_BusMonitor_t g_can_bus_monitor;

void BSP_CAN_RefreshMonitor(void);
/** 发一帧扩展 ID 0x00000100（联调 Cangaroo 用） */
void BSP_CAN_SendWireTestBeacon(void);

extern __IO CAN_t can;

#endif
