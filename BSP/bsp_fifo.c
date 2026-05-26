/**
 * @file    bsp_fifo.c
 * @brief   通用 FIFO 队列实现（线程安全版本）
 * @note    适用于 FreeRTOS 环境，使用临界区保护
 * @warning [已优化未验证] 已添加线程安全保护，尚未硬件测试
 */

#include "bsp_fifo.h"
#include "FreeRTOS.h"
#include "task.h"

__IO FIFO_t rxFIFO = {0};

/**
 * @brief  初始化队列
 * @retval None
 */
void initQueue(void)
{
  taskENTER_CRITICAL();
  rxFIFO.ptrRead = 0;
  rxFIFO.ptrWrite = 0;
  taskEXIT_CRITICAL();
}

/**
 * @brief  入队（线程安全）
 * @param  data: 要入队的数据
 * @retval true: 入队成功, false: 队列已满
 */
bool fifo_enQueue(uint16_t data)
{
  taskENTER_CRITICAL();

  // 计算下一个写指针位置
  uint16_t next_write = (rxFIFO.ptrWrite + 1) % FIFO_SIZE;

  // 检查队列是否已满
  if (next_write == rxFIFO.ptrRead)
  {
    taskEXIT_CRITICAL();
    return false; // 队列已满
  }

  // 写入数据
  rxFIFO.buffer[rxFIFO.ptrWrite] = data;
  rxFIFO.ptrWrite = next_write;

  taskEXIT_CRITICAL();
  return true;
}

/**
 * @brief  出队（线程安全）
 * @param  data: 指向接收数据的指针
 * @retval true: 出队成功, false: 队列为空
 */
bool fifo_deQueue(uint16_t *data)
{
  if (data == NULL)
  {
    return false;
  }

  taskENTER_CRITICAL();

  // 检查队列是否为空
  if (rxFIFO.ptrRead == rxFIFO.ptrWrite)
  {
    taskEXIT_CRITICAL();
    return false; // 队列为空
  }

  // 读取数据
  *data = rxFIFO.buffer[rxFIFO.ptrRead];
  rxFIFO.ptrRead = (rxFIFO.ptrRead + 1) % FIFO_SIZE;

  taskEXIT_CRITICAL();
  return true;
}

/**
 * @brief  判断队列是否为空
 * @retval true: 队列为空, false: 队列非空
 */
bool fifo_isEmpty(void)
{
  bool result;
  taskENTER_CRITICAL();
  result = (rxFIFO.ptrRead == rxFIFO.ptrWrite);
  taskEXIT_CRITICAL();
  return result;
}

/**
 * @brief  判断队列是否已满
 * @retval true: 队列已满, false: 队列未满
 */
bool fifo_isFull(void)
{
  bool result;
  taskENTER_CRITICAL();
  uint16_t next_write = (rxFIFO.ptrWrite + 1) % FIFO_SIZE;
  result = (next_write == rxFIFO.ptrRead);
  taskEXIT_CRITICAL();
  return result;
}

/**
 * @brief  计算队列长度
 * @retval 队列中的元素个数
 */
uint16_t fifo_queueLength(void)
{
  uint16_t length;
  taskENTER_CRITICAL();

  if (rxFIFO.ptrWrite >= rxFIFO.ptrRead)
  {
    length = rxFIFO.ptrWrite - rxFIFO.ptrRead;
  }
  else
  {
    length = FIFO_SIZE - rxFIFO.ptrRead + rxFIFO.ptrWrite;
  }

  taskEXIT_CRITICAL();
  return length;
}