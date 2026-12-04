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
# Debug (-Og) сейчас НЕ помещается во флеш: он на 9–10 КБ больше лимита 63 КБ.
# Он станет пригоден после сжатия мелодий (см. README).
set(CMAKE_C_FLAGS_DEBUG     "-Og -g3")
set(CMAKE_C_FLAGS_RELEASE   "-Os -g3")
set(CMAKE_ASM_FLAGS_DEBUG   "-g3")
set(CMAKE_ASM_FLAGS_RELEASE "-g3")

# Без LTO прошивка на 1,4 КБ больше лимита, поэтому по умолчанию LTO включён.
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
    MyLibs/ws2812.c
    MyLibs/HV509.c
)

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
# Время сборки. После прошивки через SWD (программный сброс) часы выставляют
# в DS3231 время компиляции main.c (__DATE__/__TIME__, см. Set_Default()).
# Чтобы оно было свежим, main.c перекомпилируется при каждой сборке.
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
