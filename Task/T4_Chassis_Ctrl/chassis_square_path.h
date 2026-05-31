#ifndef CHASSIS_SQUARE_PATH_H
#define CHASSIS_SQUARE_PATH_H

/** 上电执行一次：四边前进 + 陀螺仪闭环 90° 转角，总时长约 T4_SQUARE_TOTAL_MS */
void Chassis_SquarePath_Run(void);

#endif
