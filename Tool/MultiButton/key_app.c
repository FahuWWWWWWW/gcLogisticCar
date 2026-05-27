/**
 * ============================================================================
 * @file    key_app.c
 * @brief   板载按键应用层：基于 MultiButton 进行去抖与多种按键事件识别。
 * ============================================================================
 * 接入方式：
 * - `KeyApp_Init()` 绑定 GPIO 电平读取函数与各类事件回调（单击/双击/长按等）。
 * - `KeyApp_Tick5ms()` 必须以 5ms 周期被调用（本工程由 app_timer.c 的 MultiTimer 驱动）。
 *
 * 备注：
 * - 事件回调中尽量避免耗时操作；建议只置标志位或打印少量日志。
 */

#include "key_app.h"

#include "SEGGER_RTT.h"
#include "app_timer.h"
#include "bsp_imu.h"
#include "main.h"
#include "multi_button.h"
#include "rtt_channel.h"

#ifndef sky_key_Pin
#define sky_key_Pin       KEY_USR_Pin
#define sky_key_GPIO_Port KEY_USR_GPIO_Port
#endif

#define SKY_KEY_ACTIVE_LEVEL 1U

static Button s_skyKey;
static uint8_t s_initialized = 0U;

static uint8_t KeyApp_ReadSkyKeyLevel(uint8_t button_id)
{
    (void)button_id;
    return (uint8_t)HAL_GPIO_ReadPin(sky_key_GPIO_Port, sky_key_Pin);
}

static void KeyApp_OnPressDown(Button *btn, void *user_data)
{
    (void)btn;
    (void)user_data;
    RTT_LogString(RTT_TERM_EVENT, "[KEY] press down\r\n");
}

static void KeyApp_OnSingleClick(Button *btn, void *user_data)
{
    (void)btn;
    (void)user_data;
    HAL_GPIO_TogglePin(CORE_LED_GPIO_Port, CORE_LED_Pin);
    RTT_LogString(RTT_TERM_EVENT, "[KEY] single click\r\n");
}

static void KeyApp_OnDoubleClick(Button *btn, void *user_data)
{
    (void)btn;
    (void)user_data;
    (void)AppTimer_StartOneShot(1000U);
    RTT_LogString(RTT_TERM_EVENT, "[KEY] double click -> one-shot in 1s\r\n");
}

static void KeyApp_OnLongPressStart(Button *btn, void *user_data)
{
    (void)btn;
    (void)user_data;
    BSP_IMU_RequestSoftwareZero();
    (void)AppTimer_SetHeartbeatPeriod(300U);
    RTT_LogString(RTT_TERM_EVENT, "[KEY] long press -> IMU sw-zero\r\n");
}

static void KeyApp_OnLongPressHold(Button *btn, void *user_data)
{
    static uint8_t hold_throttle = 0U;
    (void)btn;
    (void)user_data;

    hold_throttle++;
    if (hold_throttle < 20U)
    {
        return;
    }
    hold_throttle = 0U;
    RTT_LogString(RTT_TERM_EVENT, "[KEY] long hold\r\n");
}

int KeyApp_Init(void)
{
    int start_ret;

    if (s_initialized != 0U)
    {
        return 0;
    }

    button_init(&s_skyKey, KeyApp_ReadSkyKeyLevel, SKY_KEY_ACTIVE_LEVEL, 0U);
    button_attach(&s_skyKey, BTN_PRESS_DOWN, KeyApp_OnPressDown, NULL);
    button_attach(&s_skyKey, BTN_SINGLE_CLICK, KeyApp_OnSingleClick, NULL);
    button_attach(&s_skyKey, BTN_DOUBLE_CLICK, KeyApp_OnDoubleClick, NULL);
    button_attach(&s_skyKey, BTN_LONG_PRESS_START, KeyApp_OnLongPressStart, NULL);
    button_attach(&s_skyKey, BTN_LONG_PRESS_HOLD, KeyApp_OnLongPressHold, NULL);

    start_ret = button_start(&s_skyKey);
    if (start_ret != 0)
    {
        return -1;
    }

    s_initialized = 1U;
    RTT_LogString(RTT_TERM_LOG, "[KEY] key app initialized\r\n");
    return 0;
}

void KeyApp_Tick5ms(void)
{
    if (s_initialized == 0U)
    {
        return;
    }

    button_ticks();
}
