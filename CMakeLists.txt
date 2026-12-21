cmake_minimum_required(VERSION 3.20)
project(amplifier_power_controller LANGUAGES C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_library(controller_logic STATIC
    src/ac_monitor.c
    src/audio_detector.c
    src/sequencer.c
)
target_include_directories(controller_logic PUBLIC src)
target_compile_options(controller_logic PRIVATE -Wall -Wextra -Werror)

if(NOT CMAKE_CROSSCOMPILING)
    include(CTest)
    if(BUILD_TESTING)
        add_executable(controller_test tests/controller_test.c)
        target_link_libraries(controller_test PRIVATE controller_logic)
        target_compile_options(controller_test PRIVATE -Wall -Wextra -Werror)
        add_test(NAME controller_test COMMAND controller_test)
    endif()
    return()
endif()

include(FetchContent)
FetchContent_Declare(hss_framework
    GIT_REPOSITORY https://github.com/veskotr/stm32-baremetal-framework.git
    GIT_TAG v0.8.0
)
FetchContent_MakeAvailable(hss_framework)

# Reuse the reference startup, CMSIS and HAL baseline without mutating HSS.
include(cmake/stage-board.cmake)
list(PREPEND HSS_BOARD_PATHS "${CMAKE_CURRENT_BINARY_DIR}/boards")
hss_add_firmware(amplifier_power_controller
    BOARD subwoofer_c011
    CONFIG hss.conf
    src/main.c
    src/board_io.c
    src/audio_adc.c
)
target_link_libraries(amplifier_power_controller PRIVATE controller_logic)
target_compile_options(controller_logic PRIVATE -mcpu=cortex-m0plus -mthumb -mfloat-abi=soft)
target_compile_options(amplifier_power_controller PRIVATE -Wall -Wextra -Werror)
