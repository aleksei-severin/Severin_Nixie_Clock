
#ifndef RTTTL_H
//RTTTL

#include "stm32f1xx_hal.h"
#include <stdint.h>
#include "notes.h"
#include <stdbool.h>
#define isdigit(n) (n >= '0' && n <= '9')

#define PLAY_STOP				4		//Воспроизведение экстренно завершено
#define PLAY_MELODY			3		//Воспроизводится мелодия будильника
#define PLAY_SYSTEM			2		//Воспроизводится системная мелодия 
#define PLAY_PAUSE			1		//Воспроизводится пауза
#define PLAY_ENABLE			0		//Воспроизведение свободно

#define VOLUME_MENU			3
#define TONE_MAX_SIZE		5000
#define SONG_MAX_SIZE		500

//#define MUSIC_SUSTEM		0
//#define MUSIC_ALARM			1
//#define MUSIC_PAUSE			2

void rtttl_system_play(uint8_t play_type, uint16_t *buffer);
uint32_t rtttl_get_repeats(uint32_t play_time, uint32_t pause_time, uint32_t song_time_full);
void rtttl_play_simple(uint8_t play_type, uint8_t v);
void rtttl_stop(void);
uint8_t rtttl_check(void);
//uint8_t play_stop_hard(void);

uint32_t rtttl_convert(const char *p, uint16_t size, uint8_t octave_offset, bool convert);
void song_play(uint8_t effect, uint32_t play_time);	

#endif

