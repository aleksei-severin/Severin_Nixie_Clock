cmake_minimum_required(VERSION 3.22)

# Тулчейн задаётся в CMakePresets.json; на случай сборки без пресетов — подставим здесь
if(NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/cmake/gcc-arm-none-eabi.cmake")
endif()

project(Nixie_Clock_V3.9 C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)                      # gnu11
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)           # для подсказок IntelliSense / clangd

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Оптимизация по конфигурациям (заменяем стандартные -O3 -DNDEBUG от CMake).
# Отладочная информация (-g3) не попадает во флеш, поэтому есть и в Release:
# прошивку Release можно отлаживать в VS Code.
#
# Debug (-Og) помещается во флеш: около 54 КБ из 63 (после перевода мелодий
# в двоичный формат). Пресета для него пока нет.
set(CMAKE_C_FLAGS_DEBUG     "-Og -g3")
set(CMAKE_C_FLAGS_RELEASE   "-Os -g3")
set(CMAKE_ASM_FLAGS_DEBUG   "-g3")
set(CMAKE_ASM_FLAGS_RELEASE "-g3")

# LTO по умолчанию включён: код меньше и быстрее (до перевода мелодий в двоичный
# формат без LTO прошивка не помещалась во флеш).
option(NIXIE_LTO "Link-time optimization" ON)

# ---------------------------------------------------------------------------
# Исходники — тот же набор файлов, что был в проекте Keil
# ---------------------------------------------------------------------------
set(APP_SOURCES
    Src/main.c
    Src/stm32f1xx_it.c
    Src/stm32f1xx_hal_msp.c
    Src/system_stm32f1xx.c
    Src/i2c_er.c
    Src/gcc_support.c
    MyLibs/DS3231.c
    MyLibs/rtttl.c
    MyLibs/melody.c
    MyLibs/ws2812.c
    MyLibs/HV509.c
    Src/melodies.c          # создаётся из melodies/melodies_rtttl.c, см. ниже
)

# ---------------------------------------------------------------------------
# Мелодии: тексты RTTTL из melodies/melodies_rtttl.c переводятся в двоичный формат
# (Src/melodies.c, Inc/melodies.h) скриптом tools/rtttl2bin.py при каждом его
# изменении. melodies_rtttl.c записан на C только ради подсветки в VS Code и сам
# не компилируется, поэтому его нет в APP_SOURCES. Готовые файлы лежат в
# репозитории, так что без Python проект тоже собирается, только правки мелодий
# в прошивку не попадут.
# ---------------------------------------------------------------------------
set(MELODIES_SRC ${CMAKE_CURRENT_SOURCE_DIR}/melodies/melodies_rtttl.c)
set(MELODIES_C   ${CMAKE_CURRENT_SOURCE_DIR}/Src/melodies.c)
set(MELODIES_H   ${CMAKE_CURRENT_SOURCE_DIR}/Inc/melodies.h)
set(RTTTL2BIN    ${CMAKE_CURRENT_SOURCE_DIR}/tools/rtttl2bin.py)
set(NOTES_H      ${CMAKE_CURRENT_SOURCE_DIR}/MyLibs/notes.h)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_custom_command(
        OUTPUT  ${MELODIES_C} ${MELODIES_H}
        COMMAND Python3::Interpreter ${RTTTL2BIN} ${MELODIES_SRC} ${NOTES_H} ${MELODIES_C} ${MELODIES_H}
        DEPENDS ${MELODIES_SRC} ${RTTTL2BIN} ${NOTES_H}
        COMMENT "Мелодии: melodies/melodies_rtttl.c -> Src/melodies.c"
        VERBATIM
    )
else()
    message(WARNING "Python 3 не найден: мелодии берутся из готового Src/melodies.c, "
                    "правки melodies/melodies_rtttl.c в прошивку не попадут")
endif()

set(HAL_DIR Drivers/STM32F1xx_HAL_Driver/Src)
set(HAL_SOURCES
    ${HAL_DIR}/stm32f1xx_hal.c
    ${HAL_DIR}/stm32f1xx_hal_adc.c
    ${HAL_DIR}/stm32f1xx_hal_adc_ex.c
    ${HAL_DIR}/stm32f1xx_hal_cortex.c
    ${HAL_DIR}/stm32f1xx_hal_dma.c
    ${HAL_DIR}/stm32f1xx_hal_flash.c
    ${HAL_DIR}/stm32f1xx_hal_flash_ex.c
    ${HAL_DIR}/stm32f1xx_hal_gpio.c
    ${HAL_DIR}/stm32f1xx_hal_gpio_ex.c
    ${HAL_DIR}/stm32f1xx_hal_i2c.c
    ${HAL_DIR}/stm32f1xx_hal_pwr.c
    ${HAL_DIR}/stm32f1xx_hal_rcc.c
    ${HAL_DIR}/stm32f1xx_hal_rcc_ex.c
    ${HAL_DIR}/stm32f1xx_hal_spi.c
    ${HAL_DIR}/stm32f1xx_hal_spi_ex.c
    ${HAL_DIR}/stm32f1xx_hal_tim.c
    ${HAL_DIR}/stm32f1xx_hal_tim_ex.c
)

set(STARTUP_SOURCE Startup/startup_stm32f103xb.s)
set(LINKER_SCRIPT  ${CMAKE_CURRENT_SOURCE_DIR}/STM32F103C8Tx_FLASH.ld)

add_executable(${PROJECT_NAME} ${APP_SOURCES} ${HAL_SOURCES} ${STARTUP_SOURCE})

target_compile_definitions(${PROJECT_NAME} PRIVATE
    USE_HAL_DRIVER
    STM32F103xB
)

target_include_directories(${PROJECT_NAME} PRIVATE
    Inc
    MyLibs
    Drivers/STM32F1xx_HAL_Driver/Inc
    Drivers/STM32F1xx_HAL_Driver/Inc/Legacy
    Drivers/CMSIS/Device/ST/STM32F1xx/Include
    Drivers/CMSIS/Include
)

set(MCU_FLAGS -mcpu=cortex-m3 -mthumb -mfloat-abi=soft)

target_compile_options(${PROJECT_NAME} PRIVATE
    ${MCU_FLAGS}
    -ffunction-sections
    -fdata-sections
    -fno-strict-aliasing
    -Wall
)

target_link_options(${PROJECT_NAME} PRIVATE
    ${MCU_FLAGS}
    -T${LINKER_SCRIPT}
    --specs=nano.specs
    --specs=nosys.specs
    -Wl,--gc-sections
    -Wl,-Map=${PROJECT_NAME}.map,--cref
    -Wl,--print-memory-usage
    -Wl,--no-warn-rwx-segments
)
set_target_properties(${PROJECT_NAME} PROPERTIES LINK_DEPENDS ${LINKER_SCRIPT})

if(NIXIE_LTO)
    target_compile_options(${PROJECT_NAME} PRIVATE -flto)
    target_link_options(${PROJECT_NAME} PRIVATE -flto)
endif()

# ---------------------------------------------------------------------------
# Время сборки. После прошивки через OpenOCD часы получают точное текущее время
# (tools/openocd_time.tcl). Если его нет (STM32CubeProgrammer, отладчик), часы
# после программного сброса ставят время компиляции main.c (__DATE__/__TIME__,
# макросы BUILD_* в DS3231.h, см. Set_Default()). Макросы раскрываются при
# компиляции того файла, где использованы, поэтому они есть только в main.c,
# а main.c перекомпилируется при каждой сборке.
# ---------------------------------------------------------------------------
set(BUILD_TIME_STAMP ${CMAKE_BINARY_DIR}/build_time.stamp)
add_custom_command(
    OUTPUT     ${CMAKE_BINARY_DIR}/always_rebuild.marker    # файл никогда не создаётся, поэтому команда выполняется всегда
    BYPRODUCTS ${BUILD_TIME_STAMP}
    COMMAND    ${CMAKE_COMMAND} -E touch ${BUILD_TIME_STAMP}
    COMMENT    "Обновляю время сборки (main.c будет перекомпилирован)"
)
add_custom_target(build_time_stamp DEPENDS ${CMAKE_BINARY_DIR}/always_rebuild.marker)
add_dependencies(${PROJECT_NAME} build_time_stamp)
set_source_files_properties(Src/main.c PROPERTIES OBJECT_DEPENDS ${BUILD_TIME_STAMP})

# ---------------------------------------------------------------------------
# После сборки: .hex и .bin для прошивальщиков, размер в консоль
# ---------------------------------------------------------------------------
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex   $<TARGET_FILE:${PROJECT_NAME}> ${PROJECT_NAME}.hex
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${PROJECT_NAME}> ${PROJECT_NAME}.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${PROJECT_NAME}>
    COMMENT "Создаю ${PROJECT_NAME}.hex и ${PROJECT_NAME}.bin"
)
