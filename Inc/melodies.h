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

//Все мелодии подряд; к каждой ведёт смещение из таблиц ниже
extern const uint8_t melody_data[];
extern const uint16_t song_ofs[SONG_COUNT];
extern const uint16_t song_sys_ofs[SONG_SYS_COUNT];
extern const uint16_t pause_sys_ofs[PAUSE_SYS_COUNT];

//Мелодия номер n (указатель на её двоичные данные)
#define SONG(n)       (melody_data + song_ofs[n])
#define SONG_SYS(n)   (melody_data + song_sys_ofs[n])
#define PAUSE_SYS(n)  (melody_data + pause_sys_ofs[n])

#endif
