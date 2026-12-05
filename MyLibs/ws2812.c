#include "ws2812.h"

/* Variables -----------------------------------------------*/
uint16_t LEDbuffer[LED_BUFFER_SIZE];

/* Functions -----------------------------------------------*/

extern TIM_HandleTypeDef htim3;

void ws2812_init(void)
{
  uint32_t i;
	for(i = 0; i<RESET_SLOTS_BEGIN; i++) LEDbuffer[i] = 0;
  for(i = RESET_SLOTS_BEGIN; i<RESET_SLOTS_BEGIN + LED_DATA_SIZE; i++) LEDbuffer[i] = WS2812_LOW;
	for(; i<LED_BUFFER_SIZE; i++) LEDbuffer[i] = WS2812_RESET;		//Ноль после данных, см. RESET_SLOTS_END
}
/*
RgbColor HsvToRgb(HsvColor hsv)
{
    RgbColor rgb;
    uint8_t region, remainder, p, q, t;

    if (hsv.s == 0)
    {
        rgb.r = hsv.v;
        rgb.g = hsv.v;
        rgb.b = hsv.v;
        return rgb;
    }

    region = hsv.h / 43;
    remainder = (hsv.h - (region * 43)) * 6; 

    p = (hsv.v * (255 - hsv.s)) >> 8;
    q = (hsv.v * (255 - ((hsv.s * remainder) >> 8))) >> 8;
    t = (hsv.v * (255 - ((hsv.s * (255 - remainder)) >> 8))) >> 8;

    switch (region)
    {
        case 0:
            rgb.r = hsv.v; rgb.g = t; rgb.b = p;
            break;
        case 1:
            rgb.r = q; rgb.g = hsv.v; rgb.b = p;
            break;
        case 2:
            rgb.r = p; rgb.g = hsv.v; rgb.b = t;
            break;
        case 3:
            rgb.r = p; rgb.g = q; rgb.b = hsv.v;
            break;
        case 4:
            rgb.r = t; rgb.g = p; rgb.b = hsv.v;
            break;
        default:
            rgb.r = hsv.v; rgb.g = p; rgb.b = q;
            break;
    }

    return rgb;
}

HsvColor RgbToHsv(RgbColor rgb)
{
    HsvColor hsv;
    uint8_t rgbMin, rgbMax;

    rgbMin = rgb.r < rgb.g ? (rgb.r < rgb.b ? rgb.r : rgb.b) : (rgb.g < rgb.b ? rgb.g : rgb.b);
    rgbMax = rgb.r > rgb.g ? (rgb.r > rgb.b ? rgb.r : rgb.b) : (rgb.g > rgb.b ? rgb.g : rgb.b);

    hsv.v = rgbMax;
    if (hsv.v == 0)
    {
        hsv.h = 0;
        hsv.s = 0;
        return hsv;
    }

    hsv.s = 255 * long(rgbMax - rgbMin) / hsv.v;
    if (hsv.s == 0)
    {
        hsv.h = 0;
        return hsv;
    }

    if (rgbMax == rgb.r)
        hsv.h = 0 + 43 * (rgb.g - rgb.b) / (rgbMax - rgbMin);
    else if (rgbMax == rgb.g)
        hsv.h = 85 + 43 * (rgb.b - rgb.r) / (rgbMax - rgbMin);
    else
        hsv.h = 171 + 43 * (rgb.r - rgb.g) / (rgbMax - rgbMin);

    return hsv;
}
*/


//static hsv   rgb2hsv(rgb in);
//static rgb   hsv2rgb(hsv in);

//Цвет подсветки: оттенок h (0..360°, полная насыщенность) и яркость v (0..65536, где 65536 = 1)
//-> R, G, B (0..255). Яркость в целых числах: раньше она была float, а программная плавающая
//точка занимала около 2 КБ флеша.
//Целочисленный расчёт вместо прежних hsv2rgb()/rgb2hsv() на double: подсветке всегда нужна
//полная насыщенность, поэтому каждый канал — либо полная яркость, либо ноль, либо линейный
//рост или спад внутри сектора 60°. Библиотека double в прошивку не попадает.
//Каналы округляются до ближайшего, а не отбрасывают дробную часть: на малой яркости, где на
//канал приходится всего несколько единиц, отбрасывание сдвигало оттенок (при v = 0,01 и
//h = 200 было G:B = 1:2 вместо 2:3)
void hsv_to_rgb(uint16_t h, uint32_t v, uint8_t *r, uint8_t *g, uint8_t *b)
{
	if (h >= 360) h = 0;
	if (v > 65536u) v = 65536u;
	uint32_t W = (v * 15300u + 32768u) >> 16;		//255 * 60 * v
	uint32_t sector = h / 60, f = h % 60;
	uint8_t full = (W + 30) / 60;					//Канал на полной яркости
	uint8_t down = (W * (60 - f) + 1800) / 3600;	//Спадает внутри сектора
	uint8_t up   = (W * f + 1800) / 3600;			//Растёт внутри сектора
	switch (sector) {
	case 0:  *r = full; *g = up;   *b = 0;    break;
	case 1:  *r = down; *g = full; *b = 0;    break;
	case 2:  *r = 0;    *g = full; *b = up;   break;
	case 3:  *r = 0;    *g = down; *b = full; break;
	case 4:  *r = up;   *g = 0;    *b = full; break;
	default: *r = full; *g = 0;    *b = down; break;
	}
}




void ws2812_update(void) {
	HAL_TIM_PWM_Start_DMA(&htim3, TIM_CHANNEL_3, (uint32_t*)&LEDbuffer, LED_BUFFER_SIZE);
}

void setLEDcolor(uint32_t LEDnumber, uint8_t RED, uint8_t GREEN, uint8_t BLUE) {
	uint8_t tempBuffer[24];
	uint32_t i;
	uint32_t LEDindex;
	LEDindex = LEDnumber % LED_NUMBER;

	for (i = 0; i < 8; i++) // GREEN data
		tempBuffer[i] = ((GREEN << i) & 0x80) ? WS2812_HIGH : WS2812_LOW;
	for (i = 0; i < 8; i++) // RED
		tempBuffer[8 + i] = ((RED << i) & 0x80) ? WS2812_HIGH : WS2812_LOW;
	for (i = 0; i < 8; i++) // BLUE
		tempBuffer[16 + i] = ((BLUE << i) & 0x80) ? WS2812_HIGH : WS2812_LOW;

	for (i = 0; i < 24; i++)
		LEDbuffer[RESET_SLOTS_BEGIN + LEDindex * 24 + i] = tempBuffer[i];
}

void setWHOLEcolor(uint8_t RED, uint8_t GREEN, uint8_t BLUE) {
	uint32_t index;

	for (index = 0; index < LED_NUMBER; index++)
		setLEDcolor(index, RED, GREEN, BLUE);
}

void fillBufferBlack(void) {
	/*Fill LED buffer - ALL OFF*/
	uint32_t index, buffIndex;
	buffIndex = 0;

	for (index = 0; index < RESET_SLOTS_BEGIN; index++) {
		LEDbuffer[buffIndex] = WS2812_RESET;
		buffIndex++;
	}
	for (index = 0; index < LED_DATA_SIZE; index++) {
		LEDbuffer[buffIndex] = WS2812_LOW;
		buffIndex++;
	}
	LEDbuffer[buffIndex] = WS2812_RESET;		//Слот после данных (RESET_SLOTS_END); раньше эта запись выходила за буфер
	buffIndex++;
//	for (index = 0; index < RESET_SLOTS_END; index++) {
//		LEDbuffer[buffIndex] = 0;
	//	buffIndex++;
	//}
}

void fillBufferWhite(void) {
	/*Fill LED buffer - ALL OFF*/
	uint32_t index, buffIndex;
	buffIndex = 0;

	for (index = 0; index < RESET_SLOTS_BEGIN; index++) {
		LEDbuffer[buffIndex] = WS2812_RESET;
		buffIndex++;
	}
	for (index = 0; index < LED_DATA_SIZE; index++) {
		LEDbuffer[buffIndex] = WS2812_HIGH;
		buffIndex++;
	}
	LEDbuffer[buffIndex] = WS2812_RESET;		//Слот после данных (RESET_SLOTS_END); раньше эта запись выходила за буфер
	buffIndex++;
//	for (index = 0; index < RESET_SLOTS_END; index++) {
	//	LEDbuffer[buffIndex] = 0;
	//	buffIndex++;
	//}
}

