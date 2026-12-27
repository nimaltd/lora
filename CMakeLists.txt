cmake_minimum_required(VERSION 3.16)

# For a CMake project that does not use libnima. In your CMakeLists.txt:
#
#   add_subdirectory(osal)
#   add_subdirectory(lora)
#   target_link_libraries(${CMAKE_PROJECT_NAME} nimaltd::lora)
#
# INTERFACE on purpose, the same kind of target libnima writes: the sources are
# compiled as part of your own target, so they find main.h and the HAL with your
# include paths and defines. The host tests are a project of their own, in test/.

add_library(lora_lib INTERFACE)
add_library(nimaltd::lora ALIAS lora_lib)

# All of them, for every setting: what lora_config.h does not ask for comes out empty.
target_sources(lora_lib INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/lora.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/lora_net.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/lora_key.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/lora_bus.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/lora_sx127x.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/lora_sx126x.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/lora_sx128x.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/lora_lr11xx.c)
target_include_directories(lora_lib INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(lora_lib INTERFACE c_std_11)

# lora waits through osal. Add it to the build as well, with
# add_subdirectory(osal), before or after this one.
target_link_libraries(lora_lib INTERFACE nimaltd::osal)
