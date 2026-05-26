#include "bsp_fifo.h"

__IO FIFO_t rxFIFO = {0};

/**
 * initQueue - 初始化队列
 * @retval None
 */
void initQueue(void)
{
  rxFIFO.ptrRead = 0;
  rxFIFO.ptrWrite = 0;
}

/**
 * fifo_enQueue - 入队
 * @param  data: 要入队的数据
 * @retval None
 */
void fifo_enQueue(uint16_t data)
{
  rxFIFO.buffer[rxFIFO.ptrWrite] = data;

  ++rxFIFO.ptrWrite;

  if (rxFIFO.ptrWrite >= FIFO_SIZE)
  {
    rxFIFO.ptrWrite = 0;
  }
}

/**
 * fifo_deQueue - 出队
 * @retval 出队的元素
 */
uint16_t fifo_deQueue(void)
{
  uint16_t element = 0;

  element = rxFIFO.buffer[rxFIFO.ptrRead];

  ++rxFIFO.ptrRead;

  if (rxFIFO.ptrRead >= FIFO_SIZE)
  {
    rxFIFO.ptrRead = 0;
  }

  return element;
}

/**
 * fifo_isEmpty - 判断空队列
 * @retval true: 队列为空, false: 队列非空
 */
bool fifo_isEmpty(void)
{
  if (rxFIFO.ptrRead == rxFIFO.ptrWrite)
  {
    return true;
  }

  return false;
}

/**
 * fifo_queueLength - 计算队列长度
 * @retval 队列长度
 */
uint16_t fifo_queueLength(void)
{
  if (rxFIFO.ptrRead <= rxFIFO.ptrWrite)
  {
    return (rxFIFO.ptrWrite - rxFIFO.ptrRead);
  }
  else
  {
    return (FIFO_SIZE - rxFIFO.ptrRead + rxFIFO.ptrWrite);
  }
}