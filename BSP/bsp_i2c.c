#include "bsp_i2c.h"
#include "main.h"
enum BatteryState batteryState;

/*
 * @brief:		从INA219传感器读取寄存器值
 * @param:		设备结构体指针，例如: (&ina219)
 * @param:		寄存器地址（十六进制）
 * @retval:		16位无符号整数，表示寄存器内容
 */
uint16_t Read16(INA219_t *ina219, uint8_t Register)
{
    uint8_t Value[2];

    HAL_I2C_Mem_Read(ina219->ina219_i2c, (INA219_ADDRESS << 1), Register, 1, Value, 2, 1000);

    return ((Value[0] << 8) | Value[1]);
}

/*
 * @brief:		Write to a register on the IN219 sensor.
 * @param:		Pointer to the device object that was made from the struct. EX:  (&ina219)
 * @param:		Register address in hexadecimal
 * @param:		16 bit integer in hexadecimal that is the value you want to write to the register.
 * @retval:		HAL_StatusTypeDef, this will include an enum value representing
 * 				if the I2C transmission was successful or not.
 * 				typedef enum
                {
                  HAL_OK       = 0x00U,
                  HAL_ERROR    = 0x01U,
                  HAL_BUSY     = 0x02U,
                  HAL_TIMEOUT  = 0x03U
                } HAL_StatusTypeDef;
 */
HAL_StatusTypeDef Write16(INA219_t *ina219, uint8_t Register, uint16_t Value)
{
    uint8_t addr[2];
    addr[0] = (Value >> 8) & 0xff; // 高字节
    addr[1] = (Value >> 0) & 0xff; // 低字节
    return HAL_I2C_Mem_Write(ina219->ina219_i2c, (INA219_ADDRESS << 1), Register, 1, (uint8_t *)addr, 2, 1000);
}

/*
 * @brief: 		读取电池电压
 * @param:		设备结构体指针，例如: (&ina219)
 * @retval:		返回电压值（毫伏）
 */
uint16_t INA219_ReadBusVoltage(INA219_t *ina219)
{
    uint16_t result = Read16(ina219, INA219_REG_BUSVOLTAGE);

    return ((result >> 3) * 4);
}

/*
 *  @brief:	  	获取原始电流值（16位有符号整数，范围±32767）
 *  @param:		设备结构体指针，例如: (&ina219)
 *  @retval:	原始电流读数
 */
int16_t INA219_ReadCurrent_raw(INA219_t *ina219)
{
    int16_t result = Read16(ina219, INA219_REG_CURRENT);

    return (result);
}

/*
 * @brief:  	获取电流值（毫安），考虑配置设置和电流LSB
 * @param:		设备结构体指针，例如: (&ina219)
 * @return: 	转换后的电流读数（毫安）
 */
int16_t INA219_ReadCurrent(INA219_t *ina219)
{
    int16_t result = INA219_ReadCurrent_raw(ina219);

    return (result / ina219_currentDivider_mA);
}

/*
 * @brief: 		读取分流电压
 * @param:		设备结构体指针，例如: (&ina219)
 * @retval:		返回分流电压值（毫伏）。该值表示电源电压与分流电阻后总线电压之间的差值
 */
uint16_t INA219_ReadShuntVolage(INA219_t *ina219)
{
    uint16_t result = Read16(ina219, INA219_REG_SHUNTVOLTAGE);

    return (result * 0.01);
}
/*
 * @brief: 	读取功率寄存器并乘以功率乘数。功率乘数在校准函数中初始化
 * @param:	设备结构体指针，例如: (&ina219)
 * @retval:	返回功率值（毫瓦）
 */
uint16_t INA219_ReadPower(INA219_t *ina219)
{
    uint16_t result = Read16(ina219, INA219_REG_POWER);
    result = result * ina219_powerMultiplier_mW; // 功率等于功率寄存器乘以功率LSB（功率乘数）
    return (result);
}

/*
 * @brief:		根据最小值和最大值将当前电压转换为百分比，提供设备剩余电池寿命参考
 * @param:	<对象指针> <最大电压值（毫伏）> <最小电压值（毫伏）>
 * @retval: 	百分比浮点值
 * @example: 	GetBatteryLife(&ina219, 6000, 4000)
 * 				返回 75.02%
 */
float INA219_GetBatteryLife(INA219_t *ina219, float batteryMax, float batteryMin)
{
    float percentageLife = 0.0f;
    uint16_t vbus = INA219_ReadBusVoltage(ina219);
    percentageLife = (vbus - batteryMin) / (batteryMax - batteryMin);
    if (percentageLife >= 0)
    {
        return percentageLife * 100;
    }
    else
    {
        return 0.0f;
    }
}

/*
 * @brief: 获取时间差（毫秒），即上次调用此函数与现在的时间差
 */
int lastTime, deltaTime, now;
int INA219_GetDeltaTime_ms()
{
    int now = HAL_GetTick();
    deltaTime = now - lastTime;
    lastTime = now;

    return deltaTime;
}

/*
 * @brief:		累计系统开机以来的所有功耗。通过每次调用此函数时累加INA219_GetMiliWattsDeltaTime的采样值实现
 * 				返回累计的总功耗（毫瓦秒）
 */
float totalEnergy;
float INA219_GetTotalPowerUsed(INA219_t *ina219)
{
    float sample = INA219_GetMiliWattsDeltaTime(ina219); // 由于某些原因数值很小，因此乘以1000得到实际数值
    totalEnergy += (sample * 1000);
    return totalEnergy;
}
/*
 * @brief:		此函数的目的是提供每次调用或时间变化时的功耗（毫瓦）
 * @param:		设备结构体指针，例如: (&ina219)
 * @retval:		返回功耗值的浮点数（毫瓦秒）
 */
float INA219_GetMiliWattsDeltaTime(INA219_t *ina219)
{
    float energy = 0;
    energy = INA219_GetDeltaTime_ms() * INA219_ReadPower(ina219);
    return energy / 1000; // 将毫秒转换为秒
}

/*
 * @brief:		此函数的目的是提供平均功耗值（毫瓦）
 * @param:		设备结构体指针，例如: (&ina219)
 * @retval:		返回平均功耗值的浮点数（毫瓦）
 */
float sample[10]; // 可以设置为任意数值。记住采样数量越大，达到准确所需时间越长
int index = 0;
float INA219_GetAVGMiliWatt(INA219_t *ina219)
{
    // Energy = Power * Time
    float energy = 0;
    if (!isFirst)
    {
        isFirst = true;
        sample[0] = INA219_ReadPower(ina219);
        index = 1;
    }
    else
    {
        if (index != 10)
        {
            sample[index] = INA219_ReadPower(ina219);
            index++;
        }
        else
        {
            index = 0;
            sample[index] = INA219_ReadPower(ina219);
        }
    }
    for (int i = 0; i < (sizeof(sample) / sizeof(sample[0])); i++)
    {
        energy += sample[i];
    }
    energy = energy / (sizeof(sample) / sizeof(sample[0]));

    return energy;
}

/*
 * @brief:		此函数的目的是确保电池按我们的规范工作。如果在此检查中发现差异
 * 				我们将更新电池状态以提醒主函数采取相应措施
 * @param:		设备结构体指针，例如: (&ina219)
 * @param:		表示"低电量"状态的电池寿命百分比阈值的浮点值
 * @param:		表示当前电池寿命百分比的浮点值
 * @retval:		返回表示电池状态的枚举值。这告诉调用健康检查函数的程序
 * 				电池的当前状态以及是否已进入"低电量"状态，以便程序可以采取适当措施
 */
enum BatteryState INA219_HealthCheck(INA219_t *ina219, float batteryPercentageThreshold, float batteryPercentage)
{
    switch (batteryState)
    {
    case (Battery_START):
        /* 在此处添加启动功能 */
        batteryState = Battery_OK;
        break;
    case (Battery_OK):
        /* 在此处添加电池正常状态功能 */
        if (batteryPercentage > batteryPercentageThreshold) // 电池寿命是否低于给定阈值？
        {
            batteryState = Battery_OK;
        }
        else
        {
            batteryState = Battery_LOW;
        }
        break;
    case (Battery_LOW):
        /* 在此处添加电池低电量状态功能 */
        if (batteryPercentage > batteryPercentageThreshold) // 电池寿命是否低于给定阈值？
        {
            batteryState = Battery_OK;
        }
        else
        {
            batteryState = Battery_LOW;
        }
        break;
    default:
        /*
         * 如果程序遇到错误或超出预期值，将进入此处
         * 可根据需要添加功能
         */
        batteryState = Battery_START;
        break;
    }
    return batteryState;
}

void INA219_Reset(INA219_t *ina219)
{
    Write16(ina219, INA219_REG_CONFIG, INA219_CONFIG_RESET);
    HAL_Delay(1);
}

void INA219_setCalibration(INA219_t *ina219, uint16_t CalibrationData)
{
    Write16(ina219, INA219_REG_CALIBRATION, CalibrationData);
}

uint16_t INA219_getConfig(INA219_t *ina219)
{
    uint16_t result = Read16(ina219, INA219_REG_CONFIG);
    return result;
}

void INA219_setConfig(INA219_t *ina219, uint16_t Config)
{
    Write16(ina219, INA219_REG_CONFIG, Config);
}

void INA219_setCalibration_32V_2A(INA219_t *ina219)
{
    uint16_t config = INA219_CONFIG_BVOLTAGERANGE_32V |
                      INA219_CONFIG_GAIN_8_320MV | INA219_CONFIG_BADCRES_12BIT |
                      INA219_CONFIG_SADCRES_12BIT_1S_532US |
                      INA219_CONFIG_MODE_SANDBVOLT_CONTINUOUS;

    ina219_calibrationValue = 4096;
    ina219_currentDivider_mA = 10; // 电流LSB = 每位100uA (1000/100 = 10)
    ina219_powerMultiplier_mW = 2; // 功率LSB = 每位1mW (2/1)

    INA219_setCalibration(ina219, ina219_calibrationValue);
    INA219_setConfig(ina219, config);
}

void INA219_setCalibration_32V_1A(INA219_t *ina219)
{
    uint16_t config = INA219_CONFIG_BVOLTAGERANGE_32V |
                      INA219_CONFIG_GAIN_8_320MV | INA219_CONFIG_BADCRES_12BIT |
                      INA219_CONFIG_SADCRES_12BIT_1S_532US |
                      INA219_CONFIG_MODE_SANDBVOLT_CONTINUOUS;

    ina219_calibrationValue = 10240;
    ina219_currentDivider_mA = 25;    // 电流LSB = 每位40uA (1000/40 = 25)
    ina219_powerMultiplier_mW = 0.8f; // 功率LSB = 每位800uW

    INA219_setCalibration(ina219, ina219_calibrationValue);
    INA219_setConfig(ina219, config);
}

void INA219_setCalibration_16V_400mA(INA219_t *ina219)
{
    uint16_t config = INA219_CONFIG_BVOLTAGERANGE_16V |
                      INA219_CONFIG_GAIN_1_40MV | INA219_CONFIG_BADCRES_12BIT |
                      INA219_CONFIG_SADCRES_12BIT_1S_532US |
                      INA219_CONFIG_MODE_SANDBVOLT_CONTINUOUS;

    ina219_calibrationValue = 8192;
    ina219_currentDivider_mA = 20;    // 电流LSB = 每位50uA (1000/50 = 20)
    ina219_powerMultiplier_mW = 1.0f; // 功率LSB = 每位1mW

    INA219_setCalibration(ina219, ina219_calibrationValue);
    INA219_setConfig(ina219, config);
}

void INA219_setPowerMode(INA219_t *ina219, uint8_t Mode)
{
    uint16_t config = INA219_getConfig(ina219);

    switch (Mode)
    {
    case INA219_CONFIG_MODE_POWERDOWN:
        config = (config & ~INA219_CONFIG_MODE_MASK) | (INA219_CONFIG_MODE_POWERDOWN & INA219_CONFIG_MODE_MASK);
        INA219_setConfig(ina219, config);
        break;

    case INA219_CONFIG_MODE_SANDBVOLT_TRIGGERED:
        config = (config & ~INA219_CONFIG_MODE_MASK) | (INA219_CONFIG_MODE_SANDBVOLT_TRIGGERED & INA219_CONFIG_MODE_MASK);
        INA219_setConfig(ina219, config);
        break;

    case INA219_CONFIG_MODE_SANDBVOLT_CONTINUOUS:
        config = (config & ~INA219_CONFIG_MODE_MASK) | (INA219_CONFIG_MODE_SANDBVOLT_CONTINUOUS & INA219_CONFIG_MODE_MASK);
        INA219_setConfig(ina219, config);
        break;

    case INA219_CONFIG_MODE_ADCOFF:
        config = (config & ~INA219_CONFIG_MODE_MASK) | (INA219_CONFIG_MODE_ADCOFF & INA219_CONFIG_MODE_MASK);
        INA219_setConfig(ina219, config);
        break;
    }
}

uint8_t INA219_Init(INA219_t *ina219, I2C_HandleTypeDef *i2c, uint8_t Address)
{
    isFirst = false; // 设置INA219_GetMiliWattMinutes使用的全局变量
    ina219->ina219_i2c = i2c;
    ina219->Address = Address;

    ina219_currentDivider_mA = 0;
    ina219_powerMultiplier_mW = 0;

    uint8_t ina219_isReady = HAL_I2C_IsDeviceReady(i2c, (Address << 1), 3, 2);

    if (ina219_isReady == HAL_OK)
    {
        // 初始化状态机
        // 参数0.0f和1.0f仅用于调用健康检查函数
        // 可根据需要修改这些值。此函数应在主函数中轮询调用
        batteryState = Battery_START; // 进入起始位置
        INA219_HealthCheck(ina219, 0.0f, 1.0f);
        INA219_Reset(ina219);
        INA219_setCalibration_32V_2A(ina219);

        return 1;
    }

    else
    {
        return 0;
    }
}
