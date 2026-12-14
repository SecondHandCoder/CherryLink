# CMSIS-DAP protocol and SWD/JTAG implementation

add_library(cmsis_dap_headers INTERFACE)
target_include_directories(cmsis_dap_headers INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

set(CMSIS_DAP_SOURCES
    dap_main.c
    dap_vendor.c
    jtag.c
    swd.c
)

add_library(cmsis_dap_debug OBJECT ${CMSIS_DAP_SOURCES})
target_include_directories(cmsis_dap_debug PRIVATE
    "${CMAKE_SOURCE_DIR}/application"
)
target_link_libraries(cmsis_dap_debug PRIVATE
    cmsis_dap_headers
    prog_headers
    board_device
    board_drivers_headers
    cherryusb_app_headers
    rtthread_headers
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_app_debug
)

add_library(cmsis_dap_release OBJECT ${CMSIS_DAP_SOURCES})
target_include_directories(cmsis_dap_release PRIVATE
    "${CMAKE_SOURCE_DIR}/application"
)
target_link_libraries(cmsis_dap_release PRIVATE
    cmsis_dap_headers
    prog_headers
    board_device
    board_drivers_headers
    cherryusb_app_headers
    rtthread_headers
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_app_release
)
