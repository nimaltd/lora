# The host tests, a CMake project of their own: python test/run_tests.py builds
# and runs them. The CMakeLists.txt at the top of the repository is the one for
# your application, and has nothing of the tests.
cmake_minimum_required(VERSION 3.16)
project(lora_tests LANGUAGES C)
enable_testing()

# The tests play hours of a network's life, which takes three times as long without -O2.
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# Unity is vendored in test/unity. It is third party code, so it is built as its
# own target and is deliberately left out of this project's -Werror.
add_library(unity STATIC unity/unity.c)
target_include_directories(unity PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/unity)
target_compile_definitions(unity PUBLIC UNITY_SUPPORT_64)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set(LORA_WARNINGS -Wall -Wextra -Wpedantic -Werror -Wundef -Wformat -Wformat-security)
endif()

if(NOT WIN32)
    set(LORA_MATH m)
endif()

file(GLOB LORA_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/../src/*.c)
file(GLOB LORA_TESTS ${CMAKE_CURRENT_SOURCE_DIR}/*.c)

# The stub main.h stands in for your project's, and the osal in fake/ for the real one,
# which has its own tests. fake_air.c has the clock, the HAL and some nodes that hear each
# other, and the other fake_ files have a chip of each family.
function(lora_suite name)
    add_executable(test_${name} ${LORA_TESTS} ${LORA_SOURCES})
    target_include_directories(test_${name} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/../src
        ${CMAKE_CURRENT_SOURCE_DIR}/stub
        ${CMAKE_CURRENT_SOURCE_DIR}/fake)
    target_compile_features(test_${name} PRIVATE c_std_11)
    target_compile_definitions(test_${name} PRIVATE ${ARGN})
    target_compile_options(test_${name} PRIVATE ${LORA_WARNINGS})
    target_link_libraries(test_${name} PRIVATE unity ${LORA_MATH})
    add_test(NAME ${name} COMMAND test_${name})

    # A fault that never lets a loop end fails here, not hangs.
    set_tests_properties(${name} PROPERTIES TIMEOUT 300)
endfunction()

# The first line is the guard of lora_config.h, so that file is skipped and the settings
# are those of the build.
function(lora_suite_with name chip pa tcxo frequency range network key hops data_max room)
    lora_suite(${name}
        LORA_CONFIG_H
        LORA_CHIP=LORA_CHIP_${chip}
        LORA_SPI=hspi2
        LORA_CS_PORT=LORA_CS_GPIO_Port
        LORA_CS_PIN=LORA_CS_Pin
        LORA_BUSY_PORT=LORA_BUSY_GPIO_Port
        LORA_BUSY_PIN=LORA_BUSY_Pin
        LORA_PA=LORA_PA_${pa}
        LORA_TCXO_MV=${tcxo}
        LORA_FREQUENCY=${frequency}
        LORA_POWER=10
        LORA_RANGE=LORA_RANGE_${range}
        LORA_USE_NETWORK=${network}
        LORA_NETWORK=200U
        LORA_TRIES=4U
        LORA_HOPS=${hops}
        LORA_USE_KEY=${key}
        LORA_DATA_MAX=${data_max}
        LORA_INBOX=${room}
        LORA_OUTBOX=${room}
        LORA_PEERS=${room}
        "LORA_LR11XX_SWITCH=0x0FU,0x01U,0x02U,0x04U,0x08U,0x06U"
        ${ARGN})
endfunction()

set(LORA_RESET LORA_RESET_PORT=LORA_RESET_GPIO_Port LORA_RESET_PIN=LORA_RESET_Pin)

# The settings users get first.
lora_suite(shipped)

# Every chip with every way to use it. The key goes with little room and without an RTOS.
foreach(chip SX127X SX126X LLCC68 SX128X LR11XX)
    string(TOLOWER ${chip} name)
    set(hz 868000000U)
    if(chip STREQUAL "SX128X")
        set(hz 2450000000U)
    endif()
    lora_suite_with(${name}_net ${chip} HIGH 0 ${hz} NORMAL 1 0 3U 64U 4U
        LORA_DCDC=1 LORA_DIO2_SWITCH=1 LORA_LOOP_MS=50U ${LORA_RESET})
    lora_suite_with(${name}_key ${chip} LOW 1800 ${hz} FAST 1 1 1U 240U 2U
        LORA_DCDC=0 LORA_DIO2_SWITCH=0 LORA_LOOP_MS=20U AIR_PAUSE_US=50U ${LORA_RESET})
    lora_suite_with(${name}_raw ${chip} HIGH 3300 ${hz} FAST 0 0 0U 255U 3U
        LORA_DCDC=1 LORA_DIO2_SWITCH=1 LORA_LOOP_MS=50U ${LORA_RESET})
endforeach()

# Far and slow, no relays, 433 MHz, 2.4 GHz with a chip that has both, and no RESET pin.
lora_suite_with(sx126x_far SX126X HIGH 0 433000000U FAR 1 0 2U 248U 8U
    LORA_DCDC=1 LORA_DIO2_SWITCH=1 LORA_LOOP_MS=1000U ${LORA_RESET})
lora_suite_with(sx126x_near SX126X HIGH 0 433000000U NORMAL 1 1 0U 32U 1U
    LORA_DCDC=1 LORA_DIO2_SWITCH=1 LORA_LOOP_MS=5U ${LORA_RESET})
lora_suite_with(sx127x_no_reset SX127X HIGH 0 433000000U FAST 1 0 3U 64U 4U
    LORA_DCDC=1 LORA_DIO2_SWITCH=1 LORA_LOOP_MS=50U)
lora_suite_with(lr11xx_high LR11XX LOW 0 2450000000U NORMAL 1 0 3U 64U 4U
    LORA_DCDC=1 LORA_DIO2_SWITCH=1 LORA_LOOP_MS=50U ${LORA_RESET})
