/*
 * Линкер-скрипт для STM32F103C8T6 (64 КБ флеша, 20 КБ ОЗУ), GCC.
 *
 * Последняя страница флеша (0x0800FC00, 1 КБ) отдана под настройки часов
 * (MY_FLASH_PAGE_ADDR в main.c). Код туда не попадёт: если прошивка вырастет
 * больше 63 КБ, сборка остановится с ошибкой "region `FLASH' overflowed",
 * а не испортит себя при первом сохранении настроек.
 */

ENTRY(Reset_Handler)

/* Верх стека = конец ОЗУ */
_estack = ORIGIN(RAM) + LENGTH(RAM);

/* Минимальные размеры, как были в Keil (startup_stm32f103xb.s): стек 1 КБ, куча 512 байт */
_Min_Heap_Size  = 0x200;
_Min_Stack_Size = 0x400;

MEMORY
{
  RAM      (xrw) : ORIGIN = 0x20000000, LENGTH = 20K
  FLASH    (rx)  : ORIGIN = 0x08000000, LENGTH = 63K
  SETTINGS (r)   : ORIGIN = 0x0800FC00, LENGTH = 1K   /* страница настроек, см. FLASH_WriteSettings() */
}

/* Адрес страницы настроек доступен из кода как символ, если понадобится */
_settings_start = ORIGIN(SETTINGS);
_settings_end   = ORIGIN(SETTINGS) + LENGTH(SETTINGS);

SECTIONS
{
  /* Таблица векторов прерываний — в начало флеша */
  .isr_vector :
  {
    . = ALIGN(4);
    KEEP(*(.isr_vector))
    . = ALIGN(4);
  } >FLASH

  /* Код */
  .text :
  {
    . = ALIGN(4);
    *(.text)
    *(.text*)
    *(.glue_7)
    *(.glue_7t)
    *(.eh_frame)

    KEEP (*(.init))
    KEEP (*(.fini))

    . = ALIGN(4);
    _etext = .;
  } >FLASH

  /* Константы: строки мелодий, таблицы и т.п. */
  .rodata :
  {
    . = ALIGN(4);
    *(.rodata)
    *(.rodata*)
    . = ALIGN(4);
  } >FLASH

  .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } >FLASH
  .ARM : {
    __exidx_start = .;
    *(.ARM.exidx*)
    __exidx_end = .;
  } >FLASH

  .preinit_array :
  {
    PROVIDE_HIDDEN (__preinit_array_start = .);
    KEEP (*(.preinit_array*))
    PROVIDE_HIDDEN (__preinit_array_end = .);
  } >FLASH

  .init_array :
  {
    PROVIDE_HIDDEN (__init_array_start = .);
    KEEP (*(SORT(.init_array.*)))
    KEEP (*(.init_array*))
    PROVIDE_HIDDEN (__init_array_end = .);
  } >FLASH

  .fini_array :
  {
    PROVIDE_HIDDEN (__fini_array_start = .);
    KEEP (*(SORT(.fini_array.*)))
    KEEP (*(.fini_array*))
    PROVIDE_HIDDEN (__fini_array_end = .);
  } >FLASH

  /* Время от программатора (prog_time в main.c): первые 16 байт ОЗУ. Адрес
     жёстко задан и в tools/openocd_time.tcl. NOLOAD и место вне .data/.bss:
     стартовый код эти байты не трогает, и они переживают программный сброс. */
  .prog_time (NOLOAD) :
  {
    KEEP(*(.prog_time))
  } >RAM
  ASSERT(ADDR(.prog_time) == 0x20000000 && SIZEOF(.prog_time) == 16,
         "prog_time должен лежать в 0x20000000 (см. tools/openocd_time.tcl)")

  /* Откуда стартовый код копирует инициализированные переменные */
  _sidata = LOADADDR(.data);

  /* Инициализированные переменные: живут в ОЗУ, начальные значения — во флеше */
  .data :
  {
    . = ALIGN(4);
    _sdata = .;
    *(.data)
    *(.data*)
    . = ALIGN(4);
    _edata = .;
  } >RAM AT> FLASH

  /* Обнуляемые переменные */
  . = ALIGN(4);
  .bss :
  {
    _sbss = .;
    __bss_start__ = _sbss;
    *(.bss)
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
    __bss_end__ = _ebss;
  } >RAM

  /* Проверка, что куча и стек помещаются в оставшееся ОЗУ */
  ._user_heap_stack :
  {
    . = ALIGN(8);
    PROVIDE ( end = . );
    PROVIDE ( _end = . );
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(8);
  } >RAM

  .ARM.attributes 0 : { *(.ARM.attributes) }
}
