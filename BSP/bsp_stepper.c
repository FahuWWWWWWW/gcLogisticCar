/**
 * @file    bsp_stepper.c
 * @brief   步进电机驱动 BSP 层源文件
 * @details 包含步进电机控制相关的函数实现，包括CAN通信和PWM控制两种方式
 */

/* 包含头文件 */
#include "bsp_stepper.h"
#include <rtthread.h>
#include "main.h"
#include <math.h>

/* 全局变量定义 */
uint32_t loop_counter  = 0;   /*!< 用于追踪函数调用次数的计数器 */
uint32_t query_counter = 0;   /*!< 查询计数器 */
uint8_t position_flag;        /*!< 位置标志位 */
uint32_t current_location;    /*!< 当前位置信息 */
float current_angle;          /*!< 当前角度 */
int current_steps = 0;        /*!< 当前步数 */
extern uint8_t Can_Rx_buf[8]; /*!< CAN接收缓冲区外部声明 */

/**
 * @brief  等待并验证CAN消息
 * @param  expected_fc: 期望的功能码
 * @param  expected_len: 期望的数据长度
 * @retval true:成功 false:失败
 */
bool wait_and_validate_can_message(uint8_t expected_fc, uint8_t expected_len)
{
    // 等待返回命令，返回数据缓存在Can_Rx_buf，长度为can.CAN_RxMsg.DLC
    // 添加超时机制，避免无限等待
    uint32_t timeout = 1000; // 1秒超时
    while (can.rxFrameFlag == false && timeout > 0) {
        rt_thread_mdelay(1);
        timeout--;
    }

    // 超时检查
    if (timeout == 0) {
        rt_kprintf("Timeout waiting for CAN message (expected function code: 0x%02X)\n", expected_fc);
        return false;
    }

    // 清除接收标志
    can.rxFrameFlag = false;

    // 校验功能码、返回数据长度
    if (Can_Rx_buf[0] == expected_fc && can.CAN_RxMsg.DLC == expected_len) {
        return true;
    } else {
        rt_kprintf("CAN message validation failed - Expected: function code 0x%02X, length %d; "
                   "Actual: function code 0x%02X, length %d\n",
                   expected_fc, expected_len, Can_Rx_buf[0], can.CAN_RxMsg.DLC);
        return false;
    }
}

/**
 * @brief  将当前位置清零
 * @param  addr: 电机地址
 * @retval 无
 * @details 发送命令将指定电机的当前位置清零
 */
void Emm_V5_Reset_CurPos_To_Zero(uint8_t addr)
{
    uint8_t cmd[16] = {0};

    // 装载命令
    cmd[0] = addr; // 地址
    cmd[1] = 0x0A; // 功能码
    cmd[2] = 0x6D; // 辅助码
    cmd[3] = 0x6B; // 校验字节

    // 发送命令
    can_SendCmd(cmd, 4);
}

/**
 * @brief  解除堵转保护
 * @param  addr: 电机地址
 * @retval 无
 * @details 发送命令解除指定电机的堵转保护状态
 */
void Emm_V5_Reset_Clog_Pro(uint8_t addr)
{
    uint8_t cmd[16] = {0};

    // 装载命令
    cmd[0] = addr; // 地址
    cmd[1] = 0x0E; // 功能码
    cmd[2] = 0x52; // 辅助码
    cmd[3] = 0x6B; // 校验字节

    // 发送命令
    can_SendCmd(cmd, 4);
}

/**
 * @brief  读取系统参数
 * @param  addr: 电机地址
 * @param  s: 系统参数类型
 * @retval 无
 * @details 根据参数类型读取指定电机的系统参数
 */
void Emm_V5_Read_Sys_Params(uint8_t addr, SysParams_t s)
{
    uint8_t i       = 0;
    uint8_t cmd[16] = {0};

    // 装载命令
    cmd[i] = addr;
    ++i; // 地址

    switch (s) // 功能码
    {
        case S_VER:
            cmd[i] = 0x1F;
            ++i;
            break;
        case S_RL:
            cmd[i] = 0x20;
            ++i;
            break;
        case S_PID:
            cmd[i] = 0x21;
            ++i;
            break;
        case S_VBUS:
            cmd[i] = 0x24;
            ++i;
            break;
        case S_CPHA:
            cmd[i] = 0x27;
            ++i;
            break;
        case S_ENCL:
            cmd[i] = 0x31;
            ++i;
            break;
        case S_TPOS:
            cmd[i] = 0x33;
            ++i;
            break;
        case S_VEL:
            cmd[i] = 0x35;
            ++i;
            break;
        case S_CPOS:
            cmd[i] = 0x36;
            ++i;
            break;
        case S_PERR:
            cmd[i] = 0x37;
            ++i;
            break;
        case S_FLAG:
            cmd[i] = 0x3A;
            ++i;
            break;
        case S_ORG:
            cmd[i] = 0x3B;
            ++i;
            break;
        case S_Conf:
            cmd[i] = 0x42;
            ++i;
            cmd[i] = 0x6C;
            ++i;
            break;
        case S_State:
            cmd[i] = 0x43;
            ++i;
            cmd[i] = 0x7A;
            ++i;
            break;
        default:
            break;
    }

    cmd[i] = 0x6B;
    ++i; // 校验字节

    // 发送命令
    can_SendCmd(cmd, i);
}

/**
 * @brief  修改开环/闭环控制模式
 * @param  addr: 电机地址
 * @param  svF: 是否存储标志，false为不存储，true为存储
 * @param  ctrl_mode: 控制模式
 *   - 0: 关闭脉冲输入引脚
 *   - 1: 开环模式
 *   - 2: 闭环模式
 *   - 3: 让En端口复用为多圈限位开关输入引脚，Dir端口复用为到位输出高电平功能
 * @retval 无
 */
void Emm_V5_Modify_Ctrl_Mode(uint8_t addr, bool svF, uint8_t ctrl_mode)
{
    uint8_t cmd[16] = {0};

    // 装载命令
    cmd[0] = addr;      // 地址
    cmd[1] = 0x46;      // 功能码
    cmd[2] = 0x69;      // 辅助码
    cmd[3] = svF;       // 是否存储标志，false为不存储，true为存储
    cmd[4] = ctrl_mode; // 控制模式
    cmd[5] = 0x6B;      // 校验字节

    // 发送命令
    can_SendCmd(cmd, 6);
}

/**
 * @brief  使能信号控制
 * @param  addr: 电机地址
 * @param  state: 使能状态
 *   - true: 使能电机
 *   - false: 关闭电机
 * @param  snF: 多机同步标志
 *   - false: 不启用
 *   - true: 启用
 * @retval 无
 */
void Emm_V5_En_Control(uint8_t addr, bool state, bool snF)
{
    uint8_t cmd[16] = {0};

    // 装载命令
    cmd[0] = addr;           // 地址
    cmd[1] = 0xF3;           // 功能码
    cmd[2] = 0xAB;           // 辅助码
    cmd[3] = (uint8_t)state; // 使能状态
    cmd[4] = snF;            // 多机同步运动标志
    cmd[5] = 0x6B;           // 校验字节

    // 发送命令
    can_SendCmd(cmd, 6);
}

/**
 * @brief  速度模式控制
 * @param  addr: 电机地址
 * @param  dir: 方向
 *   - 0: CW(顺时针)
 *   - 其它值: CCW(逆时针)
 * @param  vel: 速度，范围0 - 5000RPM
 * @param  acc: 加速度，范围0 - 255，注意：0是直接启动
 * @param  snF: 多机同步标志
 *   - false: 不启用
 *   - true: 启用
 * @retval 无
 */
void Emm_V5_Vel_Control(uint8_t addr, uint8_t dir, uint16_t vel, uint8_t acc, bool snF)
{
    uint8_t cmd[16] = {0};

    // 装载命令
    cmd[0]       = addr;                // 地址
    cmd[1]       = 0xF6;                // 功能码
    cmd[2]       = dir;                 // 方向
    cmd[3]       = (uint8_t)(vel >> 8); // 速度(RPM)高8位字节
    cmd[4]       = (uint8_t)(vel >> 0); // 速度(RPM)低8位字节
    cmd[5]       = acc;                 // 加速度，注意：0是直接启动
    cmd[6]       = snF;                 // 多机同步运动标志
    cmd[7]       = 0x6B;                // 校验字节
    loop_counter = 1;
    // 发送命令
    can_SendCmd(cmd, 8);
    loop_counter = 2;
}

/**
 * @brief  位置模式控制
 * @param  addr: 电机地址
 * @param  dir: 方向
 *   - 0: CW(顺时针)
 *   - 其它值: CCW(逆时针)
 * @param  vel: 速度(RPM)，范围0 - 5000RPM
 * @param  acc: 加速度，范围0 - 255，注意：0是直接启动
 * @param  clk: 脉冲数，范围0- (2^32 - 1)个
 * @param  raF: 相位/绝对标志
 *   - false: 相对运动
 *   - true: 绝对值运动
 * @param  snF: 多机同步标志
 *   - false: 不启用
 *   - true: 启用
 * @retval 无
 */
void Emm_V5_Pos_Control(uint8_t addr, uint8_t dir, uint16_t vel, uint8_t acc, uint32_t clk, bool raF, bool snF)
{
    uint8_t cmd[16] = {0};

    // 装载命令
    cmd[0]  = addr;                 // 地址
    cmd[1]  = 0xFD;                 // 功能码
    cmd[2]  = dir;                  // 方向
    cmd[3]  = (uint8_t)(vel >> 8);  // 速度(RPM)高8位字节
    cmd[4]  = (uint8_t)(vel >> 0);  // 速度(RPM)低8位字节
    cmd[5]  = acc;                  // 加速度，注意：0是直接启动
    cmd[6]  = (uint8_t)(clk >> 24); // 脉冲数(bit24 - bit31)
    cmd[7]  = (uint8_t)(clk >> 16); // 脉冲数(bit16 - bit23)
    cmd[8]  = (uint8_t)(clk >> 8);  // 脉冲数(bit8  - bit15)
    cmd[9]  = (uint8_t)(clk >> 0);  // 脉冲数(bit0  - bit7 )
    cmd[10] = raF;                  // 相位/绝对标志，false为相对运动，true为绝对值运动
    cmd[11] = snF;                  // 多机同步运动标志，false为不启用，true为启用
    cmd[12] = 0x6B;                 // 校验字节

    // 发送命令
    can_SendCmd(cmd, 13);
    rt_thread_mdelay(5);
}

/**
 * @brief  立即停止（所有控制模式都通用）
 * @param  addr: 电机地址
 * @param  snF: 多机同步标志
 *   - false: 不启用
 *   - true: 启用
 * @retval 无
 */
void Emm_V5_Stop_Now(uint8_t addr, bool snF)
{
    uint8_t cmd[16] = {0};

    // 装载命令
    cmd[0] = addr; // 地址
    cmd[1] = 0xFE; // 功能码
    cmd[2] = 0x98; // 辅助码
    cmd[3] = snF;  // 多机同步运动标志
    cmd[4] = 0x6B; // 校验字节

    // 发送命令
    can_SendCmd(cmd, 5);
}

/**
 * @brief  多机同步运动
 * @retval 无
 * @details 触发所有设置为同步模式的电机开始运动
 */
void Emm_V5_Synchronous_motion(void)
{
    uint8_t cmd[16] = {0};

    // 装载命令
    cmd[0] = 0x00; // 地址
    cmd[1] = 0xFF; // 功能码
    cmd[2] = 0x66; // 辅助码
    cmd[3] = 0x6B; // 校验字节

    // 发送命令
    can_SendCmd(cmd, 4);
}

/**
 * @brief  设置单圈回零的零点位置
 * @param  addr: 电机地址
 * @param  svF: 是否存储标志
 *   - false: 不存储
 *   - true: 存储
 * @retval 无
 */
void Emm_V5_Origin_Set_O(uint8_t addr, bool svF)
{
    uint8_t cmd[16] = {0};

    // 装载命令
    cmd[0] = addr; // 地址
    cmd[1] = 0x93; // 功能码
    cmd[2] = 0x88; // 辅助码
    cmd[3] = svF;  // 是否存储标志，false为不存储，true为存储
    cmd[4] = 0x6B; // 校验字节

    // 发送命令
    can_SendCmd(cmd, 5);
}

/**
 * @brief  修改回零参数
 * @param  addr: 电机地址
 * @param  svF: 是否存储标志
 *   - false: 不存储
 *   - true: 存储
 * @param  o_mode: 回零模式
 *   - 0: 单圈就近回零
 *   - 1: 单圈方向回零
 *   - 2: 多圈无限位碰撞回零
 *   - 3: 多圈有限位开关回零
 * @param  o_dir: 回零方向
 *   - 0: CW(顺时针)
 *   - 其它值: CCW(逆时针)
 * @param  o_vel: 回零速度，单位：RPM（转/分钟）
 * @param  o_tm: 回零超时时间，单位：毫秒
 * @param  sl_vel: 无限位碰撞回零检测转速，单位：RPM（转/分钟）
 * @param  sl_ma: 无限位碰撞回零检测电流，单位：Ma（毫安）
 * @param  sl_ms: 无限位碰撞回零检测时间，单位：Ms（毫秒）
 * @param  potF: 上电自动触发回零
 *   - false: 不使能
 *   - true: 使能
 * @retval 无
 */
void Emm_V5_Origin_Modify_Params(uint8_t addr, bool svF, uint8_t o_mode, uint8_t o_dir, uint16_t o_vel, uint32_t o_tm, uint16_t sl_vel, uint16_t sl_ma, uint16_t sl_ms, bool potF)
{
    uint8_t cmd[32] = {0};

    // 装载命令
    cmd[0]  = addr;                   // 地址
    cmd[1]  = 0x4C;                   // 功能码
    cmd[2]  = 0xAE;                   // 辅助码
    cmd[3]  = svF;                    // 是否存储标志，false为不存储，true为存储
    cmd[4]  = o_mode;                 // 回零模式
    cmd[5]  = o_dir;                  // 回零方向
    cmd[6]  = (uint8_t)(o_vel >> 8);  // 回零速度(RPM)高8位字节
    cmd[7]  = (uint8_t)(o_vel >> 0);  // 回零速度(RPM)低8位字节
    cmd[8]  = (uint8_t)(o_tm >> 24);  // 回零超时时间(bit24 - bit31)
    cmd[9]  = (uint8_t)(o_tm >> 16);  // 回零超时时间(bit16 - bit23)
    cmd[10] = (uint8_t)(o_tm >> 8);   // 回零超时时间(bit8  - bit15)
    cmd[11] = (uint8_t)(o_tm >> 0);   // 回零超时时间(bit0  - bit7 )
    cmd[12] = (uint8_t)(sl_vel >> 8); // 无限位碰撞回零检测转速(RPM)高8位字节
    cmd[13] = (uint8_t)(sl_vel >> 0); // 无限位碰撞回零检测转速(RPM)低8位字节
    cmd[14] = (uint8_t)(sl_ma >> 8);  // 无限位碰撞回零检测电流(Ma)高8位字节
    cmd[15] = (uint8_t)(sl_ma >> 0);  // 无限位碰撞回零检测电流(Ma)低8位字节
    cmd[16] = (uint8_t)(sl_ms >> 8);  // 无限位碰撞回零检测时间(Ms)高8位字节
    cmd[17] = (uint8_t)(sl_ms >> 0);  // 无限位碰撞回零检测时间(Ms)低8位字节
    cmd[18] = potF;                   // 上电自动触发回零，false为不使能，true为使能
    cmd[19] = 0x6B;                   // 校验字节

    // 发送命令
    can_SendCmd(cmd, 20);
}

/**
 * @brief  触发回零
 * @param  addr: 电机地址
 * @param  o_mode: 回零模式
 *   - 0: 单圈就近回零
 *   - 1: 单圈方向回零
 *   - 2: 多圈无限位碰撞回零
 *   - 3: 多圈有限位开关回零
 * @param  snF: 多机同步标志
 *   - false: 不启用
 *   - true: 启用
 * @retval 无
 */
void Emm_V5_Origin_Trigger_Return(uint8_t addr, uint8_t o_mode, bool snF)
{
    uint8_t cmd[16] = {0};

    // 装载命令
    cmd[0] = addr;   // 地址
    cmd[1] = 0x9A;   // 功能码
    cmd[2] = o_mode; // 回零模式
    cmd[3] = snF;    // 多机同步运动标志，false为不启用，true为启用
    cmd[4] = 0x6B;   // 校验字节

    // 发送命令
    can_SendCmd(cmd, 5);
}

/**
 * @brief  强制中断并退出回零
 * @param  addr: 电机地址
 * @retval 无
 */
void Emm_V5_Origin_Interrupt(uint8_t addr)
{
    uint8_t cmd[16] = {0};

    // 装载命令
    cmd[0] = addr; // 地址
    cmd[1] = 0x9C; // 功能码
    cmd[2] = 0x48; // 辅助码
    cmd[3] = 0x6B; // 校验字节

    // 发送命令
    can_SendCmd(cmd, 4);
}

/**
 * @brief  获取电机状态标志位
 * @param  addr: 电机地址
 * @retval 无
 */
void Emm_V5_Get_Reachflag(uint8_t addr)
{
    int status_received  = 0;
    rt_tick_t start_time = rt_tick_get(); // 获取起始时间
    rt_tick_t current_time;
    uint8_t rx_buf[8]; // 使用局部变量而不是全局变量
    while (status_received != 1) {
        loop_counter++;
        // 检查是否有CAN消息
        if (HAL_CAN_GetRxMessage(&hcan1, CAN_RX_FIFO0, (CAN_RxHeaderTypeDef *)(&can.CAN_RxMsg), rx_buf) == HAL_OK) {
            if (rx_buf[0] == 0xFD && rx_buf[1] == 0x9F && rx_buf[2] == 0x6B) {
                memset(rx_buf, 0, sizeof(rx_buf));
                rt_thread_mdelay(150);
                status_received = 1;
            }
        }

        current_time = rt_tick_get(); // 获取当前时间

        // 检查是否超时 (500ms)
        if ((current_time - start_time) > rt_tick_from_millisecond(500)) {
            status_received = 1;
            loop_counter    = 0;
        }

        // 短暂延时以避免过度占用CPU
        rt_thread_mdelay(1);
    }
}

/**
 * @brief  获取电机实时位置
 * @param  addr: 电机地址
 * @retval 无
 */
void Emm_V5_Get_Nowlocate(uint8_t addr)
{
    uint8_t cmd[16] = {0};
    cmd[0]          = addr;
    cmd[1]          = 0x36;
    cmd[2]          = 0x6B;
    for (uint8_t i = 0; i < 2; i++) {
        can_SendCmd(cmd, 3);
        rt_thread_mdelay(15);
    }
    while (1) {
        query_counter++;
        HAL_CAN_GetRxMessage(&hcan1, CAN_RX_FIFO0, (CAN_RxHeaderTypeDef *)(&can.CAN_RxMsg), Can_Rx_buf);
        if (Can_Rx_buf[0] == 0x36 && Can_Rx_buf[6] == 0x6B) {
            current_location = ((uint32_t)Can_Rx_buf[2] << 24) + ((uint32_t)Can_Rx_buf[3] << 16) + ((uint32_t)Can_Rx_buf[4] << 8) + ((uint32_t)Can_Rx_buf[5]);
            current_angle    = current_location / 65536.00 * 360;

            current_steps = current_angle * 3200 / 360;

            if (Can_Rx_buf[1] == 0x00)
                current_steps = current_steps;
            else if (Can_Rx_buf[1] == 0x01)
                current_steps = -current_steps;
            memset(Can_Rx_buf, 0, sizeof(Can_Rx_buf));
            break;
        }
    }
}

/**
 * @brief  电机位置回零
 * @param  addr: 电机地址
 * @retval 无
 */
void Emm_V5_locate_ql(uint8_t addr)
{
    uint8_t cmd[16] = {0};
    // 装载命令
    cmd[0] = addr; // 地址
    cmd[1] = 0x0A; // 功能码
    cmd[2] = 0x6D; // 功能码
    cmd[3] = 0x6B; // 校验字节
    query_counter++;
    // 发送命令
    can_SendCmd(cmd, 3);
}

/**
 * @brief  重置所有步进电机位置
 * @retval 无
 * @details 将所有电机的当前位置清零
 */
void Reset_Stepper(void)
{
    uint8_t motor_addresses[] = {1, 2, 3, 4, 5, 6};                                   // 电机地址数组
    int num_motors            = sizeof(motor_addresses) / sizeof(motor_addresses[0]); // 计算电机数量

    for (int i = 0; i < num_motors; i++) {
        Emm_V5_Reset_CurPos_To_Zero(motor_addresses[i]);
        rt_thread_mdelay(5);
    }
}

/* PWM方式驱动 */

/* 电机实例初始化（根据实际硬件修改引脚定义） */
Motor_HandleTypeDef Motor1 = {
    .htim          = &htim2, // PA6
    .tim_channel   = TIM_CHANNEL_1,
    .dir_port      = GPIOB,
    .dir_pin       = GPIO_PIN_1,
    .enable_port   = GPIOB,
    .enable_pin    = GPIO_PIN_0,
    .steps_per_rev = 3200,
    .is_running    = 0,
    .pulse_counter = 0};

Motor_HandleTypeDef Motor2 = {
    .htim          = &htim3, // PA1
    .tim_channel   = TIM_CHANNEL_1,
    .dir_port      = GPIOB,
    .dir_pin       = GPIO_PIN_3,
    .enable_port   = GPIOB,
    .enable_pin    = GPIO_PIN_2,
    .steps_per_rev = 3200,
    .is_running    = 0,
    .pulse_counter = 0};

Motor_HandleTypeDef Motor3 = {
    .htim          = &htim4, // PD12
    .tim_channel   = TIM_CHANNEL_1,
    .dir_port      = GPIOC,
    .dir_pin       = GPIO_PIN_1,
    .enable_port   = GPIOC,
    .enable_pin    = GPIO_PIN_0,
    .steps_per_rev = 3200,
    .is_running    = 0,
    .pulse_counter = 0};

Motor_HandleTypeDef Motor4 = {
    .htim          = &htim9, // PE5
    .tim_channel   = TIM_CHANNEL_1,
    .dir_port      = GPIOC,
    .dir_pin       = GPIO_PIN_4,
    .enable_port   = GPIOC,
    .enable_pin    = GPIO_PIN_2,
    .steps_per_rev = 3200,
    .is_running    = 0,
    .pulse_counter = 0};

/**
 * @brief  电机初始化
 * @param  hmotor: 电机句柄指针
 * @retval 无
 * @details 停止电机运行，初始化相关GPIO和定时器
 */
void Motor_Init(Motor_HandleTypeDef *hmotor)
{
    // 停止定时器和PWM
    HAL_TIM_PWM_Stop(hmotor->htim, hmotor->tim_channel);
    HAL_TIM_Base_Stop_IT(hmotor->htim);

    // 初始禁用电机
    Motor_Enable(hmotor, 0);
    // 初始方向设置
    Motor_SetDirection(hmotor, 0);

    // 初始化状态变量
    hmotor->is_running    = 0;
    hmotor->pulse_counter = 0;
    memset(&hmotor->speed_profile, 0, sizeof(TrapezoidalProfile));

    // 清除定时器中断标志
    __HAL_TIM_CLEAR_FLAG(hmotor->htim, TIM_FLAG_UPDATE);
}

/**
 * @brief  电机使能控制
 * @param  hmotor: 电机句柄指针
 * @param  enable: 使能控制
 *   - 0: 禁用电机
 *   - 非0: 使能电机
 * @retval 无
 */
void Motor_Enable(Motor_HandleTypeDef *hmotor, uint8_t enable)
{
    HAL_GPIO_WritePin(hmotor->enable_port, hmotor->enable_pin,
                      enable ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/**
 * @brief  设置电机方向
 * @param  hmotor: 电机句柄指针
 * @param  dir: 方向控制
 *   - 0: 方向1
 *   - 非0: 方向2
 * @retval 无
 */
void Motor_SetDirection(Motor_HandleTypeDef *hmotor, uint8_t dir)
{
    HAL_GPIO_WritePin(hmotor->dir_port, hmotor->dir_pin,
                      dir ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/**
 * @brief  设置电机转速(RPM)
 * @param  hmotor: 电机句柄指针
 * @param  rpm: 转速值(RPM)
 * @retval 无
 * @details 根据目标转速计算定时器参数并设置
 */
void Motor_SetRPM(Motor_HandleTypeDef *hmotor, float rpm)
{
    const uint32_t timer_clock = 84000000; // 84MHz
    const uint32_t psc         = 84;

    // 限制最小转速，避免频率过高
    if (rpm <= 0)
        rpm = 1.0f;

    // 计算所需频率(Hz)
    float freq = (rpm * hmotor->steps_per_rev) / 60.0f;

    // 计算ARR值 (定时器重载值)
    // 定时器计数频率 = timer_clock / (psc + 1)
    uint32_t arr = (uint32_t)((timer_clock / (psc + 1.0f)) / freq) - 1;

    // 限制ARR范围(16位定时器最大值)
    if (arr > 65535)
        arr = 65535;
    if (arr < 5)
        arr = 5; // 最小值限制，避免频率过高

    // 设置定时器周期和占空比(50%)
    __HAL_TIM_SET_AUTORELOAD(hmotor->htim, arr);
    __HAL_TIM_SET_COMPARE(hmotor->htim, hmotor->tim_channel, arr / 2);

    // 重置计数器和中断标志
    __HAL_TIM_SET_COUNTER(hmotor->htim, 0);
    __HAL_TIM_CLEAR_FLAG(hmotor->htim, TIM_FLAG_UPDATE);
}

/**
 * @brief  启动电机
 * @param  hmotor: 电机句柄指针
 * @retval 无
 * @details 启动PWM输出和定时器中断
 */
void Motor_Start(Motor_HandleTypeDef *hmotor)
{
    __HAL_TIM_SET_COUNTER(hmotor->htim, 0);
    __HAL_TIM_CLEAR_FLAG(hmotor->htim, TIM_FLAG_UPDATE);

    HAL_TIM_PWM_Start(hmotor->htim, hmotor->tim_channel); // 启动PWM
    HAL_TIM_Base_Start_IT(hmotor->htim);                  // 启动更新中断

    hmotor->is_running = 1;
}

/**
 * @brief  停止电机
 * @param  hmotor: 电机句柄指针
 * @retval 无
 * @details 停止PWM输出和定时器中断
 */
void Motor_Stop(Motor_HandleTypeDef *hmotor)
{
    HAL_TIM_Base_Stop_IT(hmotor->htim);                  // 停止中断
    HAL_TIM_PWM_Stop(hmotor->htim, hmotor->tim_channel); // 停止PWM

    __HAL_TIM_CLEAR_FLAG(hmotor->htim, TIM_FLAG_UPDATE);
    hmotor->is_running = 0;
}

/**
 * @brief  初始化梯形速度曲线
 * @param  hmotor: 电机句柄指针
 * @param  steps: 总步数
 * @param  max_rpm: 最大转速(RPM)
 * @param  accel: 加速度(RPM/秒)
 * @param  decel: 减速度(RPM/秒)
 * @retval 无
 * @details 根据给定参数计算梯形速度曲线各阶段的步数
 */
void Motor_InitTrapezoidalProfile(Motor_HandleTypeDef *hmotor, uint32_t steps, float max_rpm, float accel, float decel)
{
    if (steps == 0 || max_rpm <= 0)
        return;

    // 速度转换因子(RPM -> 步数/秒)
    const float rpm_to_steps_per_sec = hmotor->steps_per_rev / 60.0f;

    // 计算最大速度(步数/秒)
    float max_speed = max_rpm * rpm_to_steps_per_sec;

    // 计算加速度和减速度(步数/秒2)
    float accel_steps = accel * rpm_to_steps_per_sec;
    float decel_steps = decel * rpm_to_steps_per_sec;

    // 计算加速和减速阶段所需步数
    hmotor->speed_profile.accel_steps = (uint32_t)((max_speed * max_speed) / (2.0f * accel_steps));
    hmotor->speed_profile.decel_steps = (uint32_t)((max_speed * max_speed) / (2.0f * decel_steps));

    // 计算匀速阶段步数
    if (hmotor->speed_profile.accel_steps + hmotor->speed_profile.decel_steps < steps) {
        hmotor->speed_profile.const_steps = steps - hmotor->speed_profile.accel_steps - hmotor->speed_profile.decel_steps;
    } else {
        // 如果总步数不足，调整加速和减速阶段
        hmotor->speed_profile.accel_steps = steps / 2;
        hmotor->speed_profile.decel_steps = steps - hmotor->speed_profile.accel_steps;
        hmotor->speed_profile.const_steps = 0;
    }

    // 初始化速度曲线参数
    hmotor->speed_profile.total_steps = steps;
    hmotor->speed_profile.max_rpm     = max_rpm;
    hmotor->speed_profile.accel       = accel;
    hmotor->speed_profile.decel       = decel;
    hmotor->speed_profile.step_count  = 0;
    hmotor->speed_profile.current_rpm = 0.0f; // 从0开始加速
}

/**
 * @brief  应用速度曲线(在中断中调用)
 * @param  hmotor: 电机句柄指针
 * @retval 无
 * @details 根据当前所处阶段计算并设置当前转速
 */
void Motor_ApplySpeedProfile(Motor_HandleTypeDef *hmotor)
{
    TrapezoidalProfile *profile = &hmotor->speed_profile;

    if (profile->step_count < profile->accel_steps) {
        // 加速阶段：转速随步数线性增加
        float factor         = (float)profile->step_count / (float)profile->accel_steps;
        profile->current_rpm = profile->max_rpm * factor;
    } else if (profile->step_count < (profile->accel_steps + profile->const_steps)) {
        // 匀速阶段：保持最大转速
        profile->current_rpm = profile->max_rpm;
    } else {
        // 减速阶段：转速随步数线性降低
        uint32_t decel_start    = profile->accel_steps + profile->const_steps;
        uint32_t steps_in_decel = profile->step_count - decel_start;
        float factor            = 1.0f - ((float)steps_in_decel / (float)profile->decel_steps);
        profile->current_rpm    = profile->max_rpm * factor;
    }

    // 应用当前转速
    Motor_SetRPM(hmotor, profile->current_rpm);

    // 更新计数
    profile->step_count++;
    hmotor->pulse_counter++;
}

/**
 * @brief  按梯形曲线运动
 * @param  hmotor: 电机句柄指针
 * @param  dir: 方向
 *   - 0: 方向1
 *   - 非0: 方向2
 * @param  steps: 总步数
 * @param  max_rpm: 最大转速(RPM)
 * @param  accel: 加速度(RPM/秒)
 * @param  decel: 减速度(RPM/秒)
 * @retval 无
 * @details 控制电机按照梯形速度曲线运行指定步数
 */
void Motor_MoveWithProfile(Motor_HandleTypeDef *hmotor, uint8_t dir, uint32_t steps, float max_rpm, float accel, float decel)
{
    // 停止当前运动
    Motor_Stop(hmotor);

    // 设置方向
    Motor_SetDirection(hmotor, dir);

    // 初始化速度曲线
    Motor_InitTrapezoidalProfile(hmotor, steps, max_rpm, accel, decel);

    // 使能并启动电机
    Motor_Enable(hmotor, 1);
    Motor_Start(hmotor);
}

/**
 * @brief  等待电机到位(带超时)
 * @param  hmotor: 电机句柄指针
 * @param  timeout_ms: 超时时间(毫秒)，0表示无限等待
 * @retval uint8_t: 状态码
 *   - 0: 正常完成
 *   - 1: 超时
 *   - 2: 未启动运动
 */
uint8_t Motor_WaitArrive(Motor_HandleTypeDef *hmotor, uint32_t timeout_ms)
{
    // 检查是否有运动正在进行
    if (hmotor->is_running == 0 && hmotor->speed_profile.total_steps == 0) {
        return 2; // 未启动运动
    }

    uint32_t start_tick = HAL_GetTick();

    while (1) {
        // 到位条件：剩余步数为0且电机已停止
        if (hmotor->speed_profile.total_steps == 0 && hmotor->is_running == 0) {
            Motor_Enable(hmotor, 0); // 到位后禁用电机
            return 0;                // 正常完成
        }

        // 超时判断
        if (timeout_ms > 0) {
            if ((HAL_GetTick() - start_tick) > timeout_ms) {
                Motor_Stop(hmotor); // 超时强制停止
                Motor_Enable(hmotor, 0);
                return 1; // 超时
            }
        }

        HAL_Delay(1); // 降低CPU占用
    }
}

/**
 * @brief  定时器更新中断回调函数
 * @param  htim: 定时器句柄指针
 * @retval 无
 * @details 在定时器更新中断中调用，用于实现梯形速度曲线控制
 */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    // 处理TIM3控制的电机1
    if (htim->Instance == Motor1.htim->Instance) {
        Motor_ApplySpeedProfile(&Motor1);

        if (Motor1.speed_profile.total_steps > 0) {
            Motor1.speed_profile.total_steps--;
        }
        if (Motor1.speed_profile.total_steps == 0) {
            Motor_Stop(&Motor1);
        }
    }
    // 处理TIM4控制的电机2
    else if (htim->Instance == Motor2.htim->Instance) {
        Motor_ApplySpeedProfile(&Motor2);

        if (Motor2.speed_profile.total_steps > 0) {
            Motor2.speed_profile.total_steps--;
        }
        if (Motor2.speed_profile.total_steps == 0) {
            Motor_Stop(&Motor2);
        }
    }
    // 处理TIM5控制的电机3
    else if (htim->Instance == Motor3.htim->Instance) {
        Motor_ApplySpeedProfile(&Motor3);

        if (Motor3.speed_profile.total_steps > 0) {
            Motor3.speed_profile.total_steps--;
        }
        if (Motor3.speed_profile.total_steps == 0) {
            Motor_Stop(&Motor3);
        }
    }
    // 处理TIM9控制的电机4
    else if (htim->Instance == Motor4.htim->Instance) {
        Motor_ApplySpeedProfile(&Motor4);

        if (Motor4.speed_profile.total_steps > 0) {
            Motor4.speed_profile.total_steps--;
        }
        if (Motor4.speed_profile.total_steps == 0) {
            Motor_Stop(&Motor4);
        }
    }
    // 其他未处理的定时器中断，直接清除中断标志
    else {
        // 清除更新中断标志
        __HAL_TIM_CLEAR_FLAG(htim, TIM_FLAG_UPDATE);
    }
}

/**
 * @brief  适配的电机控制函数
 * @param  hmotor: 电机句柄指针
 * @param  steps: 总步数
 * @param  max_rpm: 最大转速(RPM)，正负表示方向
 * @param  accel: 加速度(RPM/秒)
 * @param  decel: 减速度(RPM/秒)
 * @retval 无
 * @details 根据转速正负值自动设置方向
 */
void AdaptedMotorControl(Motor_HandleTypeDef *hmotor, uint32_t steps, float max_rpm, float accel, float decel)
{
    // 停止当前运动
    Motor_Stop(hmotor);
    float temp = 0.0f;
    // 设置方向
    if (max_rpm >= 0) {
        Motor_SetDirection(hmotor, 1);
        temp = max_rpm;
    } else {
        Motor_SetDirection(hmotor, 0);
    }
    if (max_rpm <= 0) {
        temp = -max_rpm;
    }

    // 初始化速度曲线
    Motor_InitTrapezoidalProfile(hmotor, steps, temp, accel, decel);

    // 使能并启动电机
    Motor_Enable(hmotor, 1);
    Motor_Start(hmotor);
}

/**
 * @brief  让电机以固定速度运行指定步数（无加减速）
 * @param  hmotor: 电机句柄指针
 * @param  dir: 方向 0/1
 * @param  steps: 要跑的步数，不能为 0
 * @param  rpm: 目标转速（正数）
 * @retval 无
 * @details 将梯形曲线退化为只有匀速段来实现恒速运行
 */
void Motor_RunConstantSpeed(Motor_HandleTypeDef *hmotor,
                            uint8_t dir,
                            uint32_t steps,
                            float rpm)
{
    if (steps == 0 || rpm <= 0.0f)
        return;

    Motor_Stop(hmotor);              // 先停掉上一次运动
    Motor_SetDirection(hmotor, dir); // 方向
    Motor_Enable(hmotor, 1);         // 使能

    /* 把梯形曲线退化成"只有匀速段" */
    hmotor->speed_profile.total_steps = steps;
    hmotor->speed_profile.accel_steps = 0;
    hmotor->speed_profile.const_steps = steps;
    hmotor->speed_profile.decel_steps = 0;
    hmotor->speed_profile.step_count  = 0;
    hmotor->speed_profile.max_rpm     = rpm;
    hmotor->speed_profile.current_rpm = rpm; // 直接就是目标速度

    Motor_SetRPM(hmotor, rpm); // 立即把频率设好
    Motor_Start(hmotor);       // 开定时器 → 开始输出脉冲
}

/**
 * @brief  让电机以固定速度一直跑（不限步数，需要手动 Motor_Stop 停）
 * @param  hmotor: 电机句柄指针
 * @param  rpm: 目标转速（正负表示方向）
 * @retval 无
 * @details 根据转速正负值自动设置方向，实现电机连续运行
 */
void Motor_Run(Motor_HandleTypeDef *hmotor, float rpm)
{
    if (rpm == 0.0f)
        return;                       // 不转直接返回
    uint8_t dir = rpm > 0.0f ? 1 : 0; // 判断方向
    Motor_RunConstantSpeed(hmotor, dir, 0xFFFFFFFF, fabsf(rpm));
}