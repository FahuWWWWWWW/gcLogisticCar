#include "bsp_led.h"
#include "bsp_tasks.h"
#include <rtthread.h>
#include "main.h"

static rt_timer_t led_timer;  // LED定时器句柄

/**
 * @brief LED定时器回调函数
 * @param parameter 定时器参数
 */
static void led_timer_callback(void *parameter)
{
    HAL_GPIO_TogglePin(LED_YH_GPIO_Port, LED_YH_Pin); // 切换GPIOC第3引脚的电平状态，用于LED闪烁
}

/**
 * @brief LED_Init - 初始化LED指示灯
 * @note 该函数创建一个周期性定时器，每1000ms切换一次LED状态
 * @retval void
 */
void LED_Init(void)
{
    // 创建LED定时器
    led_timer = rt_timer_create("led_timer",
                                led_timer_callback,
                                RT_NULL,
                                1000,
                                RT_TIMER_FLAG_PERIODIC);
    
    if (led_timer != RT_NULL) {
        // 启动定时器
        rt_timer_start(led_timer);
    } else {
        rt_kprintf("led_timer error\n");
    }
}