/**
 * @file    bsp_Emm_Lib.h
 * @brief   ZDT Emm 固件 CAN 协议（移植自官方 Emm_V5 例程）
 * @note    发送经 BSP/bsp_can.c 的 can_SendCmd()；本工程默认固件，支持 S_CPOS 实时位置
 */

#ifndef BSP_EMM_LIB_H
#define BSP_EMM_LIB_H

#include <stdbool.h>
#include <stdint.h>

#ifndef __IO
#define __IO volatile
#endif

extern void can_SendCmd(__IO uint8_t *cmd, uint8_t len);

/**********************************************************
***	Emm_V5.0 步进闭环控制例程
***	编写作者：ZHANGDATOU
***	技术支持：张大头闭环伺服
***	淘宝店铺：https://zhangdatou.taobao.com
***	CSDN博客：https://blog.csdn.net/zhangdatou666
***	qq交流群：262438510
**********************************************************/

#define ABS(x) ((x) > 0 ? (x) : -(x))

typedef enum
{
  S_VBUS = 5,   /* 读取总线电压 */
  S_CBUS = 6,   /* 读取总线电流 */
  S_CPHA = 7,   /* 读取相电流 */
  S_ENCO = 8,   /* 读取编码器原始值 */
  S_CLKC = 9,   /* 读取实时脉冲数 */
  S_ENCL = 10,  /* 读取经过线性化校准后的编码器值 */
  S_CLKI = 11,  /* 读取输入脉冲数 */
  S_TPOS = 12,  /* 读取电机目标位置 */
  S_SPOS = 13,  /* 读取电机实时设定的目标位置 */
  S_VEL = 14,   /* 读取电机实时转速 */
  S_CPOS = 15,  /* 读取电机实时位置 */
  S_PERR = 16,  /* 读取电机位置误差 */
  S_VBAT = 17,  /* 读取多圈编码器电池电压（Y42） */
  S_TEMP = 18,  /* 读取电机实时温度（Y42） */
  S_FLAG = 19,  /* 读取电机状态标志位 */
  S_OFLAG = 20, /* 读取回零状态标志位 */
  S_OAF = 21,   /* 读取电机状态标志位 + 回零状态标志位（Y42） */
  S_PIN = 22,   /* 读取引脚状态（Y42） */
} SysParams_t;

#define MMCL_LEN 512
extern __IO uint16_t MMCL_count, MMCL_cmd[MMCL_LEN];

/**
 * @brief 后缀带有（Y42）为 Y42 新增命令，X42 不能用，其他通用
 */

/**********************************************************
 * 触发动作命令
 **********************************************************/
void Emm_V5_Trig_Encoder_Cal(uint8_t addr);       /* 触发编码器校准 */
void Emm_V5_Reset_Motor(uint8_t addr);          /* 重启电机（Y42） */
void Emm_V5_Reset_CurPos_To_Zero(uint8_t addr);  /* 将当前位置清零 */
void Emm_V5_Reset_Clog_Pro(uint8_t addr);       /* 解除堵转保护 */
void Emm_V5_Restore_Motor(uint8_t addr);        /* 恢复出厂设置 */

/**********************************************************
 * 运动控制命令
 **********************************************************/
void Emm_V5_Multi_Motor_Cmd(uint8_t addr); /* 多电机命令（Y42） */
void Emm_V5_En_Control(uint8_t addr, bool state, bool snF); /* 电机使能控制 */
void Emm_V5_Vel_Control(uint8_t addr, uint8_t dir, uint16_t vel, uint8_t acc, bool snF); /* 速度模式 */
void Emm_V5_Pos_Control(uint8_t addr, uint8_t dir, uint16_t vel, uint8_t acc, uint32_t clk, bool raF,
                        bool snF); /* 位置模式 */
void Emm_V5_Stop_Now(uint8_t addr, bool snF); /* 让电机立即停止运动 */
void Emm_V5_Synchronous_motion(uint8_t addr);   /* 触发多机同步开始运动 */

/**********************************************************
 * 原点回零命令
 **********************************************************/
void Emm_V5_Origin_Set_O(uint8_t addr, bool svF); /* 设置单圈回零的零点位置 */
void Emm_V5_Origin_Trigger_Return(uint8_t addr, uint8_t o_mode, bool snF); /* 触发回零 */
void Emm_V5_Origin_Interrupt(uint8_t addr); /* 强制中断并退出回零 */
void Emm_V5_Origin_Read_Params(uint8_t addr); /* 读取回零参数 */
void Emm_V5_Origin_Modify_Params(uint8_t addr, bool svF, uint8_t o_mode, uint8_t o_dir, uint16_t o_vel,
                                 uint32_t o_tm, uint16_t sl_vel, uint16_t sl_ma, uint16_t sl_ms, bool potF); /* 修改回零参数 */

/**********************************************************
 * 读取系统参数命令
 **********************************************************/
void Emm_V5_Auto_Return_Sys_Params_Timed(uint8_t addr, SysParams_t s, uint16_t time_ms); /* 定时返回（Y42） */
void Emm_V5_Read_Sys_Params(uint8_t addr, SysParams_t s); /* 读取系统参数 */

/**********************************************************
 * 读写驱动参数命令
 **********************************************************/
void Emm_V5_Modify_Motor_ID(uint8_t addr, bool svF, uint8_t id); /* 修改电机 ID */
void Emm_V5_Modify_MicroStep(uint8_t addr, bool svF, uint8_t mstep); /* 修改细分值 */
void Emm_V5_Modify_PDFlag(uint8_t addr, bool pdf); /* 修改掉电标志 */
void Emm_V5_Read_Opt_Param_Sta(uint8_t addr); /* 读取选项参数状态（Y42） */
void Emm_V5_Modify_Motor_Type(uint8_t addr, bool svF, bool mottype); /* 修改电机类型（Y42） */
void Emm_V5_Modify_Firmware_Type(uint8_t addr, bool svF, bool fwtype); /* 修改固件类型（Y42） */
void Emm_V5_Modify_Ctrl_Mode(uint8_t addr, bool svF, bool ctrl_mode); /* 开环/闭环（Y42） */
void Emm_V5_Modify_Motor_Dir(uint8_t addr, bool svF, bool dir); /* 修改电机正方向（Y42） */
void Emm_V5_Modify_Lock_Btn(uint8_t addr, bool svF, bool lockbtn); /* 锁定按键（Y42） */
void Emm_V5_Modify_S_Vel(uint8_t addr, bool svF, bool s_vel); /* 速度是否缩小 10 倍（Y42） */
void Emm_V5_Modify_OM_ma(uint8_t addr, bool svF, uint16_t om_ma); /* 开环工作电流 */
void Emm_V5_Modify_FOC_mA(uint8_t addr, bool svF, uint16_t foc_mA); /* 闭环最大电流 */
void Emm_V5_Read_PID_Params(uint8_t addr); /* 读取 PID 参数 */
void Emm_V5_Modify_PID_Params(uint8_t addr, bool svF, uint32_t kp, uint32_t ki, uint32_t kd); /* 修改 PID */
void Emm_V5_Read_DMX512_Params(uint8_t addr); /* 读取 DMX512 参数（Y42） */
void Emm_V5_Modify_DMX512_Params(uint8_t addr, bool svF, uint16_t tch, uint8_t nch, uint8_t mode, uint16_t vel,
                                   uint16_t acc, uint16_t vel_step, uint32_t pos_step); /* 修改 DMX512（Y42） */
void Emm_V5_Read_Pos_Window(uint8_t addr); /* 读取位置到达窗口（Y42） */
void Emm_V5_Modify_Pos_Window(uint8_t addr, bool svF, uint16_t prw); /* 修改位置到达窗口（Y42） */
void Emm_V5_Read_Otocp(uint8_t addr); /* 读取过热过流阈值（Y42） */
void Emm_V5_Modify_Otocp(uint8_t addr, bool svF, uint16_t otp, uint16_t ocp, uint16_t time_ms); /* 修改过热过流（Y42） */
void Emm_V5_Read_Heart_Protect(uint8_t addr); /* 读取心跳保护时间（Y42） */
void Emm_V5_Modify_Heart_Protect(uint8_t addr, bool svF, uint32_t hp); /* 修改心跳保护（Y42） */
void Emm_V5_Read_Integral_Limit(uint8_t addr); /* 读取积分限幅/刚性系数（Y42） */
void Emm_V5_Modify_Integral_Limit(uint8_t addr, bool svF, uint32_t il); /* 修改积分限幅/刚性（Y42） */

/**********************************************************
 * 读取所有驱动参数命令
 **********************************************************/
void Emm_V5_Read_System_State_Params(uint8_t addr); /* 读取系统状态参数 */
void Emm_V5_Read_Motor_Conf_Params(uint8_t addr);   /* 读取驱动配置参数 */

/**
 * @brief 以下函数将命令加载到 MMCL 缓冲，由 Emm_V5_Multi_Motor_Cmd() 一次性发出（Y42）
 */

/**********************************************************
 * 触发动作命令 — 加载到多电机指令
 **********************************************************/
void Emm_V5_MMCL_Trig_Encoder_Cal(uint8_t addr);
void Emm_V5_MMCL_Reset_Motor(uint8_t addr);
void Emm_V5_MMCL_Reset_CurPos_To_Zero(uint8_t addr);
void Emm_V5_MMCL_Reset_Clog_Pro(uint8_t addr);
void Emm_V5_MMCL_Restore_Motor(uint8_t addr);

/**********************************************************
 * 运动控制命令 — 加载到多电机指令
 **********************************************************/
void Emm_V5_MMCL_En_Control(uint8_t addr, bool state, bool snF);
void Emm_V5_MMCL_Vel_Control(uint8_t addr, uint8_t dir, uint16_t vel, uint8_t acc, bool snF);
void Emm_V5_MMCL_Pos_Control(uint8_t addr, uint8_t dir, uint16_t vel, uint8_t acc, uint32_t clk, bool raF,
                             bool snF);
void Emm_V5_MMCL_Stop_Now(uint8_t addr, bool snF);
void Emm_V5_MMCL_Synchronous_motion(uint8_t addr);

/**********************************************************
 * 原点回零命令 — 加载到多电机指令
 **********************************************************/
void Emm_V5_MMCL_Origin_Set_O(uint8_t addr, bool svF);
void Emm_V5_MMCL_Origin_Trigger_Return(uint8_t addr, uint8_t o_mode, bool snF);
void Emm_V5_MMCL_Origin_Interrupt(uint8_t addr);
void Emm_V5_MMCL_Origin_Modify_Params(uint8_t addr, bool svF, uint8_t o_mode, uint8_t o_dir, uint16_t o_vel,
                                      uint32_t o_tm, uint16_t sl_vel, uint16_t sl_ma, uint16_t sl_ms, bool potF);

/**********************************************************
 * 读取系统参数命令 — 加载到多电机指令
 **********************************************************/
void Emm_V5_MMCL_Auto_Return_Sys_Params_Timed(uint8_t addr, SysParams_t s, uint16_t time_ms);
void Emm_V5_MMCL_Read_Sys_Params(uint8_t addr, SysParams_t s);

/**********************************************************
 * 读写驱动参数命令 — 加载到多电机指令（见官方例程补充）
 **********************************************************/

#endif /* BSP_EMM_LIB_H */
