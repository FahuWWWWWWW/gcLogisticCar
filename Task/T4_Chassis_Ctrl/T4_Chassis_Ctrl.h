#ifndef T4_CHASSIS_CTRL_H
#define T4_CHASSIS_CTRL_H

#include "chassis_drive.h"
#include <stdbool.h>

void T4_Chassis_Ctrl_Task(void *argument);

void Chassis_StartForwardWithYawControl(float target_speed, float target_yaw);
void Chassis_StopYawControl(void);
bool Chassis_IsYawControlActive(void);

#endif
