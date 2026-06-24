#ifndef T7_PATH_EXEC_H
#define T7_PATH_EXEC_H

#include <stdint.h>
#include <stdbool.h>

void T7_Path_Exec_Task(void *argument);

bool T7_SetTargetPose(float x, float y, float theta, uint8_t seq);
void T7_ClearTarget(void);

#endif
