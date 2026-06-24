/**
 * @file    T5_Comm.c
 * @brief   T5_Comm 任务：USB-CDC 双流缓冲通信与树莓派上位机命令协议栈
 */

#include "T5_Comm.h"
#include "usb_cdc_interface.h"
#include "pi_protocol.h"
#include "comm_led.h"
#include "rtt_channel.h"
#include "cmsis_os.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

// 引用 USB 驱动底层 CDC 发送函数
extern uint8_t CDC_Transmit_FS(uint8_t *Buf, uint16_t Len);

/**
 * @brief  初始化底层的 USB 通信接口与状态 LED
 * @note   在 OS 启动队列创建阶段（USER CODE BEGIN RTOS_QUEUES）调用
 */
void T5_Comm_PlatformInit(void)
{
    CommLed_Init();             // 初始化会话 LED（用于直观观察 Pi 联调是否在线）
    USB_CDC_Interface_Init();   // 初始化 CDC 环形流缓冲区与双任务同步信号量
    RTT_LogPrintf(RTT_TERM_TASK, "USB CDC Interface Initialized\r\n");
}

/**
 * @brief  通信业务管理任务（心跳、会话自愈维护）
 */
void T5_Comm_Task(void *argument)
{
    (void)argument;

    RTT_LogPrintf(RTT_TERM_TASK, "[T5] Comm task started\n");
    RPI_Proto_Init(); // 初始化通信协议解析器的状态机变量

    // 阻塞等待直到上位机（Pi / PC）与 STM32 成功建立会话连接（即 DTR 拉高 / 握手成功）
    while (!USB_CDC_IsHostSessionActive()) {
        CommLed_Poll(); // 定期闪烁会话指示灯
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    RTT_LogPrintf(RTT_TERM_TASK, "[T5] USB host session active, PI protocol ready\r\n");

    // 主循环：维护通信会话 LED 并防止任务退出
    for (;;) {
        CommLed_Poll();
        osDelay(20);
    }
}

/**
 * @brief  USB 数据异步发送任务
 * @note   在流缓冲区 g_cdc_tx_stream 接收到数据后被唤醒，采用二进制信号量实现无冲突发送
 */
void T5_Comm_USB_TxTask(void *pvParameters)
{
    uint8_t txBuf[256];
    size_t txLen;

    (void)pvParameters;

    // 等待 USB 硬件枚举成功
    while (!USB_CDC_IsConnected()) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    RTT_LogPrintf(RTT_TERM_TASK, "USB CDC TX Task started\r\n");

    for (;;) {
        // 1. 无限期阻塞等待，直到有其它任务向发送流缓冲区推入字节
        txLen = xStreamBufferReceive(g_cdc_tx_stream, txBuf, sizeof(txBuf), portMAX_DELAY);
        
        // 2. 夺取发送信号量保护锁，调用 USB 底层库函数向物理总线发送数据
        if (txLen > 0U && xSemaphoreTake(g_cdc_tx_sem, portMAX_DELAY) == pdTRUE) {
            CDC_Transmit_FS(txBuf, (uint16_t)txLen);
            // 提示：发送完成后，USB 中断回调函数（USBD_CDC_DataSent）会自动释放 g_cdc_tx_sem
        }
    }
}

/**
 * @brief  USB 数据异步接收与协议解析分发任务
 * @note   USB 中断接收到物理总线字节后会推入 g_cdc_rx_stream，本任务负责消费并进行状态机解包
 */
void T5_Comm_USB_RxTask(void *pvParameters)
{
    uint8_t rxBuf[256];
    size_t rxLen;
    rpi_proto_frame_t *frame;

    (void)pvParameters;
    RTT_LogPrintf(RTT_TERM_TASK, "USB CDC RX Task started\r\n");

    for (;;) {
        // 1. 阻塞等待物理串口接收到数据并推入流缓冲区
        rxLen = xStreamBufferReceive(g_cdc_rx_stream, rxBuf, sizeof(rxBuf), portMAX_DELAY);
        
        // 2. 逐字节送入字符解析状态机，以还原数据帧（帧头：0xAA 0x55 + 检验）
        if (rxLen > 0U) {
            for (size_t i = 0; i < rxLen; i++) {
                frame = RPI_Proto_ProcessByte(rxBuf[i]);
                // 3. 一旦状态机成功还原出完整帧，即分发至执行器去解释运行命令
                if (frame != NULL) {
                    RPI_Proto_Dispatch(frame);
                }
            }
        }
    }
}
