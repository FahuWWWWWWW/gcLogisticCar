#ifndef WAYPOINT_CONTROLLER_H
#define WAYPOINT_CONTROLLER_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    WP_IDLE          = 0,   /* 无目标 */
    WP_TURN_TO_ANGLE = 1,   /* (unused) */
    WP_CRUISE        = 2,   /* 全向移动至目标点，YawLock 保持目标航向 */
    WP_FINAL_ALIGN   = 3,   /* (unused) */
    WP_HEADING_ALIGN = 4,   /* (unused) */
    WP_DONE          = 5    /* 到达 */
} WaypointPhase_t;

void Waypoint_Init(void);
WaypointPhase_t Waypoint_GetPhase(void);
bool Waypoint_IsReached(void);
bool Waypoint_SetTarget(float x, float y, float theta);
void Waypoint_ClearTarget(void);
bool Waypoint_Update(void);

#endif /* WAYPOINT_CONTROLLER_H */
