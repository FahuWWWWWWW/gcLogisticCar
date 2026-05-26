/**
 * @file    bsp_ringbuffer.h
 * @brief   环形缓冲区封装层（基于 lwrb）
 * @note    为项目提供统一的 ringbuffer 接口，底层使用 lwrb 库
 * @warning [未验证] 此文件为新增代码，尚未进行硬件测试
 */

#ifndef __BSP_RINGBUFFER_H__
#define __BSP_RINGBUFFER_H__

#include <stdint.h>
#include <stdbool.h>
#include "lwrb/lwrb.h"

/**
 * @brief  环形缓冲区句柄类型
 */
typedef lwrb_t BSP_RingBuffer_t;

/**
 * @brief  初始化环形缓冲区
 * @param  rb: 环形缓冲区句柄指针
 * @param  buffer: 缓冲区内存指针
 * @param  size: 缓冲区大小（字节）
 * @retval true: 初始化成功, false: 初始化失败
 */
bool BSP_RB_Init(BSP_RingBuffer_t *rb, void *buffer, size_t size);

/**
 * @brief  写入数据到环形缓冲区
 * @param  rb: 环形缓冲区句柄指针
 * @param  data: 数据指针
 * @param  len: 数据长度
 * @retval 实际写入的字节数
 */
size_t BSP_RB_Write(BSP_RingBuffer_t *rb, const void *data, size_t len);

/**
 * @brief  从环形缓冲区读取数据
 * @param  rb: 环形缓冲区句柄指针
 * @param  data: 数据缓冲区指针
 * @param  len: 期望读取的字节数
 * @retval 实际读取的字节数
 */
size_t BSP_RB_Read(BSP_RingBuffer_t *rb, void *data, size_t len);

/**
 * @brief  查看数据但不移除（peek）
 * @param  rb: 环形缓冲区句柄指针
 * @param  skip: 跳过的字节数
 * @param  data: 数据缓冲区指针
 * @param  len: 期望查看的字节数
 * @retval 实际查看的字节数
 */
size_t BSP_RB_Peek(BSP_RingBuffer_t *rb, size_t skip, void *data, size_t len);

/**
 * @brief  跳过指定字节数（不读取）
 * @param  rb: 环形缓冲区句柄指针
 * @param  len: 跳过的字节数
 * @retval 实际跳过的字节数
 */
size_t BSP_RB_Skip(BSP_RingBuffer_t *rb, size_t len);

/**
 * @brief  获取可用空间大小
 * @param  rb: 环形缓冲区句柄指针
 * @retval 可用空间字节数
 */
size_t BSP_RB_GetFree(BSP_RingBuffer_t *rb);

/**
 * @brief  获取已用空间大小
 * @param  rb: 环形缓冲区句柄指针
 * @retval 已用空间字节数
 */
size_t BSP_RB_GetFull(BSP_RingBuffer_t *rb);

/**
 * @brief  判断缓冲区是否为空
 * @param  rb: 环形缓冲区句柄指针
 * @retval true: 为空, false: 不为空
 */
bool BSP_RB_IsEmpty(BSP_RingBuffer_t *rb);

/**
 * @brief  判断缓冲区是否已满
 * @param  rb: 环形缓冲区句柄指针
 * @retval true: 已满, false: 未满
 */
bool BSP_RB_IsFull(BSP_RingBuffer_t *rb);

/**
 * @brief  重置环形缓冲区
 * @param  rb: 环形缓冲区句柄指针
 * @retval None
 */
void BSP_RB_Reset(BSP_RingBuffer_t *rb);

/**
 * @brief  获取线性读取地址（零拷贝 DMA 接收）
 * @param  rb: 环形缓冲区句柄指针
 * @retval 线性读取地址指针
 */
void *BSP_RB_GetLinearReadAddr(BSP_RingBuffer_t *rb);

/**
 * @brief  获取线性读取长度（零拷贝 DMA 接收）
 * @param  rb: 环形缓冲区句柄指针
 * @retval 线性读取长度
 */
size_t BSP_RB_GetLinearReadLen(BSP_RingBuffer_t *rb);

/**
 * @brief  获取线性写入地址（零拷贝 DMA 发送）
 * @param  rb: 环形缓冲区句柄指针
 * @retval 线性写入地址指针
 */
void *BSP_RB_GetLinearWriteAddr(BSP_RingBuffer_t *rb);

/**
 * @brief  获取线性写入长度（零拷贝 DMA 发送）
 * @param  rb: 环形缓冲区句柄指针
 * @retval 线性写入长度
 */
size_t BSP_RB_GetLinearWriteLen(BSP_RingBuffer_t *rb);

/**
 * @brief  推进写指针（DMA 写入完成后调用）
 * @param  rb: 环形缓冲区句柄指针
 * @param  len: 推进的字节数
 * @retval 实际推进的字节数
 */
size_t BSP_RB_Advance(BSP_RingBuffer_t *rb, size_t len);

#endif /* __BSP_RINGBUFFER_H__ */
