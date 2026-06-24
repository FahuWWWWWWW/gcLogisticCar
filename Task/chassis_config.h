/**
 * @file    chassis_config.h
 * @brief   底盘物理几何与系统级全局配置参数 (单一事实来源)
 * @note    此文件用于消除多个任务文件(如 T3/T4)中的重复定义
 */

#ifndef CHASSIS_CONFIG_H
#define CHASSIS_CONFIG_H

/* ==========================================
 * 1. 车体几何物理常量定义 (用于运动学正逆解计算)
 * ==========================================
 * 以下数据来源于前期 C1-C5 标定闭合验证记录 (CALIBRATION_LOG.md)
 */

/**
 * @brief 半轴距 L (前后轮轴距的一半，单位：米)
 * 标定实测：241 mm 轴距 -> 120.5 mm 半轴距
 */
#define ODOM_L_HALF_M 0.1205f

/**
 * @brief 半轮距 W (左右轮距的一半，单位：米)
 * 标定实测：258 mm 轮距 -> 129.0 mm 半轮距
 */
#define ODOM_W_HALF_M 0.1290f

/**
 * @brief 麦轮滚动半径 R (单位：米)
 * 标定实测：38.5 mm 轮半径
 */
#define ODOM_WHEEL_R_M 0.0385f

/* 旋转力矩因子：L + W = 0.1205 + 0.1290 = 0.2495m */
#define ODOM_L_PLUS_W_M (ODOM_L_HALF_M + ODOM_W_HALF_M)

/* ==========================================
 * 2. 标定补偿校正比例 (拆分为控制下发与里程计反馈双通道，实现闭合对齐)
 * ==========================================
 */
/* ==========================================
 * 麦克纳姆轮 3x3 运动学解耦标定矩阵 (Forward Kinematic Matrix)
 * 物理意义：真实物理速度 V_actual = K * V_encoder_raw
 * 也就是当编码器读出特定速度时，真实物理世界发生的真实运动。
 *==========================================*/

// X轴主标定与串扰系数
#define CHASSIS_K_XX  2.756f  // 主 X 轴标定比例 (1m指令跑1.3m测算: 2.12 * 1.3 = 2.756)
#define CHASSIS_K_XY  0.0f    // Y平移导致的X轴漂移串扰
#define CHASSIS_K_XW  0.0f    // 自转导致的X轴漂移串扰

// Y轴主标定与串扰系数
#define CHASSIS_K_YX  0.163f  // 直行导致的Y轴侧滑串扰 (偏左20cm测算: 0.15 / (1.1/2.12) = 0.163)
#define CHASSIS_K_YY  1.802f  // 主 Y 轴标定比例 (针对85cm缩水的独立修正)
#define CHASSIS_K_YW  0.0f    // 自转导致的Y轴侧滑串扰

// WZ(Yaw)轴主标定与串扰系数
#define CHASSIS_K_WX  0.0f    // 直行导致的自转偏航串扰
#define CHASSIS_K_WY  0.0f    // 平移导致的自转偏航串扰
#define CHASSIS_K_WW  1.0f    // 自转主缩放标定 (通常靠外环PID，1.0即可)

/* ==========================================
 * 3. Yaw 轴 PID 闭环参数 (IMU 航向角位置锁定)
 * ==========================================
 * 参数来源：参考 chassis_square_path.c 中已验证的实车 PID 值
 * 调整方法：Kp 控直行修正响应速度，过大会振荡；Ki 消除稳态偏差；Kd 阻尼突变
 */
#define YAW_PID_KP 1.8f           /* 显著提高比例系数，实现瞬间对准 */
#define YAW_PID_KI 0.01f         /* 积分系数 */
#define YAW_PID_KD 0.25f           /* 微分系数提高以增加强阻尼防振荡 */
#define YAW_PID_I_MAX 20.0f       /* 积分限幅 (RPM·s, 原值) */
#define YAW_PID_OUT_MAX_RPM 100.0f /* 极大放宽 wz 输出限幅，原30，现150 (极大加快转向速度) */
#define YAW_PID_DEADBAND_DEG 0.8f /* 误差死区 (deg) */

#endif /* CHASSIS_CONFIG_H */
