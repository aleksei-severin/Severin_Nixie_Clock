
#ifndef RTTTL_H
#define RTTTL_H
//Плеер мелодий: TIM2 (ШИМ на пищалку) + DMA1 Channel5.
//Мелодии хранятся в двоичном формате, см. melody.h и melodies/melodies.txt.

#include "stm32f1xx_hal.h"
#include <stdint.h>
#include "notes.h"
#include <stdbool.h>

#define PLAY_STOP				4		//Воспроизведение экстренно завершено
#define PLAY_MELODY			3		//Воспроизводится мелодия будильника
#define PLAY_SYSTEM			2		//Воспроизводится системная мелодия
#define PLAY_PAUSE			1		//Воспроизводится пауза
#define PLAY_ENABLE			0		//Воспроизведение свободно

#define VOLUME_MENU			3

//#define MUSIC_SUSTEM		0
//#define MUSIC_ALARM			1
//#define MUSIC_PAUSE			2

uint32_t rtttl_get_repeats(uint32_t play_time, uint32_t pause_time, uint32_t song_time_full);
void rtttl_play_simple(uint8_t play_type, uint8_t v);
void rtttl_stop(void);
uint8_t rtttl_check(void);

uint32_t rtttl_load(const uint8_t *melody, uint8_t octave_offset);		//Подготовить мелодию, вернуть её длительность в мс
uint32_t rtttl_duration(const uint8_t *melody, uint8_t octave_offset);	//Только длительность мелодии в мс

#endif
