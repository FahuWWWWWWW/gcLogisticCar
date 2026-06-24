#include "bsp_vl53l0x.h"
#include "bsp_delay.h"
#include "main.h"
#include "gpio.h"
#include <string.h>

extern volatile uint32_t g_vl53_regs[8];

#define ADDRESS_DEFAULT 0x29

/* ===== Bitbang I2C on PB6(SCL) / PB7(SDA), ~100 kHz ===== */
#define BB_SCL          GPIO_PIN_6
#define BB_SDA          GPIO_PIN_7
#define BB_PORT         GPIOB
#define BB_DELAY        500
#define BB_SCL_TIMEOUT  2000000UL

static void bb_delay(void) { volatile uint32_t d = BB_DELAY; while (d--); }

static bool bb_scl_release(void) {
    HAL_GPIO_WritePin(BB_PORT, BB_SCL, GPIO_PIN_SET);
    volatile uint32_t tout = BB_SCL_TIMEOUT;
    while ((HAL_GPIO_ReadPin(BB_PORT, BB_SCL) == GPIO_PIN_RESET) && (--tout));
    return (tout != 0);
}

static bool bb_start(void) {
    HAL_GPIO_WritePin(BB_PORT, BB_SDA, GPIO_PIN_SET);
    if (!bb_scl_release()) return false;
    bb_delay();
    HAL_GPIO_WritePin(BB_PORT, BB_SDA, GPIO_PIN_RESET);
    bb_delay();
    HAL_GPIO_WritePin(BB_PORT, BB_SCL, GPIO_PIN_RESET);
    bb_delay();
    return true;
}

static bool bb_stop(void) {
    HAL_GPIO_WritePin(BB_PORT, BB_SDA, GPIO_PIN_RESET);
    bb_delay();
    if (!bb_scl_release()) return false;
    bb_delay();
    HAL_GPIO_WritePin(BB_PORT, BB_SDA, GPIO_PIN_SET);
    bb_delay();
    return true;
}

static bool bb_write_byte(uint8_t data) {
    for (int i = 0; i < 8; i++) {
        HAL_GPIO_WritePin(BB_PORT, BB_SDA, (data & 0x80) ? GPIO_PIN_SET : GPIO_PIN_RESET);
        data <<= 1;  bb_delay();
        if (!bb_scl_release()) return false;
        bb_delay();
        HAL_GPIO_WritePin(BB_PORT, BB_SCL, GPIO_PIN_RESET);
        bb_delay();
    }
    HAL_GPIO_WritePin(BB_PORT, BB_SDA, GPIO_PIN_SET);
    bb_delay();
    if (!bb_scl_release()) return false;
    bb_delay();
    bool ack = (HAL_GPIO_ReadPin(BB_PORT, BB_SDA) == GPIO_PIN_RESET);
    HAL_GPIO_WritePin(BB_PORT, BB_SCL, GPIO_PIN_RESET);
    bb_delay();
    return ack;
}

static bool bb_read_byte(uint8_t *out, bool nack) {
    uint8_t data = 0;
    HAL_GPIO_WritePin(BB_PORT, BB_SDA, GPIO_PIN_SET);
    for (int i = 0; i < 8; i++) {
        data <<= 1;  bb_delay();
        if (!bb_scl_release()) return false;
        bb_delay();
        if (HAL_GPIO_ReadPin(BB_PORT, BB_SDA) == GPIO_PIN_SET) data |= 1;
        HAL_GPIO_WritePin(BB_PORT, BB_SCL, GPIO_PIN_RESET);
        bb_delay();
    }
    HAL_GPIO_WritePin(BB_PORT, BB_SDA, nack ? GPIO_PIN_SET : GPIO_PIN_RESET);
    bb_delay();
    if (!bb_scl_release()) return false;
    bb_delay();
    HAL_GPIO_WritePin(BB_PORT, BB_SCL, GPIO_PIN_RESET);
    bb_delay();
    HAL_GPIO_WritePin(BB_PORT, BB_SDA, GPIO_PIN_SET);
    *out = data;
    return true;
}

static bool i2c_write_bytes(uint8_t addr_7bit, uint8_t reg, const uint8_t *data, uint8_t len) {
    uint8_t addr = (uint8_t)(addr_7bit << 1);
    if (!bb_start()) return false;
    if (!bb_write_byte(addr)) { bb_stop(); return false; }
    if (!bb_write_byte(reg))  { bb_stop(); return false; }
    for (uint8_t i = 0; i < len; i++)
        if (!bb_write_byte(data[i])) { bb_stop(); return false; }
    if (!bb_stop()) return false;
    return true;
}

static bool i2c_read_bytes(uint8_t addr_7bit, uint8_t reg, uint8_t *buf, uint8_t len) {
    if (len == 0) return false;
    uint8_t addr = (uint8_t)(addr_7bit << 1);
    if (!bb_start()) return false;
    if (!bb_write_byte(addr))     { bb_stop(); return false; }
    if (!bb_write_byte(reg))      { bb_stop(); return false; }
    if (!bb_start())              { bb_stop(); return false; }
    if (!bb_write_byte(addr | 1)) { bb_stop(); return false; }
    for (uint8_t i = 0; i < len; i++) {
        if (!bb_read_byte(&buf[i], i == (len - 1))) { bb_stop(); return false; }
    }
    if (!bb_stop()) return false;
    return true;
}

static void i2c_bitbang_init(void) {
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    __DSB();
    GPIOB->MODER = (GPIOB->MODER & ~(GPIO_MODER_MODER6 | GPIO_MODER_MODER7))
                   | (GPIO_MODER_MODER6_0 | GPIO_MODER_MODER7_0);
    GPIOB->OTYPER |= (GPIO_OTYPER_OT_6 | GPIO_OTYPER_OT_7);
    GPIOB->PUPDR   = (GPIOB->PUPDR & ~(GPIO_PUPDR_PUPDR6 | GPIO_PUPDR_PUPDR7))
                     | (GPIO_PUPDR_PUPDR6_0 | GPIO_PUPDR_PUPDR7_0);
    GPIOB->OSPEEDR |= (GPIO_OSPEEDER_OSPEEDR6 | GPIO_OSPEEDER_OSPEEDR7);
    GPIOB->BSRR = GPIO_BSRR_BS_6 | GPIO_BSRR_BS_7;
    bb_delay();
}

/* ===== Pololu VL53L0X driver port ===== */

enum regAddr {
    SYSRANGE_START                              = 0x00,
    SYSTEM_THRESH_HIGH                          = 0x0C,
    SYSTEM_THRESH_LOW                           = 0x0E,
    SYSTEM_SEQUENCE_CONFIG                      = 0x01,
    SYSTEM_RANGE_CONFIG                         = 0x09,
    SYSTEM_INTERMEASUREMENT_PERIOD              = 0x04,
    SYSTEM_INTERRUPT_CONFIG_GPIO                = 0x0A,
    GPIO_HV_MUX_ACTIVE_HIGH                     = 0x84,
    SYSTEM_INTERRUPT_CLEAR                      = 0x0B,
    RESULT_INTERRUPT_STATUS                     = 0x13,
    RESULT_RANGE_STATUS                         = 0x14,
    RESULT_CORE_AMBIENT_WINDOW_EVENTS_RTN       = 0xBC,
    RESULT_CORE_RANGING_TOTAL_EVENTS_RTN        = 0xC0,
    RESULT_CORE_AMBIENT_WINDOW_EVENTS_REF       = 0xD0,
    RESULT_CORE_RANGING_TOTAL_EVENTS_REF        = 0xD4,
    RESULT_PEAK_SIGNAL_RATE_REF                 = 0xB6,
    ALGO_PART_TO_PART_RANGE_OFFSET_MM           = 0x28,
    I2C_SLAVE_DEVICE_ADDRESS                    = 0x8A,
    MSRC_CONFIG_CONTROL                         = 0x60,
    PRE_RANGE_CONFIG_MIN_SNR                    = 0x27,
    PRE_RANGE_CONFIG_VALID_PHASE_LOW            = 0x56,
    PRE_RANGE_CONFIG_VALID_PHASE_HIGH           = 0x57,
    PRE_RANGE_MIN_COUNT_RATE_RTN_LIMIT          = 0x64,
    FINAL_RANGE_CONFIG_MIN_SNR                  = 0x67,
    FINAL_RANGE_CONFIG_VALID_PHASE_LOW          = 0x47,
    FINAL_RANGE_CONFIG_VALID_PHASE_HIGH         = 0x48,
    FINAL_RANGE_CONFIG_MIN_COUNT_RATE_RTN_LIMIT = 0x44,
    PRE_RANGE_CONFIG_SIGMA_THRESH_HI            = 0x61,
    PRE_RANGE_CONFIG_SIGMA_THRESH_LO            = 0x62,
    PRE_RANGE_CONFIG_VCSEL_PERIOD               = 0x50,
    PRE_RANGE_CONFIG_TIMEOUT_MACROP_HI          = 0x51,
    PRE_RANGE_CONFIG_TIMEOUT_MACROP_LO          = 0x52,
    SYSTEM_HISTOGRAM_BIN                        = 0x81,
    HISTOGRAM_CONFIG_INITIAL_PHASE_SELECT       = 0x33,
    HISTOGRAM_CONFIG_READOUT_CTRL               = 0x55,
    FINAL_RANGE_CONFIG_VCSEL_PERIOD             = 0x70,
    FINAL_RANGE_CONFIG_TIMEOUT_MACROP_HI        = 0x71,
    FINAL_RANGE_CONFIG_TIMEOUT_MACROP_LO        = 0x72,
    CROSSTALK_COMPENSATION_PEAK_RATE_MCPS       = 0x20,
    MSRC_CONFIG_TIMEOUT_MACROP                  = 0x46,
    SOFT_RESET_GO2_SOFT_RESET_N                 = 0xBF,
    IDENTIFICATION_MODEL_ID                     = 0xC0,
    IDENTIFICATION_REVISION_ID                  = 0xC2,
    OSC_CALIBRATE_VAL                           = 0xF8,
    GLOBAL_CONFIG_VCSEL_WIDTH                   = 0x32,
    GLOBAL_CONFIG_SPAD_ENABLES_REF_0            = 0xB0,
    GLOBAL_CONFIG_SPAD_ENABLES_REF_1            = 0xB1,
    GLOBAL_CONFIG_SPAD_ENABLES_REF_2            = 0xB2,
    GLOBAL_CONFIG_SPAD_ENABLES_REF_3            = 0xB3,
    GLOBAL_CONFIG_SPAD_ENABLES_REF_4            = 0xB4,
    GLOBAL_CONFIG_SPAD_ENABLES_REF_5            = 0xB5,
    GLOBAL_CONFIG_REF_EN_START_SELECT           = 0xB6,
    DYNAMIC_SPAD_NUM_REQUESTED_REF_SPAD         = 0x4E,
    DYNAMIC_SPAD_REF_EN_START_OFFSET            = 0x4F,
    POWER_MANAGEMENT_GO1_POWER_FORCE            = 0x80,
    VHV_CONFIG_PAD_SCL_SDA__EXTSUP_HV           = 0x89,
    ALGO_PHASECAL_LIM                           = 0x30,
    ALGO_PHASECAL_CONFIG_TIMEOUT                = 0x30,
};

#define decodeVcselPeriod(reg_val)      (((reg_val) + 1) << 1)
#define encodeVcselPeriod(period_pclks) (((period_pclks) >> 1) - 1)
#define calcMacroPeriod(vcsel_period_pclks) ((((uint32_t)2304 * (vcsel_period_pclks) * 1655) + 500) / 1000)

struct SequenceStepEnables {
    bool tcc, msrc, dss, pre_range, final_range;
};

struct SequenceStepTimeouts {
    uint16_t pre_range_vcsel_period_pclks, final_range_vcsel_period_pclks;
    uint16_t msrc_dss_tcc_mclks, pre_range_mclks, final_range_mclks;
    uint32_t msrc_dss_tcc_us,    pre_range_us,    final_range_us;
};

static uint8_t  sensor_address;
static uint16_t io_timeout;
static uint16_t timeout_start_ms;
static bool     did_timeout;
static uint8_t  stop_variable;
static uint32_t measurement_timing_budget_us;

static uint8_t readReg(uint8_t reg) {
    uint8_t value = 0;
    i2c_read_bytes(sensor_address, reg, &value, 1);
    return value;
}

static void writeReg(uint8_t reg, uint8_t value) {
    i2c_write_bytes(sensor_address, reg, &value, 1);
}

static void writeReg16Bit(uint8_t reg, uint16_t value) {
    uint8_t buf[2] = { (uint8_t)(value >> 8), (uint8_t)(value & 0xFF) };
    i2c_write_bytes(sensor_address, reg, buf, 2);
}

static void writeReg32Bit(uint8_t reg, uint32_t value) {
    uint8_t buf[4] = {
        (uint8_t)(value >> 24), (uint8_t)(value >> 16),
        (uint8_t)(value >>  8), (uint8_t)(value)
    };
    i2c_write_bytes(sensor_address, reg, buf, 4);
}

static uint16_t readReg16Bit(uint8_t reg) {
    uint8_t buf[2];
    i2c_read_bytes(sensor_address, reg, buf, 2);
    return ((uint16_t)buf[0] << 8) | buf[1];
}

static void writeMulti(uint8_t reg, const uint8_t *src, uint8_t count) {
    i2c_write_bytes(sensor_address, reg, src, count);
}

static void readMulti(uint8_t reg, uint8_t *dst, uint8_t count) {
    i2c_read_bytes(sensor_address, reg, dst, count);
}

static void startTimeout(void) { timeout_start_ms = (uint16_t)HAL_GetTick(); }
static bool checkTimeoutExpired(void) {
    return (io_timeout > 0 && ((uint16_t)(HAL_GetTick() - timeout_start_ms) > io_timeout));
}

static uint16_t decodeTimeout(uint16_t reg_val) {
    return (uint16_t)((reg_val & 0x00FF) << ((reg_val & 0xFF00) >> 8)) + 1;
}

static uint16_t encodeTimeout(uint32_t timeout_mclks) {
    uint32_t ls_byte = 0;
    uint16_t ms_byte = 0;
    if (timeout_mclks > 0) {
        ls_byte = timeout_mclks - 1;
        while ((ls_byte & 0xFFFFFF00) > 0) {
            ls_byte >>= 1;
            ms_byte++;
        }
        return (uint16_t)((ms_byte << 8) | (ls_byte & 0xFF));
    }
    return 0;
}

static uint32_t timeoutMclksToMicroseconds(uint16_t timeout_period_mclks, uint8_t vcsel_period_pclks) {
    uint32_t macro_period_ns = calcMacroPeriod(vcsel_period_pclks);
    return ((timeout_period_mclks * macro_period_ns) + 500) / 1000;
}

static uint32_t timeoutMicrosecondsToMclks(uint32_t timeout_period_us, uint8_t vcsel_period_pclks) {
    uint32_t macro_period_ns = calcMacroPeriod(vcsel_period_pclks);
    return (((timeout_period_us * 1000) + (macro_period_ns / 2)) / macro_period_ns);
}

static void getSequenceStepEnables(struct SequenceStepEnables *enables) {
    uint8_t sequence_config = readReg(SYSTEM_SEQUENCE_CONFIG);
    enables->tcc         = (sequence_config >> 4) & 0x1;
    enables->dss         = (sequence_config >> 3) & 0x1;
    enables->msrc        = (sequence_config >> 2) & 0x1;
    enables->pre_range   = (sequence_config >> 6) & 0x1;
    enables->final_range = (sequence_config >> 7) & 0x1;
}

static void getSequenceStepTimeouts(struct SequenceStepEnables const *enables, struct SequenceStepTimeouts *timeouts) {
    timeouts->pre_range_vcsel_period_pclks = decodeVcselPeriod(readReg(PRE_RANGE_CONFIG_VCSEL_PERIOD));
    timeouts->msrc_dss_tcc_mclks = readReg(MSRC_CONFIG_TIMEOUT_MACROP) + 1;
    timeouts->msrc_dss_tcc_us = timeoutMclksToMicroseconds(timeouts->msrc_dss_tcc_mclks, timeouts->pre_range_vcsel_period_pclks);
    timeouts->pre_range_mclks = decodeTimeout(readReg16Bit(PRE_RANGE_CONFIG_TIMEOUT_MACROP_HI));
    timeouts->pre_range_us = timeoutMclksToMicroseconds(timeouts->pre_range_mclks, timeouts->pre_range_vcsel_period_pclks);
    timeouts->final_range_vcsel_period_pclks = decodeVcselPeriod(readReg(FINAL_RANGE_CONFIG_VCSEL_PERIOD));
    timeouts->final_range_mclks = decodeTimeout(readReg16Bit(FINAL_RANGE_CONFIG_TIMEOUT_MACROP_HI));
    if (enables->pre_range) timeouts->final_range_mclks -= timeouts->pre_range_mclks;
    timeouts->final_range_us = timeoutMclksToMicroseconds(timeouts->final_range_mclks, timeouts->final_range_vcsel_period_pclks);
}

static bool setSignalRateLimit(float limit_Mcps) {
    if (limit_Mcps < 0 || limit_Mcps > 511.99f) return false;
    writeReg16Bit(FINAL_RANGE_CONFIG_MIN_COUNT_RATE_RTN_LIMIT, (uint16_t)(limit_Mcps * (1 << 7)));
    return true;
}

static bool setMeasurementTimingBudget(uint32_t budget_us) {
    struct SequenceStepEnables enables;
    struct SequenceStepTimeouts timeouts;
    uint16_t const StartOverhead     = 1910;
    uint16_t const EndOverhead        = 960;
    uint16_t const MsrcOverhead       = 660;
    uint16_t const TccOverhead        = 590;
    uint16_t const DssOverhead        = 690;
    uint16_t const PreRangeOverhead   = 660;
    uint16_t const FinalRangeOverhead = 550;

    uint32_t used_budget_us = StartOverhead + EndOverhead;
    getSequenceStepEnables(&enables);
    getSequenceStepTimeouts(&enables, &timeouts);

    if (enables.tcc) used_budget_us += (timeouts.msrc_dss_tcc_us + TccOverhead);
    if (enables.dss) used_budget_us += 2 * (timeouts.msrc_dss_tcc_us + DssOverhead);
    else if (enables.msrc) used_budget_us += (timeouts.msrc_dss_tcc_us + MsrcOverhead);
    if (enables.pre_range) used_budget_us += (timeouts.pre_range_us + PreRangeOverhead);

    if (enables.final_range) {
        used_budget_us += FinalRangeOverhead;
        if (used_budget_us > budget_us) return false;
        uint32_t final_range_timeout_us = budget_us - used_budget_us;
        uint32_t final_range_timeout_mclks = timeoutMicrosecondsToMclks(final_range_timeout_us, timeouts.final_range_vcsel_period_pclks);
        if (enables.pre_range) final_range_timeout_mclks += timeouts.pre_range_mclks;
        writeReg16Bit(FINAL_RANGE_CONFIG_TIMEOUT_MACROP_HI, encodeTimeout(final_range_timeout_mclks));
        measurement_timing_budget_us = budget_us;
    }
    return true;
}

static uint32_t getMeasurementTimingBudget(void) {
    struct SequenceStepEnables enables;
    struct SequenceStepTimeouts timeouts;
    uint16_t const StartOverhead     = 1910;
    uint16_t const EndOverhead        = 960;
    uint16_t const MsrcOverhead       = 660;
    uint16_t const TccOverhead        = 590;
    uint16_t const DssOverhead        = 690;
    uint16_t const PreRangeOverhead   = 660;
    uint16_t const FinalRangeOverhead = 550;

    uint32_t budget_us = StartOverhead + EndOverhead;
    getSequenceStepEnables(&enables);
    getSequenceStepTimeouts(&enables, &timeouts);

    if (enables.tcc) budget_us += (timeouts.msrc_dss_tcc_us + TccOverhead);
    if (enables.dss) budget_us += 2 * (timeouts.msrc_dss_tcc_us + DssOverhead);
    else if (enables.msrc) budget_us += (timeouts.msrc_dss_tcc_us + MsrcOverhead);
    if (enables.pre_range) budget_us += (timeouts.pre_range_us + PreRangeOverhead);
    if (enables.final_range) budget_us += (timeouts.final_range_us + FinalRangeOverhead);

    measurement_timing_budget_us = budget_us;
    return budget_us;
}

static bool getSpadInfo(uint8_t *count, bool *type_is_aperture) {
    uint8_t tmp;
    writeReg(0x80, 0x01);
    writeReg(0xFF, 0x01);
    writeReg(0x00, 0x00);
    writeReg(0xFF, 0x06);
    writeReg(0x83, readReg(0x83) | 0x04);
    writeReg(0xFF, 0x07);
    writeReg(0x81, 0x01);
    writeReg(0x80, 0x01);
    writeReg(0x94, 0x6b);
    writeReg(0x83, 0x00);
    startTimeout();
    while (readReg(0x83) == 0x00) {
        if (checkTimeoutExpired()) return false;
    }
    writeReg(0x83, 0x01);
    tmp = readReg(0x92);
    *count = tmp & 0x7f;
    *type_is_aperture = (tmp >> 7) & 0x01;
    writeReg(0x81, 0x00);
    writeReg(0xFF, 0x06);
    writeReg(0x83, readReg(0x83) & ~0x04);
    writeReg(0xFF, 0x01);
    writeReg(0x00, 0x01);
    writeReg(0xFF, 0x00);
    writeReg(0x80, 0x00);
    return true;
}

static bool performSingleRefCalibration(uint8_t vhv_init_byte) {
    writeReg(SYSRANGE_START, 0x01 | vhv_init_byte);
    startTimeout();
    while ((readReg(RESULT_INTERRUPT_STATUS) & 0x07) == 0) {
        if (checkTimeoutExpired()) return false;
    }
    writeReg(SYSTEM_INTERRUPT_CLEAR, 0x01);
    writeReg(SYSRANGE_START, 0x00);
    return true;
}

static bool pololu_init(bool io_2v8) {
    if (readReg(IDENTIFICATION_MODEL_ID) != 0xEE) return false;

    if (io_2v8) {
        writeReg(VHV_CONFIG_PAD_SCL_SDA__EXTSUP_HV, readReg(VHV_CONFIG_PAD_SCL_SDA__EXTSUP_HV) | 0x01);
    }

    writeReg(0x88, 0x00);
    writeReg(0x80, 0x01);
    writeReg(0xFF, 0x01);
    writeReg(0x00, 0x00);
    stop_variable = readReg(0x91);
    writeReg(0x00, 0x01);
    writeReg(0xFF, 0x00);
    writeReg(0x80, 0x00);

    writeReg(MSRC_CONFIG_CONTROL, readReg(MSRC_CONFIG_CONTROL) | 0x12);
    setSignalRateLimit(0.25f);
    writeReg(SYSTEM_SEQUENCE_CONFIG, 0xFF);

    uint8_t spad_count;
    bool spad_type_is_aperture;
    if (!getSpadInfo(&spad_count, &spad_type_is_aperture)) return false;

    uint8_t ref_spad_map[6];
    readMulti(GLOBAL_CONFIG_SPAD_ENABLES_REF_0, ref_spad_map, 6);

    writeReg(0xFF, 0x01);
    writeReg(DYNAMIC_SPAD_REF_EN_START_OFFSET, 0x00);
    writeReg(DYNAMIC_SPAD_NUM_REQUESTED_REF_SPAD, 0x2C);
    writeReg(0xFF, 0x00);
    writeReg(GLOBAL_CONFIG_REF_EN_START_SELECT, 0xB4);

    uint8_t first_spad_to_enable = spad_type_is_aperture ? 12 : 0;
    uint8_t spads_enabled = 0;
    for (uint8_t i = 0; i < 48; i++) {
        if (i < first_spad_to_enable || spads_enabled == spad_count) {
            ref_spad_map[i / 8] &= ~(1 << (i % 8));
        } else if ((ref_spad_map[i / 8] >> (i % 8)) & 0x1) {
            spads_enabled++;
        }
    }
    writeMulti(GLOBAL_CONFIG_SPAD_ENABLES_REF_0, ref_spad_map, 6);

    writeReg(0xFF, 0x01);
    writeReg(0x00, 0x00);
    writeReg(0xFF, 0x00);
    writeReg(0x09, 0x00);
    writeReg(0x10, 0x00);
    writeReg(0x11, 0x00);
    writeReg(0x24, 0x01);
    writeReg(0x25, 0xFF);
    writeReg(0x75, 0x00);
    writeReg(0xFF, 0x01);
    writeReg(0x4E, 0x2C);
    writeReg(0x48, 0x00);
    writeReg(0x30, 0x20);
    writeReg(0xFF, 0x00);
    writeReg(0x30, 0x09);
    writeReg(0x54, 0x00);
    writeReg(0x31, 0x04);
    writeReg(0x32, 0x03);
    writeReg(0x40, 0x83);
    writeReg(0x46, 0x25);
    writeReg(0x60, 0x00);
    writeReg(0x27, 0x00);
    writeReg(0x50, 0x06);
    writeReg(0x51, 0x00);
    writeReg(0x52, 0x96);
    writeReg(0x56, 0x08);
    writeReg(0x57, 0x30);
    writeReg(0x61, 0x00);
    writeReg(0x62, 0x00);
    writeReg(0x64, 0x00);
    writeReg(0x65, 0x00);
    writeReg(0x66, 0xA0);
    writeReg(0xFF, 0x01);
    writeReg(0x22, 0x32);
    writeReg(0x47, 0x14);
    writeReg(0x49, 0xFF);
    writeReg(0x4A, 0x00);
    writeReg(0xFF, 0x00);
    writeReg(0x7A, 0x0A);
    writeReg(0x7B, 0x00);
    writeReg(0x78, 0x21);
    writeReg(0xFF, 0x01);
    writeReg(0x23, 0x34);
    writeReg(0x42, 0x00);
    writeReg(0x44, 0xFF);
    writeReg(0x45, 0x26);
    writeReg(0x46, 0x05);
    writeReg(0x40, 0x40);
    writeReg(0x0E, 0x06);
    writeReg(0x20, 0x1A);
    writeReg(0x43, 0x40);
    writeReg(0xFF, 0x00);
    writeReg(0x34, 0x03);
    writeReg(0x35, 0x44);
    writeReg(0xFF, 0x01);
    writeReg(0x31, 0x04);
    writeReg(0x4B, 0x09);
    writeReg(0x4C, 0x05);
    writeReg(0x4D, 0x04);
    writeReg(0xFF, 0x00);
    writeReg(0x44, 0x00);
    writeReg(0x45, 0x20);
    writeReg(0x47, 0x08);
    writeReg(0x48, 0x28);
    writeReg(0x67, 0x00);
    writeReg(0x70, 0x04);
    writeReg(0x71, 0x01);
    writeReg(0x72, 0xFE);
    writeReg(0x76, 0x00);
    writeReg(0x77, 0x00);
    writeReg(0xFF, 0x01);
    writeReg(0x0D, 0x01);
    writeReg(0xFF, 0x00);
    writeReg(0x80, 0x01);
    writeReg(0x01, 0xF8);
    writeReg(0xFF, 0x01);
    writeReg(0x8E, 0x01);
    writeReg(0x00, 0x01);
    writeReg(0xFF, 0x00);
    writeReg(0x80, 0x00);

    writeReg(SYSTEM_INTERRUPT_CONFIG_GPIO, 0x04);
    writeReg(GPIO_HV_MUX_ACTIVE_HIGH, readReg(GPIO_HV_MUX_ACTIVE_HIGH) & ~0x10);
    writeReg(SYSTEM_INTERRUPT_CLEAR, 0x01);

    measurement_timing_budget_us = getMeasurementTimingBudget();
    writeReg(SYSTEM_SEQUENCE_CONFIG, 0xE8);
    setMeasurementTimingBudget(measurement_timing_budget_us);

    writeReg(SYSTEM_SEQUENCE_CONFIG, 0x01);
    if (!performSingleRefCalibration(0x40)) return false;
    writeReg(SYSTEM_SEQUENCE_CONFIG, 0x02);
    if (!performSingleRefCalibration(0x00)) return false;
    writeReg(SYSTEM_SEQUENCE_CONFIG, 0xE8);

    return true;
}

static void pololu_startContinuous(uint32_t period_ms) {
    writeReg(0x80, 0x01);
    writeReg(0xFF, 0x01);
    writeReg(0x00, 0x00);
    writeReg(0x91, stop_variable);
    writeReg(0x00, 0x01);
    writeReg(0xFF, 0x00);
    writeReg(0x80, 0x00);

    if (period_ms != 0) {
        uint16_t osc_calibrate_val = readReg16Bit(OSC_CALIBRATE_VAL);
        if (osc_calibrate_val != 0) period_ms *= osc_calibrate_val;
        writeReg32Bit(SYSTEM_INTERMEASUREMENT_PERIOD, period_ms);
        writeReg(SYSRANGE_START, 0x04);
    } else {
        writeReg(SYSRANGE_START, 0x02);
    }
}

static uint16_t pololu_readRangeContinuousMillimeters(void) {
    startTimeout();
    while ((readReg(RESULT_INTERRUPT_STATUS) & 0x07) == 0) {
        if (checkTimeoutExpired()) {
            did_timeout = true;
            return 65535;
        }
    }
    uint16_t range = readReg16Bit(RESULT_RANGE_STATUS + 10);
    writeReg(SYSTEM_INTERRUPT_CLEAR, 0x01);
    return range;
}

/* ===== Public API ===== */

bool VL53L0X_Init(VL53L0X_Context_t *ctx, void *hi2c) {
    memset(ctx, 0, sizeof(VL53L0X_Context_t));
    ctx->i2c_handle = hi2c;
    sensor_address = ADDRESS_DEFAULT;
    io_timeout = 500;
    did_timeout = false;
    return true;
}

bool VL53L0X_InitSensor(VL53L0X_Context_t *ctx, uint8_t addr_7bit) {
    if (ctx->count >= VL53L0X_MAX_SENSORS) return false;
    uint8_t idx = ctx->count;

    i2c_bitbang_init();
    BSP_DelayMs(10);

    sensor_address = addr_7bit;
    if (!pololu_init(true)) {
        g_vl53_regs[1] = 0xAA00FFFF;
        return false;
    }

    ctx->sensors[idx].addr_7bit = addr_7bit;
    ctx->sensors[idx].present = true;
    ctx->sensors[idx].last_range_mm = 0;
    ctx->sensors[idx].stop_variable = stop_variable;
    ctx->count++;
    g_vl53_regs[1] = 0xAA000001;
    return true;
}

bool VL53L0X_SetAddr(VL53L0X_Context_t *ctx, uint8_t current_addr_7bit, uint8_t new_addr_7bit) {
    for (uint8_t i = 0; i < ctx->count; i++) {
        if (ctx->sensors[i].addr_7bit == current_addr_7bit) {
            sensor_address = current_addr_7bit;
            writeReg(I2C_SLAVE_DEVICE_ADDRESS, new_addr_7bit & 0x7F);
            ctx->sensors[i].addr_7bit = new_addr_7bit;
            return true;
        }
    }
    return false;
}

bool VL53L0X_StartContinuous(VL53L0X_Context_t *ctx, uint8_t idx, uint32_t period_ms) {
    if (idx >= ctx->count || !ctx->sensors[idx].present) return false;
    sensor_address = ctx->sensors[idx].addr_7bit;
    stop_variable = ctx->sensors[idx].stop_variable;
    pololu_startContinuous(period_ms);
    g_vl53_regs[3] = 0xEE000001;
    return true;
}

bool VL53L0X_ReadRangeMm(VL53L0X_Context_t *ctx, uint8_t idx, uint32_t *range_mm) {
    if (idx >= ctx->count || !ctx->sensors[idx].present || range_mm == NULL) return false;
    sensor_address = ctx->sensors[idx].addr_7bit;
    uint16_t range = pololu_readRangeContinuousMillimeters();
    if (did_timeout) {
        did_timeout = false;
        g_vl53_regs[2] = 0xDD00FFFF;
        return false;
    }
    int32_t corrected = (int32_t)range + ctx->sensors[idx].offset_mm;
    if (corrected < 0) corrected = 0;
    ctx->sensors[idx].last_range_mm = (uint32_t)corrected;
    *range_mm = (uint32_t)corrected;
    g_vl53_regs[2] = 0xDD000001;
    return true;
}

bool VL53L0X_SetOffsetMm(VL53L0X_Context_t *ctx, uint8_t idx, int16_t offset_mm) {
    if (idx >= ctx->count || !ctx->sensors[idx].present) return false;
    ctx->sensors[idx].offset_mm = offset_mm;
    return true;
}

bool VL53L0X_DumpRegs(VL53L0X_Context_t *ctx, uint8_t idx, volatile uint32_t out[6]) {
    if (idx >= ctx->count || !ctx->sensors[idx].present) return false;
    sensor_address = ctx->sensors[idx].addr_7bit;
    for (int i = 0; i < 6; i++) out[i] = 0xFFFFFFFF;
    uint8_t r;
    if (i2c_read_bytes(sensor_address, IDENTIFICATION_MODEL_ID, &r, 1)) out[0] = r;
    if (i2c_read_bytes(sensor_address, RESULT_INTERRUPT_STATUS, &r, 1)) out[1] = r;
    if (i2c_read_bytes(sensor_address, RESULT_RANGE_STATUS, &r, 1)) out[2] = r;
    if (i2c_read_bytes(sensor_address, 0x1E, &r, 1)) out[3] = r;
    if (i2c_read_bytes(sensor_address, SYSTEM_SEQUENCE_CONFIG, &r, 1)) out[4] = r;
    if (i2c_read_bytes(sensor_address, SYSRANGE_START, &r, 1)) out[5] = r;
    return true;
}

bool VL53L0X_ReadModelId(VL53L0X_Context_t *ctx, uint8_t idx, uint8_t *model_id) {
    if (idx >= ctx->count || !ctx->sensors[idx].present || model_id == NULL) return false;
    sensor_address = ctx->sensors[idx].addr_7bit;
    *model_id = readReg(IDENTIFICATION_MODEL_ID);
    return (*model_id == 0xEE);
}
