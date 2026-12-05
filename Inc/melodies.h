/*
 * Таблицы мелодий. Файл создан tools/rtttl2bin.py из melodies/melodies_rtttl.c —
 * не редактируйте его: правьте мелодии там и пересоберите проект.
 */
#ifndef MELODIES_H
#define MELODIES_H

#include <stdint.h>

#define SONG_COUNT      100
#define SONG_SYS_COUNT  14
#define PAUSE_SYS_COUNT 2

extern const uint8_t * const song[SONG_COUNT];
extern const uint8_t * const song_sys[SONG_SYS_COUNT];
extern const uint8_t * const pause_sys[PAUSE_SYS_COUNT];

#endif
