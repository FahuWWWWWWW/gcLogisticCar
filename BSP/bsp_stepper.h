#ifndef __BSP_STEPPER_H
#define __BSP_STEPPER_H

/**
 * @file    bsp_stepper.h
 * @brief   步进电机驱动 BSP 层头文件
 * @details 包含步进电机控制相关的结构体定义、函数声明和常量定义
 */

/* 包含必要的头文件 */
#include "bsp_can.h"
#include <string.h>
#include <stdbool.h>

/* 数学常量定义 */
#define ABS(x) ((x) > 0 ? (x) : -(x))  /*!< 绝对值宏定义 */
#define M_PI   3.14159265358979323846f /*!< π值定义 */
#define M_PI_2 1.57079632679489661923f /*!< π/2值定义 */

/* 系统参数类型枚举定义 */
typedef enum {
    S_VER   = 0,  /*!< 读取固件版本和对应的硬件版本 */
    S_RL    = 1,  /*!< 读取相电阻和相电感 */
    S_PID   = 2,  /*!< 读取PID参数 */
    S_VBUS  = 3,  /*!< 读取总线电压 */
    S_CPHA  = 5,  /*!< 读取相电流 */
    S_ENCL  = 7,  /*!< 读取经过线性化校准后的编码器值 */
    S_TPOS  = 8,  /*!< 读取电机目标位置角度 */
    S_VEL   = 9,  /*!< 读取电机实时转速 */
    S_CPOS  = 10, /*!< 读取电机实时位置角度 */
    S_PERR  = 11, /*!< 读取电机位置误差角度 */
    S_FLAG  = 13, /*!< 读取使能/到位/堵转状态标志位 */
    S_Conf  = 14, /*!< 读取驱动参数 */
    S_State = 15, /*!< 读取系统状态参数 */
    S_ORG   = 16  /*!< 读取正在回零/回零失败状态标志位 */
} SysParams_t;

/* 外部定时器句柄声明 */
extern TIM_HandleTypeDef htim2;
extern TIM_HandleTypeDef htim3;
extern TIM_HandleTypeDef htim4;
extern TIM_HandleTypeDef htim5;
extern TIM_HandleTypeDef htim9;

/* 梯形速度曲线结构体定义 */
/**
 * @brief 梯形速度曲线参数结构体
 * @details 用于描述电机运动的梯形速度曲线，包含加速、匀速和减速阶段的参数
 */
typedef struct {
    uint32_t accel_steps; /*!< 加速阶段步数 */
    uint32_t decel_steps; /*!< 减速阶段步数 */
    uint32_t const_steps; /*!< 匀速阶段步数 */
    uint32_t total_steps; /*!< 总目标步数 */
    float max_rpm;        /*!< 最大转速(RPM) */
    float accel;          /*!< 加速度(RPM/秒) */
    float decel;          /*!< 减速度(RPM/秒) */
    uint32_t step_count;  /*!< 当前已走步数 */
    float current_rpm;    /*!< 当前转速(RPM) */
} TrapezoidalProfile;

/* 电机句柄结构体定义 */
/**
 * @brief 电机控制句柄结构体
 * @details 包含控制单个电机所需的所有参数和状态信息
 */
typedef struct {
    TIM_HandleTypeDef *htim;          /*!< 定时器句柄 */
    uint32_t tim_channel;             /*!< 定时器通道 */
    GPIO_TypeDef *dir_port;           /*!< 方向引脚端口 */
    uint16_t dir_pin;                 /*!< 方向引脚 */
    GPIO_TypeDef *enable_port;        /*!< 使能引脚端口 */
    uint16_t enable_pin;              /*!< 使能引脚 */
    const uint32_t steps_per_rev;     /*!< 每转步数(3200) */
    volatile uint8_t is_running;      /*!< 运行状态(0=停止,1=运行) */
    volatile uint32_t pulse_counter;  /*!< 脉冲计数器 */
    TrapezoidalProfile speed_profile; /*!< 速度曲线 */
} Motor_HandleTypeDef;

/* 外部电机实例声明 */
extern Motor_HandleTypeDef Motor1; /*!< TIM3控制的电机1 */
extern Motor_HandleTypeDef Motor2; /*!< TIM4控制的电机2 */
extern Motor_HandleTypeDef Motor3; /*!< TIM5控制的电机3 */
extern Motor_HandleTypeDef Motor4; /*!< TIM9控制的电机4 */

/* 函数声明 */

/* CAN通信相关函数 */
bool wait_and_validate_can_message(uint8_t expected_fc, uint8_t expected_len);                                                                 /*!< 等待并验证CAN消息 */
void Emm_V5_Reset_CurPos_To_Zero(uint8_t addr);                                                                                                                                     /*!< 将当前位置清零 */
void Emm_V5_Reset_Clog_Pro(uint8_t addr);                                                                                                                                           /*!< 解除堵转保护 */
void Emm_V5_Read_Sys_Params(uint8_t addr, SysParams_t s);                                                                                                                           /*!< 读取系统参数 */
void Emm_V5_Modify_Ctrl_Mode(uint8_t addr, bool svF, uint8_t ctrl_mode);                                                                                                            /*!< 修改开环/闭环控制模式 */
void Emm_V5_En_Control(uint8_t addr, bool state, bool snF);                                                                                                                         /*!< 电机使能控制 */
void Emm_V5_Vel_Control(uint8_t addr, uint8_t dir, uint16_t vel, uint8_t acc, bool snF);                                                                                            /*!< 速度模式控制 */
void Emm_V5_Pos_Control(uint8_t addr, uint8_t dir, uint16_t vel, uint8_t acc, uint32_t clk, bool raF, bool snF);                                                                    /*!< 位置模式控制 */
void Emm_V5_Stop_Now(uint8_t addr, bool snF);                                                                                                                                       /*!< 让电机立即停止运动 */
void Emm_V5_Synchronous_motion(void);                                                                                                                                               /*!< 触发多机同步开始运动 */
void Emm_V5_Origin_Set_O(uint8_t addr, bool svF);                                                                                                                                   /*!< 设置挡圈回零的零点位置 */
void Emm_V5_Origin_Modify_Params(uint8_t addr, bool svF, uint8_t o_mode, uint8_t o_dir, uint16_t o_vel, uint32_t o_tm, uint16_t sl_vel, uint16_t sl_ma, uint16_t sl_ms, bool potF); /*!< 修改回零参数 */
void Emm_V5_Origin_Trigger_Return(uint8_t addr, uint8_t o_mode, bool snF);                                                                                                          /*!< 发送命令触发回零 */
void Emm_V5_Origin_Interrupt(uint8_t addr);                                                                                                                                         /*!< 强制中断并退出回零 */
void Emm_V5_Get_Reachflag(uint8_t addr);                                                                                                                                            /*!< 获取电机状态标志位 */
void Emm_V5_Get_Nowlocate(uint8_t addr);                                                                                                                                            /*!< 获取电机实时位置 */
void Emm_V5_locate_ql(uint8_t addr);                                                                                                                                                /*!< 电机位置回零 */
void Reset_Stepper(void);                                                                                                                                                           /*!< 重置所有步进电机位置 */

/* 电机控制相关函数 */
void Motor_Init(Motor_HandleTypeDef *hmotor);                                                                                  /*!< 电机初始化 */
void Motor_Enable(Motor_HandleTypeDef *hmotor, uint8_t enable);                                                                /*!< 电机使能控制 */
void Motor_SetDirection(Motor_HandleTypeDef *hmotor, uint8_t dir);                                                             /*!< 设置电机方向 */
void Motor_SetRPM(Motor_HandleTypeDef *hmotor, float rpm);                                                                     /*!< 设置电机转速(RPM) */
void Motor_Start(Motor_HandleTypeDef *hmotor);                                                                                 /*!< 启动电机 */
void Motor_Stop(Motor_HandleTypeDef *hmotor);                                                                                  /*!< 停止电机 */
void Motor_InitTrapezoidalProfile(Motor_HandleTypeDef *hmotor, uint32_t steps, float max_rpm, float accel, float decel);       /*!< 初始化梯形速度曲线 */
void Motor_ApplySpeedProfile(Motor_HandleTypeDef *hmotor);                                                                     /*!< 应用速度曲线(在中断中调用) */
void Motor_MoveWithProfile(Motor_HandleTypeDef *hmotor, uint8_t dir, uint32_t steps, float max_rpm, float accel, float decel); /*!< 按梯形曲线运动 */
uint8_t Motor_WaitArrive(Motor_HandleTypeDef *hmotor, uint32_t timeout_ms);                                                    /*!< 等待电机到位(带超时) */
void AdaptedMotorControl(Motor_HandleTypeDef *hmotor, uint32_t steps, float max_rpm, float accel, float decel);                /*!< 适配的电机控制函数 */
void Motor_RunConstantSpeed(Motor_HandleTypeDef *hmotor, uint8_t dir, uint32_t steps, float rpm);                              /*!< 让电机以固定速度运行指定步数（无加减速） */
void Motor_Run(Motor_HandleTypeDef *hmotor, float rpm);                                                                        /*!< 让电机以固定速度一直跑（不限步数，需要手动 Motor_Stop 停） */

#endif /* __BSP_STEPPER_H */