/**
 * @file    T2_Encoder_Rx.c
 * @brief   CAN 探测：周期读 0x01 总线电压，统计收发（供 can-smoke）
 */

#include "T2_Encoder_Rx.h"
#include "bsp_can.h"
#include "X_V2.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

#define CAN_PROBE_MOTOR_ID  0x01U
#define CAN_PROBE_INTERVAL_MS 1000U

void T2_Encoder_Rx_Task(void *argument)
{
  (void)argument;

  RTT_LogPrintf(RTT_TERM_TASK,
                "[T2] CAN probe started 500kbps PD0=RX PD1=TX motor=0x%02X\n",
                (unsigned)CAN_PROBE_MOTOR_ID);

  osDelay(300);

  uint32_t log_tick = 0U;

  for (;;)
  {
    X_V2_Read_Sys_Params(CAN_PROBE_MOTOR_ID, S_VBUS);

    if (BSP_CAN_TakeRxFlag())
    {
      BSP_CAN_Stats_t snap;
      BSP_CAN_GetStats(&snap);
      RTT_LogPrintf(RTT_TERM_TASK,
                    "[CAN] rx id=0x%02X ext=0x%05lX dlc=%u b0=0x%02X\n",
                    (unsigned)snap.last_motor_id,
                    (unsigned long)(snap.last_ext_id & 0x1FFFFFU),
                    (unsigned)snap.last_dlc,
                    (unsigned)snap.last_data0);
    }

    uint32_t now = osKernelGetTickCount();
    if ((now - log_tick) >= pdMS_TO_TICKS(500))
    {
      log_tick = now;
      BSP_CAN_Stats_t stats;
      BSP_CAN_GetStats(&stats);
      RTT_LogPrintf(RTT_TERM_TASK,
                    "[CAN] tx=%lu fail=%lu rx=%lu last_ext=0x%05lX\n",
                    (unsigned long)stats.tx_ok,
                    (unsigned long)stats.tx_fail,
                    (unsigned long)stats.rx_frames,
                    (unsigned long)(stats.last_ext_id & 0x1FFFFFU));
    }

    osDelay(pdMS_TO_TICKS(CAN_PROBE_INTERVAL_MS));
  }
}
