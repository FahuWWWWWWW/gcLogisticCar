/**
 * @file    bsp_zdt_motor.h
 * @brief   ZDT 闭环电机库选择（默认 Emm 固件，支持 S_CPOS 实时位置）
 */

#ifndef BSP_ZDT_MOTOR_H
#define BSP_ZDT_MOTOR_H

/** 1=Emm 固件（推荐，可读实时位置）；0=X 固件 */
#ifndef BSP_ZDT_USE_EMM
#define BSP_ZDT_USE_EMM 1
#endif

#if (BSP_ZDT_USE_EMM != 0)
#include "bsp_Emm_Lib.h"
#else
#include "bsp_X_Lib.h"
#endif

#endif
