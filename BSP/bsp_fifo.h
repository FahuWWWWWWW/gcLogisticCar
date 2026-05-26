#ifndef __BSP_FIFO_H
#define __BSP_FIFO_H

#include <stdbool.h>
#include "stm32f4xx_hal.h"

#define FIFO_SIZE 128

/**
 * FIFO_t - FIFO队列结构体定义
 */
typedef struct
{
  uint16_t buffer[FIFO_SIZE];
  __IO uint8_t ptrWrite;
  __IO uint8_t ptrRead;
} FIFO_t;

extern __IO FIFO_t rxFIFO;

/**
 * initQueue - 初始化队列
 * @retval None
 */
void initQueue(void);

/**
 * fifo_enQueue - 入队
 * @param  data: 要入队的数据
 * @retval None
 */
void fifo_enQueue(uint16_t data);

/**
 * fifo_deQueue - 出队
 * @retval 出队的元素
 */
uint16_t fifo_deQueue(void);

/**
 * fifo_isEmpty - 判断空队列
 * @retval true: 队列为空, false: 队列非空
 */
bool fifo_isEmpty(void);

/**
 * fifo_queueLength - 计算队列长度
 * @retval 队列长度
 */
uint16_t fifo_queueLength(void);

#endif