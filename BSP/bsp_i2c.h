/*
 * INA219.h
 *
 *  创建日期: 2020年12月30日
 *  更新日期: 2022年1月29日
 *      作者: Piotr Smolen <komuch@gmail.com>
 *     	更新者: Brandon Thibeaux <github: thibeaux>
 */

#ifndef BSP_I2C_H_
#define BSP_I2C_H_

#include <stdbool.h>
#include "stm32f4xx.h" // Device header

#define INA219_ADDRESS (0x40)

//
//	寄存器定义
//
#define INA219_REG_CONFIG       (0x00)
#define INA219_REG_SHUNTVOLTAGE (0x01)
#define INA219_REG_BUSVOLTAGE   (0x02)
#define INA219_REG_POWER        (0x03)
#define INA219_REG_CURRENT      (0x04)
#define INA219_REG_CALIBRATION  (0x05)
//
#define INA219_CONFIG_RESET (0x8000)
//
#define INA219_CONFIG_BVOLTAGERANGE_16V        (0x0000) // 0-16V 量程
#define INA219_CONFIG_BVOLTAGERANGE_32V        (0x2000) // 0-32V 量程

#define INA219_CONFIG_GAIN_1_40MV              (0x0000) // 增益 1, 40mV 量程
#define INA219_CONFIG_GAIN_2_80MV              (0x0800) // 增益 2, 80mV 量程
#define NA219_CONFIG_GAIN_4_160MV              (0x1000) // 增益 4, 160mV 量程
#define INA219_CONFIG_GAIN_8_320MV             (0x1800) // 增益 8, 320mV 量程

#define INA219_CONFIG_BADCRES_9BIT             (0x0000) // 9位总线分辨率 = 0..511
#define INA219_CONFIG_BADCRES_10BIT            (0x0080) // 10位总线分辨率 = 0..1023
#define INA219_CONFIG_BADCRES_11BIT            (0x0100) // 11位总线分辨率 = 0..2047
#define INA219_CONFIG_BADCRES_12BIT            (0x0180) // 12位总线分辨率 = 0..4097
#define INA219_CONFIG_BADCRES_12BIT_2S_1060US  (0x0480) // 2 x 12-bit bus samples averaged together
#define INA219_CONFIG_BADCRES_12BIT_4S_2130US  (0x0500) // 4 x 12-bit bus samples averaged together
#define INA219_CONFIG_BADCRES_12BIT_8S_4260US  (0x0580) // 8 x 12-bit bus samples averaged together
#define INA219_CONFIG_BADCRES_12BIT_16S_8510US (0x0600) // 16 x 12-bit bus samples averaged together
#define INA219_CONFIG_BADCRES_12BIT_32S_17MS   (0x0680) // 32 x 12-bit bus samples averaged together
#define INA219_CONFIG_BADCRES_12BIT_64S_34MS   (0x0700) // 64 x 12-bit bus samples averaged together
#define INA219_CONFIG_BADCRES_12BIT_128S_69MS  (0x0780) // 128 x 12-bit bus samples averaged together

#define INA219_CONFIG_SADCRES_9BIT_1S_84US     (0x0000) // 1个9位分流采样
#define INA219_CONFIG_SADCRES_10BIT_1S_148US   (0x0008) // 1个10位分流采样
#define INA219_CONFIG_SADCRES_11BIT_1S_276US   (0x0010) // 1个11位分流采样
#define INA219_CONFIG_SADCRES_12BIT_1S_532US   (0x0018) // 1个12位分流采样
#define INA219_CONFIG_SADCRES_12BIT_2S_1060US  (0x0048) // 2 x 12-bit shunt samples averaged together
#define INA219_CONFIG_SADCRES_12BIT_4S_2130US  (0x0050) // 4 x 12-bit shunt samples averaged together
#define INA219_CONFIG_SADCRES_12BIT_8S_4260US  (0x0058) // 8 x 12-bit shunt samples averaged together
#define INA219_CONFIG_SADCRES_12BIT_16S_8510US (0x0060) // 16 x 12-bit shunt samples averaged together
#define INA219_CONFIG_SADCRES_12BIT_32S_17MS   (0x0068) // 32 x 12-bit shunt samples averaged together
#define INA219_CONFIG_SADCRES_12BIT_64S_34MS   (0x0070) // 64 x 12-bit shunt samples averaged together
#define INA219_CONFIG_SADCRES_12BIT_128S_69MS  (0x0078) // 128 x 12-bit shunt samples averaged together
//
#define INA219_CONFIG_MODE_MASK                 (0x07)
#define INA219_CONFIG_MODE_POWERDOWN            0x00 /**< 断电模式 */
#define INA219_CONFIG_MODE_SVOLT_TRIGGERED      0x01 /**< 分流电压触发 */
#define INA219_CONFIG_MODE_BVOLT_TRIGGERED      0x02 /**< 总线电压触发 */
#define INA219_CONFIG_MODE_SANDBVOLT_TRIGGERED  0x03 /**< 分流和总线电压触发 */
#define INA219_CONFIG_MODE_ADCOFF               0x04 /**< ADC关闭 */
#define INA219_CONFIG_MODE_SVOLT_CONTINUOUS     0x05 /**< 分流电压连续 */
#define INA219_CONFIG_MODE_BVOLT_CONTINUOUS     0x06 /**< 总线电压连续 */
#define INA219_CONFIG_MODE_SANDBVOLT_CONTINUOUS 0x07

typedef struct
{
    I2C_HandleTypeDef *ina219_i2c;
    uint8_t Address;
} INA219_t;

enum BatteryState {
    Battery_START,
    Battery_OK,
    Battery_LOW
}; // 帮助健康检查功能充分诊断问题
bool isFirst;

uint16_t ina219_calibrationValue;
int16_t ina219_currentDivider_mA;
int16_t ina219_powerMultiplier_mW;

/*
 * 获取时间差（毫秒）
 * 返回两次调用之间的时间差
 */
int INA219_GetDeltaTime_ms();
/*
 * INA219初始化函数
 * @param ina219: INA219设备结构体指针
 * @param i2c: I2C句柄指针
 * @param Address: I2C地址
 * @return: 初始化成功返回1，失败返回0
 */
uint8_t INA219_Init(INA219_t *ina219, I2C_HandleTypeDef *i2c, uint8_t Address);
/*
 * 读取总线电压
 * @param ina219: INA219设备结构体指针
 * @return: 总线电压值（毫伏）
 */
uint16_t INA219_ReadBusVoltage(INA219_t *ina219);
/*
 * 读取电流值（毫安）
 * @param ina219: INA219设备结构体指针
 * @return: 电流值（毫安）
 */
int16_t INA219_ReadCurrent(INA219_t *ina219);
/*
 * 读取原始电流值
 * @param ina219: INA219设备结构体指针
 * @return: 原始电流值（16位有符号整数）
 */
int16_t INA219_ReadCurrent_raw(INA219_t *ina219);
/*
 * 读取分流电压
 * @param ina219: INA219设备结构体指针
 * @return: 分流电压值（毫伏）
 */
uint16_t INA219_ReadShuntVolage(INA219_t *ina219);
/*
 * 读取功率值
 * @param ina219: INA219设备结构体指针
 * @return: 功率值（毫瓦）
 */
uint16_t INA219_ReadPower(INA219_t *ina219);
/*
 * 计算电池剩余电量百分比
 * @param ina219: INA219设备结构体指针
 * @param batteryMax: 电池最大电压（毫伏）
 * @param batteryMin: 电池最小电压（毫伏）
 * @return: 电池剩余电量百分比
 */
float INA219_GetBatteryLife(INA219_t *ina219, float batteryMax, float batteryMin);
/*
 * 获取平均功率值
 * @param ina219: INA219设备结构体指针
 * @return: 平均功率值（毫瓦）
 */
float INA219_GetAVGMiliWatt(INA219_t *ina219);
/*
 * 获取单位时间内的功率消耗
 * @param ina219: INA219设备结构体指针
 * @return: 功率消耗（毫瓦秒）
 */
float INA219_GetMiliWattsDeltaTime(INA219_t *ina219);
/*
 * 获取总功耗
 * @param ina219: INA219设备结构体指针
 * @return: 累计总功耗（毫瓦秒）
 */
float INA219_GetTotalPowerUsed(INA219_t *ina219);
/*
 * 电池健康检查
 * @param ina219: INA219设备结构体指针
 * @param batteryPercentageThreshold: 电池电量阈值百分比
 * @param batteryPercentage: 当前电池电量百分比
 * @return: 电池状态枚举值
 */
enum BatteryState INA219_HealthCheck(INA219_t *ina219, float batteryPercentageThreshold, float batteryPercentage);
/*
 * 重置INA219设备
 * @param ina219: INA219设备结构体指针
 */
void INA219_Reset(INA219_t *ina219);
/*
 * 设置校准值
 * @param ina219: INA219设备结构体指针
 * @param CalibrationData: 校准数据
 */
void INA219_setCalibration(INA219_t *ina219, uint16_t CalibrationData);
/*
 * 获取配置值
 * @param ina219: INA219设备结构体指针
 * @return: 当前配置值
 */
uint16_t INA219_getConfig(INA219_t *ina219);
/*
 * 设置配置值
 * @param ina219: INA219设备结构体指针
 * @param Config: 配置值
 */
void INA219_setConfig(INA219_t *ina219, uint16_t Config);
/*
 * 设置为32V 2A量程校准
 * @param ina219: INA219设备结构体指针
 */
void INA219_setCalibration_32V_2A(INA219_t *ina219);
/*
 * 设置为32V 1A量程校准
 * @param ina219: INA219设备结构体指针
 */
void INA219_setCalibration_32V_1A(INA219_t *ina219);
/*
 * 设置为16V 400mA量程校准
 * @param ina219: INA219设备结构体指针
 */
void INA219_setCalibration_16V_400mA(INA219_t *ina219);
/*
 * 设置功耗模式
 * @param ina219: INA219设备结构体指针
 * @param Mode: 功耗模式
 */
void INA219_setPowerMode(INA219_t *ina219, uint8_t Mode);
/*
 * 读取16位寄存器值
 * @param ina219: INA219设备结构体指针
 * @param Register: 寄存器地址
 * @return: 16位寄存器值
 */
uint16_t Read16(INA219_t *ina219, uint8_t Register);
/*
 * 写入16位寄存器值
 * @param ina219: INA219设备结构体指针
 * @param Register: 寄存器地址
 * @param Value: 要写入的值
 * @return: HAL状态值
 */
HAL_StatusTypeDef Write16(INA219_t *ina219, uint8_t Register, uint16_t Value);

#endif /* INC_INA219_H_ */
