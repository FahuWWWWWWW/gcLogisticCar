#ifndef T5_COMM_H
#define T5_COMM_H

void T5_Comm_PlatformInit(void);
void T5_Comm_Task(void *argument);

void T5_Comm_USB_TxTask(void *pvParameters);
void T5_Comm_USB_RxTask(void *pvParameters);

#endif
