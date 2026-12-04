/* Includes ------------------------------------------------------------------*/
#include "HV509.h"

uint16_t aTxBuf[1] = {0}; 
extern SPI_HandleTypeDef hspi2;

/**
  * @brief SPI transmit data to HV509
  * @param  data: H-in --> H-out, your data about what catodes must be pull-up or pull-down
  * @retval None
  */
	
void HV509_Transmit(uint16_t data)
{
	aTxBuf[0] = data;
	HAL_SPI_Transmit(&hspi2, (uint8_t *)aTxBuf, 1, 1000);
	//Latch toggle
	HAL_GPIO_WritePin(SPI2_LE_GPIO_Port, SPI2_LE_Pin, GPIO_PIN_SET);
	HAL_GPIO_WritePin(SPI2_LE_GPIO_Port, SPI2_LE_Pin, GPIO_PIN_RESET);
}

/**
  * @brief Clear output state of HV509
  * @param  None
  * @retval None
  */
void HV509_Clear()
{
	aTxBuf[0] = 0x3FFC;//0xFFFF;
	HAL_SPI_Transmit(&hspi2, (uint8_t *)aTxBuf, 1, 1000);
	//Latch toggle
	HAL_GPIO_WritePin(SPI2_LE_GPIO_Port, SPI2_LE_Pin, GPIO_PIN_SET);
	HAL_GPIO_WritePin(SPI2_LE_GPIO_Port, SPI2_LE_Pin, GPIO_PIN_RESET);
}
