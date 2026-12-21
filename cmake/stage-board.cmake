set(reference_board "${hss_framework_SOURCE_DIR}/examples/boards/stm32c011j6_minimal")
if(NOT EXISTS "${reference_board}/stm32c011j6_minimal.ioc")
    message(FATAL_ERROR "The selected HSS revision is missing its STM32C011J6Mx reference board.")
endif()
set(board_overlay "${PROJECT_SOURCE_DIR}/boards/subwoofer_c011")
set(subwoofer_board "${CMAKE_CURRENT_BINARY_DIR}/boards/subwoofer_c011")
file(COPY
    "${reference_board}/Core"
    "${reference_board}/Drivers"
    "${reference_board}/STM32C011xx_FLASH.ld"
    "${reference_board}/startup_stm32c011xx.s"
    DESTINATION "${subwoofer_board}"
    PATTERN "stm32c0xx_hal_conf.h" EXCLUDE
)
file(READ "${reference_board}/stm32c011j6_minimal.ioc" board_ioc)
string(REPLACE "stm32c011j6_minimal" "subwoofer_c011" board_ioc "${board_ioc}")
file(CONFIGURE OUTPUT "${subwoofer_board}/subwoofer_c011.ioc" CONTENT "${board_ioc}" @ONLY)
configure_file("${board_overlay}/board_roles.cmake"
    "${subwoofer_board}/board_roles.cmake" COPYONLY)
configure_file("${board_overlay}/iwdg.h"
    "${subwoofer_board}/Core/Inc/iwdg.h" COPYONLY)

set(hal_conf "${subwoofer_board}/Core/Inc/stm32c0xx_hal_conf.h")
file(READ "${reference_board}/Core/Inc/stm32c0xx_hal_conf.h" hal_config)
foreach(module ADC IWDG TIM)
    string(REGEX REPLACE "/\\*[ \t]*#define HAL_${module}_MODULE_ENABLED[ \t]*\\*/"
        "#define HAL_${module}_MODULE_ENABLED" hal_config "${hal_config}")
endforeach()
file(CONFIGURE OUTPUT "${hal_conf}" CONTENT "${hal_config}" @ONLY)
file(GLOB_RECURSE hal_overlay RELATIVE "${board_overlay}/hal" CONFIGURE_DEPENDS
    "${board_overlay}/hal/*")
foreach(hal_file IN LISTS hal_overlay)
    configure_file("${board_overlay}/hal/${hal_file}"
        "${subwoofer_board}/Drivers/STM32C0xx_HAL_Driver/${hal_file}" COPYONLY)
endforeach()
