#ifndef __BSP_GM65_H__
#define __BSP_GM65_H__

#include <stdint.h>
#include <stdbool.h>

#define GM65_MAX_DATA_LEN  128

typedef struct {
    char    text[GM65_MAX_DATA_LEN];
    uint8_t len;
    bool    valid;
    uint32_t timestamp_ms;
} GM65_Data_t;

bool BSP_GM65_Init(void);
void BSP_GM65_RxCallback(uint16_t size);
void BSP_GM65_ProcessTask(void);
bool BSP_GM65_IsDataReady(void);
bool BSP_GM65_GetResult(GM65_Data_t *data);
void BSP_GM65_ClearResult(void);
bool BSP_GM65_SendCmd(const uint8_t *cmd, uint8_t len);
bool BSP_GM65_WriteZoneBit(uint16_t addr, uint8_t data);
bool BSP_GM65_SaveToEEPROM(void);
bool BSP_GM65_SetKeyboardLayout(uint8_t layout);
bool BSP_GM65_ResetToDefaults(void);

#define GM65_LAYOUT_US       0x00
#define GM65_LAYOUT_CZECH    0x01
#define GM65_LAYOUT_FRANCE   0x02
#define GM65_LAYOUT_GERMANY  0x03
#define GM65_LAYOUT_HUNGARY  0x04
#define GM65_LAYOUT_ITALY    0x05
#define GM65_LAYOUT_JAPAN    0x06
#define GM65_LAYOUT_SPAIN    0x07

#endif
