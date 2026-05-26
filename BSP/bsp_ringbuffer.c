/**
 * @file    bsp_ringbuffer.c
 * @brief   环形缓冲区封装层实现（基于 lwrb）
 * @note    为项目提供统一的 ringbuffer 接口，底层使用 lwrb 库
 * @warning [未验证] 此文件为新增代码，尚未进行硬件测试
 */

#include "bsp_ringbuffer.h"

/**
 * @brief  初始化环形缓冲区
 */
bool BSP_RB_Init(BSP_RingBuffer_t *rb, void *buffer, size_t size)
{
  if (rb == NULL || buffer == NULL || size == 0)
  {
    return false;
  }
  return (lwrb_init(rb, buffer, size) == 1);
}

/**
 * @brief  写入数据到环形缓冲区
 */
size_t BSP_RB_Write(BSP_RingBuffer_t *rb, const void *data, size_t len)
{
  if (rb == NULL || data == NULL)
  {
    return 0;
  }
  return lwrb_write(rb, data, len);
}

/**
 * @brief  从环形缓冲区读取数据
 */
size_t BSP_RB_Read(BSP_RingBuffer_t *rb, void *data, size_t len)
{
  if (rb == NULL || data == NULL)
  {
    return 0;
  }
  return lwrb_read(rb, data, len);
}

/**
 * @brief  查看数据但不移除（peek）
 */
size_t BSP_RB_Peek(BSP_RingBuffer_t *rb, size_t skip, void *data, size_t len)
{
  if (rb == NULL || data == NULL)
  {
    return 0;
  }
  return lwrb_peek(rb, skip, data, len);
}

/**
 * @brief  跳过指定字节数（不读取）
 */
size_t BSP_RB_Skip(BSP_RingBuffer_t *rb, size_t len)
{
  if (rb == NULL)
  {
    return 0;
  }
  return lwrb_skip(rb, len);
}

/**
 * @brief  获取可用空间大小
 */
size_t BSP_RB_GetFree(BSP_RingBuffer_t *rb)
{
  if (rb == NULL)
  {
    return 0;
  }
  return lwrb_get_free(rb);
}

/**
 * @brief  获取已用空间大小
 */
size_t BSP_RB_GetFull(BSP_RingBuffer_t *rb)
{
  if (rb == NULL)
  {
    return 0;
  }
  return lwrb_get_full(rb);
}

/**
 * @brief  判断缓冲区是否为空
 */
bool BSP_RB_IsEmpty(BSP_RingBuffer_t *rb)
{
  return (BSP_RB_GetFull(rb) == 0);
}

/**
 * @brief  判断缓冲区是否已满
 */
bool BSP_RB_IsFull(BSP_RingBuffer_t *rb)
{
  return (BSP_RB_GetFree(rb) == 0);
}

/**
 * @brief  重置环形缓冲区
 */
void BSP_RB_Reset(BSP_RingBuffer_t *rb)
{
  if (rb != NULL)
  {
    lwrb_reset(rb);
  }
}

/**
 * @brief  获取线性读取地址（零拷贝 DMA 接收）
 */
void *BSP_RB_GetLinearReadAddr(BSP_RingBuffer_t *rb)
{
  if (rb == NULL)
  {
    return NULL;
  }
  return lwrb_get_linear_block_read_address(rb);
}

/**
 * @brief  获取线性读取长度（零拷贝 DMA 接收）
 */
size_t BSP_RB_GetLinearReadLen(BSP_RingBuffer_t *rb)
{
  if (rb == NULL)
  {
    return 0;
  }
  return lwrb_get_linear_block_read_length(rb);
}

/**
 * @brief  获取线性写入地址（零拷贝 DMA 发送）
 */
void *BSP_RB_GetLinearWriteAddr(BSP_RingBuffer_t *rb)
{
  if (rb == NULL)
  {
    return NULL;
  }
  return lwrb_get_linear_block_write_address(rb);
}

/**
 * @brief  获取线性写入长度（零拷贝 DMA 发送）
 */
size_t BSP_RB_GetLinearWriteLen(BSP_RingBuffer_t *rb)
{
  if (rb == NULL)
  {
    return 0;
  }
  return lwrb_get_linear_block_write_length(rb);
}

/**
 * @brief  推进写指针（DMA 写入完成后调用）
 */
size_t BSP_RB_Advance(BSP_RingBuffer_t *rb, size_t len)
{
  if (rb == NULL)
  {
    return 0;
  }
  return lwrb_advance(rb, len);
}
