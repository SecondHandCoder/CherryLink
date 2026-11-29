# CH32F205 Board Support Package (device, drivers, rtos)

add_library(board_device INTERFACE)
target_include_directories(board_device INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/device"
)

add_library(board_drivers_headers INTERFACE)
target_include_directories(board_drivers_headers INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/drivers"
)

add_library(board_rtos_headers INTERFACE)
target_include_directories(board_rtos_headers INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/rtos"
)

# Bootloader BSP drivers
add_library(board_boot OBJECT
    drivers/ch32f205_backup.c
    drivers/ch32f205_clk.c
    drivers/ch32f205_flash.c
    drivers/ch32f205_usb.c
    drivers/ch32f205_crc.c
)
target_link_libraries(board_boot PRIVATE
    board_device
    board_drivers_headers
    cherryusb_boot_headers
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_boot
)

set(BOARD_APP_COMMON_SOURCES
    drivers/ch32f205_backup.c
    drivers/ch32f205_clk.c
    drivers/ch32f205_dap.c
    drivers/ch32f205_prog_bus.c
    drivers/ch32f205_sdio.c
    drivers/ch32f205_time.c
    drivers/ch32f205_cdc_uart.c
    drivers/ch32f205_usb.c
    drivers/ch32f205_watchdog.c
    rtos/ch32f205_rt_thread.c
)

# Application Debug BSP (includes FinSH debug console driver)
add_library(board_app_debug OBJECT
    ${BOARD_APP_COMMON_SOURCES}
    rtos/ch32f205_console.c
)
target_link_libraries(board_app_debug PRIVATE
    board_device
    board_drivers_headers
    board_rtos_headers
    cherryusb_app_headers
    rtthread_headers
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_app_debug
)

# Application Release BSP (excludes FinSH console so USART2 belongs to CDC bridge)
add_library(board_app_release OBJECT
    ${BOARD_APP_COMMON_SOURCES}
)
target_link_libraries(board_app_release PRIVATE
    board_device
    board_drivers_headers
    board_rtos_headers
    cherryusb_app_headers
    rtthread_headers
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_app_release
)
