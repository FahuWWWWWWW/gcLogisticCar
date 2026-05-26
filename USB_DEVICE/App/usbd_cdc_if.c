/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : usbd_cdc_if.c
  * @version        : v1.0_Cube
  * @brief          : Usb device for Virtual Com Port.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "usbd_cdc_if.h"

/* USER CODE BEGIN INCLUDE */
#include "usb_cdc_interface.h"
#include "usbd_def.h"
#include "FreeRTOS.h"
#include "rtt_channel.h"
/* USER CODE END INCLUDE */

/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/
/* Private macro -------------------------------------------------------------*/

/* USER CODE BEGIN PV */
/* Private variables ---------------------------------------------------------*/

/* FreeRTOS 相关外部声明 */
extern USBD_HandleTypeDef hUsbDeviceFS;

/* USER CODE END PV */

/** @addtogroup STM32_USB_OTG_DEVICE_LIBRARY
  * @brief Usb device library.
  * @{
  */

/** @addtogroup USBD_CDC_IF
  * @{
  */

/** @defgroup USBD_CDC_IF_Private_TypesDefinitions USBD_CDC_IF_Private_TypesDefinitions
  * @brief Private types.
  * @{
  */

/* USER CODE BEGIN PRIVATE_TYPES */

/* USER CODE END PRIVATE_TYPES */

/**
  * @}
  */

/** @defgroup USBD_CDC_IF_Private_Defines USBD_CDC_IF_Private_Defines
  * @brief Private defines.
  * @{
  */

/* USER CODE BEGIN PRIVATE_DEFINES */
/* USER CODE END PRIVATE_DEFINES */

/**
  * @}
  */

/** @defgroup USBD_CDC_IF_Private_Macros USBD_CDC_IF_Private_Macros
  * @brief Private macros.
  * @{
  */

/* USER CODE BEGIN PRIVATE_MACRO */

/* USER CODE END PRIVATE_MACRO */

/**
  * @}
  */

/** @defgroup USBD_CDC_IF_Private_Variables USBD_CDC_IF_Private_Variables
  * @brief Private variables.
  * @{
  */
/* Create buffer for reception and transmission           */
/* It's up to user to redefine and/or remove those define */
/** Received data over USB are stored in this buffer      */
uint8_t UserRxBufferFS[APP_RX_DATA_SIZE];

/** Data to send over USB CDC are stored in this buffer   */
uint8_t UserTxBufferFS[APP_TX_DATA_SIZE];

/* USER CODE BEGIN PRIVATE_VARIABLES */

/* USER CODE END PRIVATE_VARIABLES */

/**
  * @}
  */

/** @defgroup USBD_CDC_IF_Exported_Variables USBD_CDC_IF_Exported_Variables
  * @brief Public variables.
  * @{
  */

extern USBD_HandleTypeDef hUsbDeviceFS;

/* USER CODE BEGIN EXPORTED_VARIABLES */

/* USER CODE END EXPORTED_VARIABLES */

/**
  * @}
  */

/** @defgroup USBD_CDC_IF_Private_FunctionPrototypes USBD_CDC_IF_Private_FunctionPrototypes
  * @brief Private functions declaration.
  * @{
  */

static int8_t CDC_Init_FS(void);
static int8_t CDC_DeInit_FS(void);
static int8_t CDC_Control_FS(uint8_t cmd, uint8_t* pbuf, uint16_t length);
static int8_t CDC_Receive_FS(uint8_t* pbuf, uint32_t *Len);
static int8_t CDC_TransmitCplt_FS(uint8_t *pbuf, uint32_t *Len, uint8_t epnum);

/* USER CODE BEGIN PRIVATE_FUNCTIONS_DECLARATION */

/* USER CODE END PRIVATE_FUNCTIONS_DECLARATION */

/**
  * @}
  */

USBD_CDC_ItfTypeDef USBD_Interface_fops_FS =
{
  CDC_Init_FS,
  CDC_DeInit_FS,
  CDC_Control_FS,
  CDC_Receive_FS,
  CDC_TransmitCplt_FS
};

/* Private functions ---------------------------------------------------------*/
/**
  * @brief  Initializes the CDC media low layer over the FS USB IP
  * @retval USBD_OK if all operations are OK else USBD_FAIL
  */
static int8_t CDC_Init_FS(void)
{
  /* USER CODE BEGIN 3 */
  /* Set Application Buffers */
  USBD_CDC_SetTxBuffer(&hUsbDeviceFS, UserTxBufferFS, 0);
  USBD_CDC_SetRxBuffer(&hUsbDeviceFS, UserRxBufferFS);
  
  /* 仅枚举完成；等主机 SET_LINE_CODING/DTR 后再 SetConnected(1) */
  RTT_LogPrintf(RTT_TERM_TASK, "USB CDC Init (await host DTR)\r\n");

  return (USBD_OK);
  /* USER CODE END 3 */
}

/**
  * @brief  DeInitializes the CDC media low layer
  * @retval USBD_OK if all operations are OK else USBD_FAIL
  */
static int8_t CDC_DeInit_FS(void)
{
  /* USER CODE BEGIN 4 */
  USB_CDC_SetConnected(0);
  RTT_LogPrintf(RTT_TERM_TASK, "USB CDC DeInit - USB Disconnected\r\n");
  return (USBD_OK);
  /* USER CODE END 4 */
}

/**
  * @brief  Manage the CDC class requests
  * @param  cmd: Command code
  * @param  pbuf: Buffer containing command data (request parameters)
  * @param  length: Number of data to be sent (in bytes)
  * @retval Result of the operation: USBD_OK if all operations are OK else USBD_FAIL
  */
static int8_t CDC_Control_FS(uint8_t cmd, uint8_t* pbuf, uint16_t length)
{
  /* USER CODE BEGIN 5 */
  switch(cmd)
  {
    case CDC_SEND_ENCAPSULATED_COMMAND:

    break;

    case CDC_GET_ENCAPSULATED_RESPONSE:

    break;

    case CDC_SET_COMM_FEATURE:

    break;

    case CDC_GET_COMM_FEATURE:

    break;

    case CDC_CLEAR_COMM_FEATURE:

    break;

  /*******************************************************************************/
  /* Line Coding Structure                                                       */
  /*-----------------------------------------------------------------------------*/
  /* Offset | Field       | Size | Value  | Description                          */
  /* 0      | dwDTERate   |   4  | Number |Data terminal rate, in bits per second*/
  /* 4      | bCharFormat |   1  | Number | Stop bits                            */
  /*                                        0 - 1 Stop bit                       */
  /*                                        1 - 1.5 Stop bits                    */
  /*                                        2 - 2 Stop bits                      */
  /* 5      | bParityType |  1   | Number | Parity                               */
  /*                                        0 - None                             */
  /*                                        1 - Odd                              */
  /*                                        2 - Even                             */
  /*                                        3 - Mark                             */
  /*                                        4 - Space                            */
  /* 6      | bDataBits  |   1   | Number Data bits (5, 6, 7, 8 or 16).          */
  /*******************************************************************************/
    case CDC_SET_LINE_CODING:
        /* 用户打开串口时会再发；上电 2.5s 内的枚举包在 OnSetLineCoding 内忽略 */
        USB_CDC_OnSetLineCoding();
    break;

    case CDC_GET_LINE_CODING:

    break;

    case CDC_SET_CONTROL_LINE_STATE: {
        /*
         * CDC 1.1：SET_CONTROL_LINE_STATE 的 wLength 通常为 0，
         * DTR/RTS 在 Setup 包 wValue（库把 (USBD_SetupReqTypedef *) 传入 pbuf）。
         * 误读 pbuf[0/1] 会导致 DTR 永远无效、关端口不灭灯。
         */
        uint16_t wValue = 0U;
        if (length == 0U && pbuf != NULL) {
            wValue = ((USBD_SetupReqTypedef *)pbuf)->wValue;
        } else if (pbuf != NULL && length >= 2U) {
            wValue = (uint16_t)pbuf[0] | ((uint16_t)pbuf[1] << 8);
        }
        uint8_t dtr = (wValue & 0x0001U) ? 1U : 0U;
        if (dtr) {
            USB_CDC_SetConnected(1U);
        } else {
            USB_CDC_OnHostPortCloseRequest();
        }
        RTT_LogPrintf(RTT_TERM_LOG, "[CDC] DTR=%u wValue=0x%04X\r\n", (unsigned)dtr, (unsigned)wValue);
        break;
    }

    case CDC_SEND_BREAK:

    break;

  default:
    break;
  }

  return (USBD_OK);
  /* USER CODE END 5 */
}

/**
  * @brief  Data received over USB OUT endpoint are sent over CDC interface
  *         through this function.
  *
  *         @note
  *         This function will issue a NAK packet on any OUT packet received on
  *         USB endpoint until exiting this function. If you exit this function
  *         before transfer is complete on CDC interface (ie. using DMA controller)
  *         it will result in receiving more data while previous ones are still
  *         not sent.
  *
  * @param  Buf: Buffer of data to be received
  * @param  Len: Number of data received (in bytes)
  * @retval Result of the operation: USBD_OK if all operations are OK else USBD_FAIL
  */
static int8_t CDC_Receive_FS(uint8_t* Buf, uint32_t *Len)
{
  /* USER CODE BEGIN 6 */
  
  /* ========== FreeRTOS + Stream Buffer 方案 ========== */
  /* 关键步骤：
   * 1. 从 ISR 写入接收流缓冲（非阻塞）
   * 2. 重新设置 RX 缓冲并继续接收
   * 3. ISR 末尾调用 portYIELD_FROM_ISR 让高优先级任务立即运行
   */
  
  BaseType_t xHigherPriorityTaskWoken = pdFALSE;
  
  /* 调试：记录接收到的数据 */
  if (Len != NULL && *Len > 0) {
    RTT_LogPrintf(RTT_TERM_LOG, "[CDC_RX] Received %lu bytes: ", *Len);
    for (uint32_t i = 0; i < (*Len < 8 ? *Len : 8); i++) {
      RTT_LogPrintf(RTT_TERM_LOG, "%02X ", Buf[i]);
    }
    if (*Len > 8) RTT_LogPrintf(RTT_TERM_LOG, "...");
    RTT_LogPrintf(RTT_TERM_LOG, "\r\n");
  }
  
  /* 数据写入 RX 流缓冲，不做任何耗时操作 */
  if (g_cdc_rx_stream != NULL && Len != NULL && *Len > 0) {
    xStreamBufferSendFromISR(g_cdc_rx_stream, Buf, (size_t)*Len,
                            &xHigherPriorityTaskWoken);
    USB_CDC_NoteHostActivityFromISR();
  }
  
  /* ⚠️ 关键：必须调用此函数来复用这个缓冲用于下一次接收 */
  USBD_CDC_SetRxBuffer(&hUsbDeviceFS, &Buf[0]);
  USBD_CDC_ReceivePacket(&hUsbDeviceFS);
  
  /* ISR 末尾：如果唤醒了高优先级任务（RX 任务），立即调度 */
  portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
  
  return (USBD_OK);
  /* USER CODE END 6 */
}

/**
  * @brief  CDC_Transmit_FS
  *         Data to send over USB IN endpoint are sent over CDC interface
  *         through this function.
  *         @note
  *
  *
  * @param  Buf: Buffer of data to be sent
  * @param  Len: Number of data to be sent (in bytes)
  * @retval USBD_OK if all operations are OK else USBD_FAIL or USBD_BUSY
  */
uint8_t CDC_Transmit_FS(uint8_t* Buf, uint16_t Len)
{
  uint8_t result = USBD_OK;
  /* USER CODE BEGIN 7 */
  
  RTT_LogPrintf(RTT_TERM_LOG, "[CDC_TX] Transmitting %u bytes: ", Len);
  for (uint16_t i = 0; i < (Len < 8 ? Len : 8); i++) {
    RTT_LogPrintf(RTT_TERM_LOG, "%02X ", Buf[i]);
  }
  if (Len > 8) RTT_LogPrintf(RTT_TERM_LOG, "...");
  RTT_LogPrintf(RTT_TERM_LOG, "\r\n");
  
  USBD_CDC_HandleTypeDef *hcdc = (USBD_CDC_HandleTypeDef*)hUsbDeviceFS.pClassData;
  if (hcdc->TxState != 0){
    RTT_LogPrintf(RTT_TERM_LOG, "[CDC_TX] BUSY (TxState=%d)\r\n", hcdc->TxState);
    return USBD_BUSY;
  }
  USBD_CDC_SetTxBuffer(&hUsbDeviceFS, Buf, Len);
  result = USBD_CDC_TransmitPacket(&hUsbDeviceFS);
  /* USER CODE END 7 */
  return result;
}

/**
  * @brief  CDC_TransmitCplt_FS
  *         Data transmitted callback
  *
  *         @note
  *         This function is IN transfer complete callback used to inform user that
  *         the submitted Data is successfully sent over USB.
  *
  * @param  Buf: Buffer of data to be received
  * @param  Len: Number of data received (in bytes)
  * @retval Result of the operation: USBD_OK if all operations are OK else USBD_FAIL
  */
static int8_t CDC_TransmitCplt_FS(uint8_t *Buf, uint32_t *Len, uint8_t epnum)
{
  uint8_t result = USBD_OK;
  /* USER CODE BEGIN 13 */
  UNUSED(Buf);
  UNUSED(Len);
  UNUSED(epnum);
  
  /* ========== 关键：释放信号量，允许 TX 任务发送下一帧 ========== */
  /* 这是连续发送的链式驱动机制：
   * TX 任务等待信号量 → 调用 CDC_Transmit_FS
   * USB 硬件完成发送 → TransmitCplt 回调
   * 回调释放信号量 → TX 任务继续发送下一帧
   */
  
  BaseType_t xHigherPriorityTaskWoken = pdFALSE;
  
  if (g_cdc_tx_sem != NULL) {
    xSemaphoreGiveFromISR(g_cdc_tx_sem, &xHigherPriorityTaskWoken);
  }
  
  /* ISR 末尾调度 */
  portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
  
  /* USER CODE END 13 */
  return result;
}

/* USER CODE BEGIN PRIVATE_FUNCTIONS_IMPLEMENTATION */

/* USER CODE END PRIVATE_FUNCTIONS_IMPLEMENTATION */

/**
  * @}
  */

/**
  * @}
  */
