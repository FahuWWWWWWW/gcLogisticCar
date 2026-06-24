/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.h
 * @brief          : Header for main.c file.
 *                   This file contains the common defines of the application.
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

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f4xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */
  extern volatile uint32_t g_error_trap_code;
/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define STEPPER_EN_2_Pin GPIO_PIN_2
#define STEPPER_EN_2_GPIO_Port GPIOE
#define STEPPER_DIR_2_Pin GPIO_PIN_3
#define STEPPER_DIR_2_GPIO_Port GPIOE
#define STEPPER_EN_3_Pin GPIO_PIN_4
#define STEPPER_EN_3_GPIO_Port GPIOE
#define STEPPER_DIR_3_Pin GPIO_PIN_5
#define STEPPER_DIR_3_GPIO_Port GPIOE
#define STEPPER_EN_4_Pin GPIO_PIN_6
#define STEPPER_EN_4_GPIO_Port GPIOE
#define VL53L0X_XSHUT_0_Pin GPIO_PIN_0
#define VL53L0X_XSHUT_0_GPIO_Port GPIOC
#define VL53L0X_XSHUT_1_Pin GPIO_PIN_1
#define VL53L0X_XSHUT_1_GPIO_Port GPIOC
#define VL53L0X_XSHUT_2_Pin GPIO_PIN_2
#define VL53L0X_XSHUT_2_GPIO_Port GPIOC
#define VL53L0X_XSHUT_3_Pin GPIO_PIN_3
#define VL53L0X_XSHUT_3_GPIO_Port GPIOC
#define KEY_USR_Pin GPIO_PIN_0
#define KEY_USR_GPIO_Port GPIOA
#define SERVO_M_Pin GPIO_PIN_6
#define SERVO_M_GPIO_Port GPIOA
#define SERVO_S_Pin GPIO_PIN_7
#define SERVO_S_GPIO_Port GPIOA
#define BUZZER_Pin GPIO_PIN_4
#define BUZZER_GPIO_Port GPIOC
#define LED_USR_Pin GPIO_PIN_2
#define LED_USR_GPIO_Port GPIOB
#define STEPPER_DIR_4_Pin GPIO_PIN_7
#define STEPPER_DIR_4_GPIO_Port GPIOE
#define STEPPER_STP_1_Pin GPIO_PIN_9
#define STEPPER_STP_1_GPIO_Port GPIOE
#define STEPPER_STP_2_Pin GPIO_PIN_11
#define STEPPER_STP_2_GPIO_Port GPIOE
#define STEPPER_STP_3_Pin GPIO_PIN_13
#define STEPPER_STP_3_GPIO_Port GPIOE
#define STEPPER_STP_4_Pin GPIO_PIN_14
#define STEPPER_STP_4_GPIO_Port GPIOE
#define GM65_TX_Pin GPIO_PIN_10
#define GM65_TX_GPIO_Port GPIOB
#define GM65_RX_Pin GPIO_PIN_11
#define GM65_RX_GPIO_Port GPIOB
#define SERVO_F_Pin GPIO_PIN_14
#define SERVO_F_GPIO_Port GPIOB
#define KEY4_Pin GPIO_PIN_8
#define KEY4_GPIO_Port GPIOD
#define KEY4_EXTI_IRQn EXTI9_5_IRQn
#define KEY3_Pin GPIO_PIN_9
#define KEY3_GPIO_Port GPIOD
#define KEY3_EXTI_IRQn EXTI9_5_IRQn
#define KEY1_Pin GPIO_PIN_10
#define KEY1_GPIO_Port GPIOD
#define KEY1_EXTI_IRQn EXTI15_10_IRQn
#define KEY2_Pin GPIO_PIN_11
#define KEY2_GPIO_Port GPIOD
#define KEY2_EXTI_IRQn EXTI15_10_IRQn
#define DAPLINK_TX_Pin GPIO_PIN_9
#define DAPLINK_TX_GPIO_Port GPIOA
#define DAPLINK_RX_Pin GPIO_PIN_10
#define DAPLINK_RX_GPIO_Port GPIOA
#define USR_USB_DM_Pin GPIO_PIN_11
#define USR_USB_DM_GPIO_Port GPIOA
#define USR_USB_DP_Pin GPIO_PIN_12
#define USR_USB_DP_GPIO_Port GPIOA
#define HMI_TX_Pin GPIO_PIN_12
#define HMI_TX_GPIO_Port GPIOC
#define HMI_RX_Pin GPIO_PIN_2
#define HMI_RX_GPIO_Port GPIOD
#define GYRO_TX_Pin GPIO_PIN_5
#define GYRO_TX_GPIO_Port GPIOD
#define GYRO_RX_Pin GPIO_PIN_6
#define GYRO_RX_GPIO_Port GPIOD
#define VL53L0X_SCL_Pin GPIO_PIN_6
#define VL53L0X_SCL_GPIO_Port GPIOB
#define VL53L0X_SDA_Pin GPIO_PIN_7
#define VL53L0X_SDA_GPIO_Port GPIOB
#define STEPPER_EN_1_Pin GPIO_PIN_0
#define STEPPER_EN_1_GPIO_Port GPIOE
#define STEPPER_DIR_1_Pin GPIO_PIN_1
#define STEPPER_DIR_1_GPIO_Port GPIOE

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
