# Toolchain-файл CMake для Arm GNU Toolchain (arm-none-eabi-gcc).
# Компилятор ищется в PATH. Если он установлен в другое место, задайте
# переменную окружения ARM_TOOLCHAIN_PATH (папка, где лежит bin/arm-none-eabi-gcc).

set(CMAKE_SYSTEM_NAME      Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(TOOLCHAIN_PREFIX arm-none-eabi-)

if(DEFINED ENV{ARM_TOOLCHAIN_PATH})
    set(TOOLCHAIN_BIN "$ENV{ARM_TOOLCHAIN_PATH}/bin/")
else()
    set(TOOLCHAIN_BIN "")
endif()

if(CMAKE_HOST_WIN32)
    set(EXE_SUFFIX ".exe")
else()
    set(EXE_SUFFIX "")
endif()

set(CMAKE_C_COMPILER   "${TOOLCHAIN_BIN}${TOOLCHAIN_PREFIX}gcc${EXE_SUFFIX}")
set(CMAKE_ASM_COMPILER "${TOOLCHAIN_BIN}${TOOLCHAIN_PREFIX}gcc${EXE_SUFFIX}")
set(CMAKE_CXX_COMPILER "${TOOLCHAIN_BIN}${TOOLCHAIN_PREFIX}g++${EXE_SUFFIX}")
set(CMAKE_OBJCOPY      "${TOOLCHAIN_BIN}${TOOLCHAIN_PREFIX}objcopy${EXE_SUFFIX}" CACHE FILEPATH "objcopy")
set(CMAKE_SIZE         "${TOOLCHAIN_BIN}${TOOLCHAIN_PREFIX}size${EXE_SUFFIX}"    CACHE FILEPATH "size")

set(CMAKE_EXECUTABLE_SUFFIX_C   ".elf")
set(CMAKE_EXECUTABLE_SUFFIX_ASM ".elf")

# При проверке компилятора CMake не должен пытаться собрать программу для ПК
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
