/**
 * @file    T2_Encoder_Rx.c
 * @brief   CAN 探测：周期读 0x01 总线电压，统计收发（供 can-smoke）
 */

#include "T2_Encoder_Rx.h"
#include "bsp_can.h"
#include "can.h"
#include "X_V2.h"
#include "rtt_channel.h"
#include "cmsis_os.h"

#define CAN_PROBE_MOTOR_ID  0x01U
#define CAN_PROBE_INTERVAL_MS 1000U
/** 1=每 250ms 发测试帧 0x100，便于 Cangaroo 抓线（联调完改 0） */
#define CAN_WIRE_TEST_BEACON  0
#define CAN_BEACON_INTERVAL_MS 250U

void T2_Encoder_Rx_Task(void *argument)
{
  (void)argument;

  RTT_LOG_T2("[T2] CAN probe 500kbps PD0=RX PD1=TX motor=0x%02X\n", (unsigned)CAN_PROBE_MOTOR_ID);

  osDelay(300);

  if (!BSP_CAN_StartBus())
  {
    RTT_LOG_T2("[T2] CAN StartBus FAILED state=%u ESR=0x%08lX (PD0/PD1 500k GND USB-CAN)\n",
               (unsigned)hcan1.State,
               (unsigned long)hcan1.Instance->ESR);
  }
  else
  {
    RTT_LOG_T2("[T2] CAN bus started\n");
  }

  uint32_t log_tick = 0U;
#if (CAN_WIRE_TEST_BEACON != 0)
  uint32_t beacon_tick = 0U;
  RTT_LOG_T2("[T2] wire beacon ON ext=0x100 every %ums\n", (unsigned)CAN_BEACON_INTERVAL_MS);
#endif

  for (;;)
  {
#if (CAN_WIRE_TEST_BEACON != 0)
    uint32_t now_beacon = osKernelGetTickCount();
    if ((now_beacon - beacon_tick) >= pdMS_TO_TICKS(CAN_BEACON_INTERVAL_MS))
    {
      beacon_tick = now_beacon;
      BSP_CAN_SendWireTestBeacon();
    }
#endif

    if (BSP_CAN_IsBusOff())
    {
      BSP_CAN_RecoverBus();
    }

    X_V2_Read_Sys_Params(CAN_PROBE_MOTOR_ID, S_VBUS);

    if (BSP_CAN_TakeRxFlag())
    {
      BSP_CAN_Stats_t snap;
      BSP_CAN_GetStats(&snap);
      RTT_LOG_T2("[T2] rx id=0x%02X ext=0x%05lX dlc=%u b0=0x%02X\n",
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
      BSP_CAN_RefreshMonitor();
      RTT_LOG_T2("[T2] tx=%lu fail=%lu rx=%lu st=%u boff=%u ESR=0x%08lX\n",
                 (unsigned long)stats.tx_ok,
                 (unsigned long)stats.tx_fail,
                 (unsigned long)stats.rx_frames,
                 (unsigned)hcan1.State,
                 BSP_CAN_IsBusOff() ? 1U : 0U,
                 (unsigned long)hcan1.Instance->ESR);
    }

    osDelay(pdMS_TO_TICKS(CAN_PROBE_INTERVAL_MS));
  }
}
