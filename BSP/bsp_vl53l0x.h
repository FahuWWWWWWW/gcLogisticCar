#ifndef BSP_VL53L0X_H
#define BSP_VL53L0X_H

#include <stdbool.h>
#include <stdint.h>

#define VL53L0X_ADDR_DEFAULT   0x29
#define VL53L0X_MAX_SENSORS    4

typedef struct {
    struct {
        uint8_t  addr_7bit;
        uint32_t last_range_mm;
        bool     present;
        uint8_t  stop_variable;
        int16_t  offset_mm;        /* correction added to raw range: corrected = raw + offset_mm */
    } sensors[VL53L0X_MAX_SENSORS];
    uint8_t  count;
    void    *i2c_handle;
} VL53L0X_Context_t;

bool VL53L0X_Init(VL53L0X_Context_t *ctx, void *hi2c);
bool VL53L0X_InitSensor(VL53L0X_Context_t *ctx, uint8_t addr_7bit);
bool VL53L0X_SetAddr(VL53L0X_Context_t *ctx, uint8_t current_addr_7bit, uint8_t new_addr_7bit);
bool VL53L0X_StartContinuous(VL53L0X_Context_t *ctx, uint8_t idx, uint32_t period_ms);
bool VL53L0X_ReadRangeMm(VL53L0X_Context_t *ctx, uint8_t idx, uint32_t *range_mm);
bool VL53L0X_DumpRegs(VL53L0X_Context_t *ctx, uint8_t idx, volatile uint32_t out[6]);
bool VL53L0X_ReadModelId(VL53L0X_Context_t *ctx, uint8_t idx, uint8_t *model_id);
bool VL53L0X_SetOffsetMm(VL53L0X_Context_t *ctx, uint8_t idx, int16_t offset_mm);

#endif
