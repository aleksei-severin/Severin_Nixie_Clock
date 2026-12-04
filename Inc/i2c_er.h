#ifndef _I2C_Clear_Busy
#define _I2C_Clear_Busy
#include "stm32f1xx_hal.h"
//#include "myError.h"

void I2C_ClearBusyFlagErratum(I2C_HandleTypeDef *hi2c, uint32_t timeout);
uint8_t wait_for_gpio_state_timeout(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin, GPIO_PinState PinState, uint32_t timeout);
//void HAL_GPIO_WRITE_ODR(GPIO_TypeDef* GPIOx, uint16_t GPIO_Pin);

#endif

