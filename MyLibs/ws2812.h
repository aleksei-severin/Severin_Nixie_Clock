#ifndef __ws2812
#define __ws2812

#include <stdio.h>
#include <string.h>
#include "stm32f1xx_hal.h"

//WS2812
#define WS2812_FREQ											400000 			// it is fixed: WS2812 require 800kHz
#define TIMER_CLOCK_FREQ								36000000   	// can be modified - multiples of 0.8MHz are suggested
#define TIMER_PERIOD										90//(TIMER_CLOCK_FREQ / WS2812_FREQ)
#define LED_NUMBER											4					// how many LEDs the MCU should control?
#define LED_DATA_SIZE										LED_NUMBER * 24
#define RESET_SLOTS_BEGIN								1000
#define RESET_SLOTS_END									1000
#define LED_BUFFER_SIZE									RESET_SLOTS_BEGIN + LED_DATA_SIZE
#define WS2812_HIGH											60				// WS2812's zero high time is long about one third of the period
#define WS2812_LOW											26		// WS2812's one high time is long about two thirds of the period
#define WS2812_RESET										0

void ws2812_init(void);
void ws2812_update(void);
void setLEDcolor(uint32_t LEDnumber, uint8_t RED, uint8_t GREEN, uint8_t BLUE);
void setWHOLEcolor(uint8_t RED, uint8_t GREEN, uint8_t BLUE);
void fillBufferBlack(void);
void fillBufferWhite(void);
//void TIMx_DMA_IRQHandler(void);


typedef struct {
    double r;       // a fraction between 0 and 1
    double g;       // a fraction between 0 and 1
    double b;       // a fraction between 0 and 1
} rgb;

typedef struct {
    double h;       // angle in degrees
    double s;       // a fraction between 0 and 1
    double v;       // a fraction between 0 and 1
} hsv;

hsv rgb2hsv(rgb in);
rgb hsv2rgb(hsv in);

/*
typedef struct RgbColor
{
    uint8_t r;
    uint8_t g;
    uint8_t b;
} RgbColor;

typedef struct HsvColor
{
    uint8_t h;
    uint8_t s;
    uint8_t v;
} HsvColor;

RgbColor HsvToRgb(HsvColor hsv);
HsvColor RgbToHsv(RgbColor rgb);
*/

#endif
