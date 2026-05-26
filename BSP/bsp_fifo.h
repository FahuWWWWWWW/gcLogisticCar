/**
 * @file    bsp_fifo.h
 * @brief   通用 FIFO 队列头文件（线程安全版本）
 * @note    适用于 FreeRTOS 环境
 */

#ifndef __BSP_FIFO_H
#define __BSP_FIFO_H

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx_hal.h"

#define FIFO_SIZE 128

/**
 * @brief  FIFO 队列结构体定义
 */
typedef struct
{
  uint16_t buffer[FIFO_SIZE];
  __IO uint16_t ptrWrite;
  __IO uint16_t ptrRead;
} FIFO_t;

extern __IO FIFO_t rxFIFO;

/**
 * @brief  初始化队列
 * @retval None
 */
void initQueue(void);

/**
 * @brief  入队（线程安全）
 * @param  data: 要入队的数据
 * @retval true: 入队成功, false: 队列已满
 */
bool fifo_enQueue(uint16_t data);

/**
 * @brief  出队（线程安全）
 * @param  data: 指向接收数据的指针
 * @retval true: 出队成功, false: 队列为空
 */
bool fifo_deQueue(uint16_t *data);

/**
 * @brief  判断队列是否为空
 * @retval true: 队列为空, false: 队列非空
 */
bool fifo_isEmpty(void);

/**
 * @brief  判断队列是否已满
 * @retval true: 队列已满, false: 队列未满
 */
bool fifo_isFull(void);

/**
 * @brief  计算队列长度
 * @retval 队列中的元素个数
 */
uint16_t fifo_queueLength(void);

#endif /* __BSP_FIFO_H */