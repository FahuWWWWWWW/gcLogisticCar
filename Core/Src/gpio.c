/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    gpio.c
  * @brief   This file provides code for the configuration
  *          of all used GPIO pins.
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
#include "gpio.h"

/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/*----------------------------------------------------------------------------*/
/* Configure GPIO                                                             */
/*----------------------------------------------------------------------------*/
/* USER CODE BEGIN 1 */

/* USER CODE END 1 */

/** Configure pins as
        * Analog
        * Input
        * Output
        * EVENT_OUT
        * EXTI
*/
void MX_GPIO_Init(void)
{

  GPIO_InitTypeDef GPIO_InitStruct = {0};

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOE, STEPPER_EN_2_Pin|STEPPER_EN_3_Pin|STEPPER_EN_4_Pin|STEPPER_EN_1_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOE, STEPPER_DIR_2_Pin|STEPPER_DIR_3_Pin|STEPPER_DIR_4_Pin|STEPPER_DIR_1_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOC, VL53L0X_XSHUT_0_Pin|VL53L0X_XSHUT_1_Pin|VL53L0X_XSHUT_2_Pin|VL53L0X_XSHUT_3_Pin
                          |BUZZER_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, LED_USR_Pin|VL53L0X_SCL_Pin|VL53L0X_SDA_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pins : STEPPER_EN_2_Pin STEPPER_DIR_2_Pin STEPPER_EN_3_Pin STEPPER_DIR_3_Pin
                           STEPPER_EN_4_Pin STEPPER_DIR_4_Pin STEPPER_EN_1_Pin STEPPER_DIR_1_Pin */
  GPIO_InitStruct.Pin = STEPPER_EN_2_Pin|STEPPER_DIR_2_Pin|STEPPER_EN_3_Pin|STEPPER_DIR_3_Pin
                          |STEPPER_EN_4_Pin|STEPPER_DIR_4_Pin|STEPPER_EN_1_Pin|STEPPER_DIR_1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

  /*Configure GPIO pins : VL53L0X_XSHUT_0_Pin VL53L0X_XSHUT_1_Pin VL53L0X_XSHUT_2_Pin VL53L0X_XSHUT_3_Pin
                           BUZZER_Pin */
  GPIO_InitStruct.Pin = VL53L0X_XSHUT_0_Pin|VL53L0X_XSHUT_1_Pin|VL53L0X_XSHUT_2_Pin|VL53L0X_XSHUT_3_Pin
                          |BUZZER_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : KEY_USR_Pin */
  GPIO_InitStruct.Pin = KEY_USR_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(KEY_USR_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LED_USR_Pin */
  GPIO_InitStruct.Pin = LED_USR_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LED_USR_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : KEY4_Pin KEY3_Pin KEY1_Pin KEY2_Pin */
  GPIO_InitStruct.Pin = KEY4_Pin|KEY3_Pin|KEY1_Pin|KEY2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /*Configure GPIO pins : VL53L0X_SCL_Pin VL53L0X_SDA_Pin */
  GPIO_InitStruct.Pin = VL53L0X_SCL_Pin|VL53L0X_SDA_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_OD;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* EXTI interrupt init*/
  HAL_NVIC_SetPriority(EXTI9_5_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);

  HAL_NVIC_SetPriority(EXTI15_10_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);

}

/* USER CODE BEGIN 2 */

/* USER CODE END 2 */
