#ifndef HMI_PROTOCOL_H
#define HMI_PROTOCOL_H

#include <stdint.h>
#include <stddef.h>

#define HMI_RX_BUF_SIZE    32
#define HMI_EVENT_QUEUE    4

#define HMI_CMD_TXT  0x10
#define HMI_CMD_NUM  0x11
#define HMI_CMD_VIS  0x12
#define HMI_CMD_PIC  0x13
#define HMI_CMD_BL   0x50

#define HMI_RAW_START  0x01
#define HMI_RAW_DONE   0xAA

typedef struct {
    uint8_t page;
    uint8_t ctrl;
    uint8_t event;
} HMI_Event_t;

void HMI_Proto_Init(void);
void HMI_Proto_FeedByte(uint8_t byte);
int  HMI_Proto_GetRaw(uint8_t *buf, size_t *len);
int  HMI_Proto_GetEvent(HMI_Event_t *ev);
int  HMI_Proto_GetRawCode(uint8_t code);

void HMI_SendText(uint8_t page, uint8_t ctrl, const char *text);
void HMI_SendNum(uint8_t page, uint8_t ctrl, int32_t val);
void HMI_SendVisible(uint8_t page, uint8_t ctrl, uint8_t visible);
void HMI_SendCmd(const char *cmd);

#endif
