/**
 * @file    comm_led.c
 * @brief   LED_USR 指示 PC↔STM32 USB 主机会话状态
 */

#include "comm_led.h"
#include "usb_cdc_interface.h"
#include "main.h"
#include "stm32f4xx_hal.h"

/* 与 gpio.c 初始一致：SET=亮（若硬件为低电平点亮，对调 ON/OFF） */
#define COMM_LED_ON   GPIO_PIN_SET
#define COMM_LED_OFF  GPIO_PIN_RESET

#define COMM_LED_BLINK_MS      120U
#define COMM_LED_BLINK_HALF_MS 40U

static uint32_t s_blink_until_tick;
static uint32_t s_blink_last_toggle;
static uint8_t s_blink_lit;

static void comm_led_write(GPIO_PinState level)
{
    HAL_GPIO_WritePin(LED_USR_GPIO_Port, LED_USR_Pin, level);
}

static void comm_led_apply_link_idle(void)
{
    if (USB_CDC_IsHostSessionActive()) {
        comm_led_write(COMM_LED_ON);
    } else {
        comm_led_write(COMM_LED_OFF);
    }
}

void CommLed_Init(void)
{
    s_blink_until_tick = 0U;
    s_blink_last_toggle = 0U;
    s_blink_lit = 0U;
    comm_led_write(COMM_LED_OFF);
}

void CommLed_OnUsbLink(uint8_t connected)
{
    if (connected == 0U) {
        s_blink_until_tick = 0U;
        comm_led_write(COMM_LED_OFF);
    } else if (HAL_GetTick() >= s_blink_until_tick) {
        comm_led_apply_link_idle();
    }
}

void CommLed_OnPingOk(void)
{
    /* PING 仅协议层；LED 由 USB 主机会话决定，此处保留空实现兼容调用 */
}

void CommLed_OnFrameReceived(void)
{
    uint32_t now = HAL_GetTick();
    USB_CDC_NoteHostActivity();
    s_blink_until_tick = now + COMM_LED_BLINK_MS;
    s_blink_last_toggle = now;
    s_blink_lit = 1U;
    comm_led_write(COMM_LED_ON);
}

void CommLed_Poll(void)
{
    uint32_t now = HAL_GetTick();

    USB_CDC_PollHostSession();

    if (now < s_blink_until_tick) {
        if ((now - s_blink_last_toggle) >= COMM_LED_BLINK_HALF_MS) {
            s_blink_last_toggle = now;
            s_blink_lit = (uint8_t)(1U - s_blink_lit);
            comm_led_write(s_blink_lit ? COMM_LED_ON : COMM_LED_OFF);
        }
        return;
    }

    if (s_blink_until_tick != 0U) {
        s_blink_until_tick = 0U;
    }
    comm_led_apply_link_idle();
}
