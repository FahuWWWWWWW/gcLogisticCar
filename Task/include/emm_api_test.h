/**
 * @file    emm_api_test.h
 * @brief   Emm 固件 API 联调（Response=Both）：T2 读参 / T4 控制，RTT 记录
 */

#ifndef EMM_API_TEST_H
#define EMM_API_TEST_H

#include <stdbool.h>
#include <stdint.h>

#ifndef T2_EMM_API_TEST_ON_BOOT
/** 1=上电跑完整 API 矩阵（workflow can-emm-api）；日常 0 */
#define T2_EMM_API_TEST_ON_BOOT 0
#endif

#ifndef T2_C1_DIAG_ENABLE
/** 1=上电跑 C1 诊断（读配置参+速度命令对比），定位 ODOM_TRACK_SCALE 根因 */
#define T2_C1_DIAG_ENABLE 0
#endif

#define EMM_API_TEST_MOTOR_ID 0x01U

typedef struct
{
  uint32_t pass_mask;
  uint32_t fail_mask;
  uint16_t last_vbus_mv;
  uint16_t last_vel_rpm;
  float last_pos_deg;
  uint8_t last_flag;
  uint8_t last_oflag;
} EmmApiTest_Report_t;

/** T2 读参套件完成后置 1，T4 控制套件等待此标志 */
extern volatile uint8_t g_emm_api_t2_read_done;
extern volatile uint8_t g_emm_api_t4_ctrl_done;
extern EmmApiTest_Report_t g_emm_api_report;

void EmmApiTest_T2_RunReadSuite(uint8_t motor_id);
void EmmApiTest_T4_RunControlSuite(uint8_t motor_id);
void C1_Diag_ProbeMotor(uint8_t motor_id);

#endif /* EMM_API_TEST_H */
