#include "T10_GM65_Scan.h"
#include "bsp_gm65.h"
#include "qr_queue.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include <string.h>

void T10_GM65_Scan_Task(void *argument)
{
    (void)argument;
    char last_text[GM65_MAX_DATA_LEN] = "";

    BSP_GM65_Init();

    RTT_LOG_T10("[T10] GM65 scanner task started\n");

    for (;;)
    {
        BSP_GM65_ProcessTask();

        if (BSP_GM65_IsDataReady())
        {
            GM65_Data_t data;
            if (BSP_GM65_GetResult(&data))
            {
                data.text[data.len] = '\0';
                if (strcmp(data.text, last_text) != 0)
                {
                    RTT_LOG_T10("[T10] Scan result: %s (len=%u)\n", data.text, data.len);
                    strcpy(last_text, data.text);
                    QR_Queue_Send(data.text, data.len);
                }
            }
            BSP_GM65_ClearResult();
        }

        osDelay(50);
    }
}
