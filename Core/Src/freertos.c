/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * File Name          : freertos.c
 * Description        : Code for freertos applications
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
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "tasks_port.h"
#include "rtt_channel.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
typedef StaticQueue_t osStaticMessageQDef_t;
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */

/* USER CODE END Variables */
/* Definitions for T9_Watchdog */
osThreadId_t T9_WatchdogHandle;
const osThreadAttr_t T9_Watchdog_attributes = {
  .name = "T9_Watchdog",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityRealtime,
};
/* Definitions for T1_IMU_Rx */
osThreadId_t T1_IMU_RxHandle;
const osThreadAttr_t T1_IMU_Rx_attributes = {
  .name = "T1_IMU_Rx",
  .stack_size = 384 * 4,
  .priority = (osPriority_t) osPriorityHigh1,
};
/* Definitions for T2_Encoder_Rx */
osThreadId_t T2_Encoder_RxHandle;
const osThreadAttr_t T2_Encoder_Rx_attributes = {
  .name = "T2_Encoder_Rx",
  .stack_size = 192 * 4,
  .priority = (osPriority_t) osPriorityHigh1,
};
/* Definitions for T5_Comm */
osThreadId_t T5_CommHandle;
const osThreadAttr_t T5_Comm_attributes = {
  .name = "T5_Comm",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityHigh1,
};
/* Definitions for T3_Odometry */
osThreadId_t T3_OdometryHandle;
const osThreadAttr_t T3_Odometry_attributes = {
  .name = "T3_Odometry",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for T4_Chassis_Ctrl */
osThreadId_t T4_Chassis_CtrlHandle;
const osThreadAttr_t T4_Chassis_Ctrl_attributes = {
  .name = "T4_Chassis_Ctrl",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for T6_Arm_Ctrl */
osThreadId_t T6_Arm_CtrlHandle;
const osThreadAttr_t T6_Arm_Ctrl_attributes = {
  .name = "T6_Arm_Ctrl",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for T7_Path_Exec */
osThreadId_t T7_Path_ExecHandle;
const osThreadAttr_t T7_Path_Exec_attributes = {
  .name = "T7_Path_Exec",
  .stack_size = 192 * 4,
  .priority = (osPriority_t) osPriorityBelowNormal,
};
/* Definitions for T8_Display */
osThreadId_t T8_DisplayHandle;
const osThreadAttr_t T8_Display_attributes = {
  .name = "T8_Display",
  .stack_size = 256 * 4,
  .priority = (osPriority_t) osPriorityLow,
};
/* Definitions for T10_GM65_Scan */
osThreadId_t T10_GM65_ScanHandle;
const osThreadAttr_t T10_GM65_Scan_attributes = {
  .name = "T10_GM65_Scan",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityLow,
};
/* Definitions for Queue_IMURawData */
osMessageQueueId_t Queue_IMURawDataHandle;
uint8_t xBuffer_Queue_IMURawData[ 8 * 12 ];
osStaticMessageQDef_t xControlBlock_Queue_IMURawData;
const osMessageQueueAttr_t Queue_IMURawData_attributes = {
  .name = "Queue_IMURawData",
  .cb_mem = &xControlBlock_Queue_IMURawData,
  .cb_size = sizeof(xControlBlock_Queue_IMURawData),
  .mq_mem = &xBuffer_Queue_IMURawData,
  .mq_size = sizeof(xBuffer_Queue_IMURawData)
};
/* Definitions for Queue_EncoderData */
osMessageQueueId_t Queue_EncoderDataHandle;
uint8_t xBuffer_Queue_EncoderData[ 16 * 8 ];
osStaticMessageQDef_t xControlBlock_Queue_EncoderData;
const osMessageQueueAttr_t Queue_EncoderData_attributes = {
  .name = "Queue_EncoderData",
  .cb_mem = &xControlBlock_Queue_EncoderData,
  .cb_size = sizeof(xControlBlock_Queue_EncoderData),
  .mq_mem = &xBuffer_Queue_EncoderData,
  .mq_size = sizeof(xBuffer_Queue_EncoderData)
};
/* Definitions for Queue_OdomCmd */
osMessageQueueId_t Queue_OdomCmdHandle;
uint8_t xBuffer_Queue_OdomCmd[ 4 * 4 ];
osStaticMessageQDef_t xControlBlock_Queue_OdomCmd;
const osMessageQueueAttr_t Queue_OdomCmd_attributes = {
  .name = "Queue_OdomCmd",
  .cb_mem = &xControlBlock_Queue_OdomCmd,
  .cb_size = sizeof(xControlBlock_Queue_OdomCmd),
  .mq_mem = &xBuffer_Queue_OdomCmd,
  .mq_size = sizeof(xBuffer_Queue_OdomCmd)
};
/* Definitions for Queue_CommMsg */
osMessageQueueId_t Queue_CommMsgHandle;
uint8_t xBuffer_Queue_CommMsg[ 8 * 64 ];
osStaticMessageQDef_t xControlBlock_Queue_CommMsg;
const osMessageQueueAttr_t Queue_CommMsg_attributes = {
  .name = "Queue_CommMsg",
  .cb_mem = &xControlBlock_Queue_CommMsg,
  .cb_size = sizeof(xControlBlock_Queue_CommMsg),
  .mq_mem = &xBuffer_Queue_CommMsg,
  .mq_size = sizeof(xBuffer_Queue_CommMsg)
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

void StartT9WatchdogTask(void *argument);
void StartT1IMURxTask(void *argument);
void StartT2EncoderRxTask(void *argument);
void StartT5CommTask(void *argument);
void StartT3OdometryTask(void *argument);
void StartT4ChassisCtrlTask(void *argument);
void StartT6ArmCtrlTask(void *argument);
void StartT7PathExecTask(void *argument);
void StartT8DisplayTask(void *argument);
void StartT10GM65ScanTask(void *argument);

extern void MX_USB_DEVICE_Init(void);
void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  RTT_LogModuleInit();
  RTT_LOG_T2("[BOOT] USART1 log bridge ready (115200 PA9/PA10 DAPLink)\n");
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* Create the queue(s) */
  /* creation of Queue_IMURawData */
  Queue_IMURawDataHandle = osMessageQueueNew (8, 12, &Queue_IMURawData_attributes);

  /* creation of Queue_EncoderData */
  Queue_EncoderDataHandle = osMessageQueueNew (16, 8, &Queue_EncoderData_attributes);

  /* creation of Queue_OdomCmd */
  Queue_OdomCmdHandle = osMessageQueueNew (4, 4, &Queue_OdomCmd_attributes);

  /* creation of Queue_CommMsg */
  Queue_CommMsgHandle = osMessageQueueNew (8, 64, &Queue_CommMsg_attributes);

  /* USER CODE BEGIN RTOS_QUEUES */
  T5_Comm_PlatformInit();
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of T9_Watchdog */
  T9_WatchdogHandle = osThreadNew(StartT9WatchdogTask, NULL, &T9_Watchdog_attributes);

  /* creation of T1_IMU_Rx */
  T1_IMU_RxHandle = osThreadNew(StartT1IMURxTask, NULL, &T1_IMU_Rx_attributes);

  /* creation of T2_Encoder_Rx */
  T2_Encoder_RxHandle = osThreadNew(StartT2EncoderRxTask, NULL, &T2_Encoder_Rx_attributes);

  /* creation of T5_Comm */
  T5_CommHandle = osThreadNew(StartT5CommTask, NULL, &T5_Comm_attributes);

  /* creation of T3_Odometry */
  T3_OdometryHandle = osThreadNew(StartT3OdometryTask, NULL, &T3_Odometry_attributes);

  /* creation of T4_Chassis_Ctrl */
  T4_Chassis_CtrlHandle = osThreadNew(StartT4ChassisCtrlTask, NULL, &T4_Chassis_Ctrl_attributes);

  /* creation of T6_Arm_Ctrl */
  T6_Arm_CtrlHandle = osThreadNew(StartT6ArmCtrlTask, NULL, &T6_Arm_Ctrl_attributes);

  /* creation of T7_Path_Exec */
  T7_Path_ExecHandle = osThreadNew(StartT7PathExecTask, NULL, &T7_Path_Exec_attributes);

  /* creation of T8_Display */
  T8_DisplayHandle = osThreadNew(StartT8DisplayTask, NULL, &T8_Display_attributes);

  /* creation of T10_GM65_Scan */
  T10_GM65_ScanHandle = osThreadNew(StartT10GM65ScanTask, NULL, &T10_GM65_Scan_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartT9WatchdogTask */
/**
 * @brief  Function implementing the T9_Watchdog thread.
 * @param  argument: Not used
 * @retval None
 */
/* USER CODE END Header_StartT9WatchdogTask */
__weak void StartT9WatchdogTask(void *argument)
{
  /* init code for USB_DEVICE */
  MX_USB_DEVICE_Init();
  /* USER CODE BEGIN StartT9WatchdogTask */
  T9_Watchdog_Task(argument);
  /* USER CODE END StartT9WatchdogTask */
}

/* USER CODE BEGIN Header_StartT1IMURxTask */
/**
 * @brief Function implementing the T1_IMU_Rx thread.
 * @param argument: Not used
 * @retval None
 */
/* USER CODE END Header_StartT1IMURxTask */
__weak void StartT1IMURxTask(void *argument)
{
  /* USER CODE BEGIN StartT1IMURxTask */
  T1_IMU_Rx_Task(argument);
  /* USER CODE END StartT1IMURxTask */
}

/* USER CODE BEGIN Header_StartT2EncoderRxTask */
/**
 * @brief Function implementing the T2_Encoder_Rx thread.
 * @param argument: Not used
 * @retval None
 */
/* USER CODE END Header_StartT2EncoderRxTask */
__weak void StartT2EncoderRxTask(void *argument)
{
  /* USER CODE BEGIN StartT2EncoderRxTask */
  T2_Encoder_Rx_Task(argument);
  /* USER CODE END StartT2EncoderRxTask */
}

/* USER CODE BEGIN Header_StartT5CommTask */
/**
 * @brief Function implementing the T5_Comm thread.
 * @param argument: Not used
 * @retval None
 */
/* USER CODE END Header_StartT5CommTask */
__weak void StartT5CommTask(void *argument)
{
  /* USER CODE BEGIN StartT5CommTask */
  T5_Comm_Task(argument);
  /* USER CODE END StartT5CommTask */
}

/* USER CODE BEGIN Header_StartT3OdometryTask */
/**
 * @brief Function implementing the T3_Odometry thread.
 * @param argument: Not used
 * @retval None
 */
/* USER CODE END Header_StartT3OdometryTask */
__weak void StartT3OdometryTask(void *argument)
{
  /* USER CODE BEGIN StartT3OdometryTask */
  T3_Odometry_Task(argument);
  /* USER CODE END StartT3OdometryTask */
}

/* USER CODE BEGIN Header_StartT4ChassisCtrlTask */
/**
 * @brief Function implementing the T4_Chassis_Ctrl thread.
 * @param argument: Not used
 * @retval None
 */
/* USER CODE END Header_StartT4ChassisCtrlTask */
__weak void StartT4ChassisCtrlTask(void *argument)
{
  /* USER CODE BEGIN StartT4ChassisCtrlTask */
  T4_Chassis_Ctrl_Task(argument);
  /* USER CODE END StartT4ChassisCtrlTask */
}

/* USER CODE BEGIN Header_StartT6ArmCtrlTask */
/**
 * @brief Function implementing the T6_Arm_Ctrl thread.
 * @param argument: Not used
 * @retval None
 */
/* USER CODE END Header_StartT6ArmCtrlTask */
__weak void StartT6ArmCtrlTask(void *argument)
{
  /* USER CODE BEGIN StartT6ArmCtrlTask */
  T6_Arm_Ctrl_Task(argument);
  /* USER CODE END StartT6ArmCtrlTask */
}

/* USER CODE BEGIN Header_StartT7PathExecTask */
/**
 * @brief Function implementing the T7_Path_Exec thread.
 * @param argument: Not used
 * @retval None
 */
/* USER CODE END Header_StartT7PathExecTask */
__weak void StartT7PathExecTask(void *argument)
{
  /* USER CODE BEGIN StartT7PathExecTask */
  T7_Path_Exec_Task(argument);
  /* USER CODE END StartT7PathExecTask */
}

/* USER CODE BEGIN Header_StartT8DisplayTask */
/**
 * @brief Function implementing the T8_Display thread.
 * @param argument: Not used
 * @retval None
 */
/* USER CODE END Header_StartT8DisplayTask */
__weak void StartT8DisplayTask(void *argument)
{
  /* USER CODE BEGIN StartT8DisplayTask */
  T8_Display_Task(argument);
  /* USER CODE END StartT8DisplayTask */
}

/* USER CODE BEGIN Header_StartT10GM65ScanTask */
/**
* @brief Function implementing the T10_GM65_Scan thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartT10GM65ScanTask */
__weak void StartT10GM65ScanTask(void *argument)
{
  /* USER CODE BEGIN StartT10GM65ScanTask */
  T10_GM65_Scan_Task(argument);
  /* USER CODE END StartT10GM65ScanTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */
/* 应用逻辑见 Task/ 目录（CubeMX 重生成安全） */
/* USER CODE END Application */

