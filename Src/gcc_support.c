/*
 * Поддержка сборки под GCC (newlib-nano).
 *
 * rand()/srand() из newlib при первом вызове выделяют память через malloc()
 * и при ошибке вызывают assert() -> fprintf(stderr) -> abort(). Из-за этого
 * в прошивку попадала вся библиотека stdio, около 5 КБ флеша.
 * В Keil (MicroLIB) такого не было. Здесь — маленькая замена на xorshift32:
 * компоновщик берёт эти функции вместо библиотечных.
 *
 * Последовательность чисел отличается от MicroLIB, но в часах rand()
 * используется только для эффекта «шума» (Effect_Noise), так что это неважно.
 */

#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>

static uint32_t rand_state = 1u;

void srand(unsigned int seed)
{
    rand_state = (seed != 0u) ? (uint32_t)seed : 1u;   /* у xorshift состояние 0 запрещено */
}

int rand(void)
{
    uint32_t x = rand_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rand_state = x;
    return (int)(x & (uint32_t)RAND_MAX);
}

/*
 * Заглушки системных вызовов newlib.
 * Стандартный стартовый код newlib ссылается на exit() и stdio, хотя в прошивку
 * они не попадают (их выкидывает --gc-sections). Без этих заглушек компоновщик
 * подставляет версии из libnosys и печатает предупреждения вида
 * "_write is not implemented and will always fail". Код ниже их убирает.
 */
#include <sys/stat.h>

int _close(int file)                         { (void)file; return -1; }
int _fstat(int file, struct stat *st)        { (void)file; st->st_mode = S_IFCHR; return 0; }
int _isatty(int file)                        { (void)file; return 1; }
int _lseek(int file, int ptr, int dir)       { (void)file; (void)ptr; (void)dir; return 0; }
int _read(int file, char *ptr, int len)      { (void)file; (void)ptr; (void)len; return 0; }
int _write(int file, char *ptr, int len)     { (void)file; (void)ptr; return len; }
int _getpid(void)                            { return 1; }
int _kill(int pid, int sig)                  { (void)pid; (void)sig; return -1; }
void _exit(int status)                       { (void)status; for (;;) { } }

/* Куча для malloc (сейчас не используется): от конца .bss до зарезервированного стека */
extern uint8_t _end;            /* из линкер-скрипта */
extern uint8_t _estack;         /* из линкер-скрипта */
extern uint32_t _Min_Stack_Size;
static uint8_t *heap_end = 0;

void *_sbrk(ptrdiff_t incr)
{
    const uint8_t *limit = &_estack - (uint32_t)&_Min_Stack_Size;
    if (heap_end == 0) {
        heap_end = &_end;
    }
    if (heap_end + incr > limit) {
        return (void *)-1;      /* errno не трогаем: он тянет за собой структуры stdio (~400 байт ОЗУ) */
    }
    uint8_t *prev = heap_end;
    heap_end += incr;
    return prev;
}
