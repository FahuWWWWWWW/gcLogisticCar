#include "bsp_gm65.h"
#include "usart.h"
#include "rtt_channel.h"
#include <string.h>
#include <stdio.h>

#define GM65_MAX_RAW_LEN   256

#define GM65_STX           0x03
#define GM65_TYPE_NORMAL   0x00

static uint8_t  g_rx_buf[GM65_MAX_RAW_LEN];
static char     g_scan_text[GM65_MAX_DATA_LEN];
static uint8_t  g_scan_len;
static volatile bool g_data_ready;
static volatile bool g_rx_pending;
static volatile uint16_t g_rx_size;

static GM65_Data_t g_latest;

bool BSP_GM65_Init(void)
{
    memset(g_rx_buf, 0, sizeof(g_rx_buf));
    g_scan_len = 0;
    g_data_ready = false;
    g_rx_pending = false;
    g_rx_size = 0;
    memset(&g_latest, 0, sizeof(g_latest));

    if (HAL_UARTEx_ReceiveToIdle_IT(&huart3, g_rx_buf, sizeof(g_rx_buf)) != HAL_OK)
        return false;

    return true;
}

void BSP_GM65_RxCallback(uint16_t size)
{
    g_rx_size = size;
    g_rx_pending = true;

    HAL_UARTEx_ReceiveToIdle_IT(&huart3, g_rx_buf, sizeof(g_rx_buf));
}

void BSP_GM65_ProcessTask(void)
{
    if (!g_rx_pending)
        return;

    uint16_t len = g_rx_size;
    g_rx_pending = false;

    if (len < 3)
        return;

    uint8_t *p = g_rx_buf;

    if (p[0] != GM65_STX)
        return;

    if (p[1] != GM65_TYPE_NORMAL)
        return;

    uint8_t data_len = p[2];
    if (data_len == 0 || data_len >= GM65_MAX_DATA_LEN)
        return;

    if ((uint16_t)data_len + 3 > len)
        return;

    memcpy(g_scan_text, &p[3], data_len);
    g_scan_text[data_len] = '\0';
    g_scan_len = data_len;

    RTT_LogPrintfEx(RTT_TERM_DEBUG, "[GM65] RAW ");
    for (uint16_t i = 0; i < len && i < 24; i++) {
        RTT_LogPrintfEx(RTT_TERM_DEBUG, "%02x ", p[i]);
    }
    RTT_LogPrintfEx(RTT_TERM_DEBUG, "(len=%u)\n", len);

    memset(&g_latest, 0, sizeof(g_latest));
    memcpy(g_latest.text, g_scan_text, data_len);
    g_latest.len = data_len;
    g_latest.valid = true;

    g_data_ready = true;
}

bool BSP_GM65_IsDataReady(void)
{
    return g_data_ready;
}

bool BSP_GM65_GetResult(GM65_Data_t *data)
{
    if (!g_data_ready || data == NULL)
        return false;

    memcpy(data, &g_latest, sizeof(GM65_Data_t));
    return true;
}

void BSP_GM65_ClearResult(void)
{
    g_data_ready = false;
    g_scan_len = 0;
    memset(g_scan_text, 0, sizeof(g_scan_text));
    memset(&g_latest, 0, sizeof(g_latest));
}

bool BSP_GM65_SendCmd(const uint8_t *cmd, uint8_t len)
{
    if (cmd == NULL || len == 0)
        return false;

    HAL_StatusTypeDef ret = HAL_UART_Transmit(&huart3, (uint8_t *)cmd, len, 100);
    return (ret == HAL_OK);
}

static uint16_t CRC16_IBM(const uint8_t *data, uint16_t len)
{
    uint16_t crc = 0x0000;
    for (uint16_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t j = 0; j < 8; j++) {
            if (crc & 0x0001)
                crc = (crc >> 1) ^ 0xA001;
            else
                crc >>= 1;
        }
    }
    return crc;
}

bool BSP_GM65_WriteZoneBit(uint16_t addr, uint8_t data)
{
    uint8_t cmd[9];
    cmd[0] = 0x7E;
    cmd[1] = 0x00;
    cmd[2] = 0x08;
    cmd[3] = 0x03;
    cmd[4] = (uint8_t)(addr & 0xFF);
    cmd[5] = (uint8_t)((addr >> 8) & 0xFF);
    cmd[6] = data;

    uint16_t crc = CRC16_IBM(&cmd[2], 5);
    cmd[7] = (uint8_t)(crc >> 8);
    cmd[8] = (uint8_t)(crc & 0xFF);

    return BSP_GM65_SendCmd(cmd, sizeof(cmd));
}

bool BSP_GM65_SaveToEEPROM(void)
{
    uint8_t cmd[6];
    cmd[0] = 0x7E;
    cmd[1] = 0x00;
    cmd[2] = 0x09;
    cmd[3] = 0x00;

    uint16_t crc = CRC16_IBM(&cmd[2], 2);
    cmd[4] = (uint8_t)(crc >> 8);
    cmd[5] = (uint8_t)(crc & 0xFF);

    return BSP_GM65_SendCmd(cmd, sizeof(cmd));
}

bool BSP_GM65_SetKeyboardLayout(uint8_t layout)
{
    if (!BSP_GM65_WriteZoneBit(0x0061, layout))
        return false;
    return BSP_GM65_SaveToEEPROM();
}

bool BSP_GM65_ResetToDefaults(void)
{
    if (!BSP_GM65_WriteZoneBit(0x00D9, 0x55))
        return false;
    return BSP_GM65_SaveToEEPROM();
}
