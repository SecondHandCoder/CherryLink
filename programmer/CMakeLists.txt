# SPI/I2C/Microwire Programmer module

add_library(prog_headers INTERFACE)
target_include_directories(prog_headers INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

set(PROG_SOURCES
    prog_main.c
    prog_spi.c
    prog_i2c.c
    prog_mw.c
)

add_library(prog_debug OBJECT ${PROG_SOURCES})
target_include_directories(prog_debug PRIVATE
    "${CMAKE_SOURCE_DIR}/application"
    "${CMAKE_SOURCE_DIR}/cmsis-dap"
)
target_link_libraries(prog_debug PRIVATE
    prog_headers
    board_device
    board_drivers_headers
    cherryusb_app_headers
    rtthread_headers
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_app_debug
)

add_library(prog_release OBJECT ${PROG_SOURCES})
target_include_directories(prog_release PRIVATE
    "${CMAKE_SOURCE_DIR}/application"
    "${CMAKE_SOURCE_DIR}/cmsis-dap"
)
target_link_libraries(prog_release PRIVATE
    prog_headers
    board_device
    board_drivers_headers
    cherryusb_app_headers
    rtthread_headers
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_app_release
)
