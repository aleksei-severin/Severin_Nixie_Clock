
#ifndef __HV509_H
#define __HV509_H

#include "stm32f1xx_hal.h"
#include  "main.h"
#include  "stdint.h"


void HV509_Transmit(uint16_t data);
void HV509_Clear(void);
#endif

