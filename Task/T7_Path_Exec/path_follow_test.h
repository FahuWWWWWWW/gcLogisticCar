#ifndef PATH_FOLLOW_TEST_H
#define PATH_FOLLOW_TEST_H

#include <stdint.h>
#include <stdbool.h>

void T7_PathFollowTest_Start(void);
void T7_PathFollowTest_OnArrived(float x, float y, float theta);

extern volatile int      g_t7_test_step;          /* 1-8=seg, 99=done */
extern volatile uint32_t g_t7_test_arrived_ms;
extern volatile bool     g_t7_test_chassis_enabled;

#endif
