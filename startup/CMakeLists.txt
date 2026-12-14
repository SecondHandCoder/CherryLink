# Startup module

add_library(startup_headers INTERFACE)
target_include_directories(startup_headers INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

# Bootloader uses minimal C-only Reset_Handler in boot_main.c
add_library(startup_boot OBJECT
    startup.c
)
target_link_libraries(startup_boot PRIVATE
    startup_headers
    board_device
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_boot
)

# Application Debug startup
add_library(startup_app_debug OBJECT
    startup.c
    gcc/startup_ch32f20x_app.s
    gcc/syscalls.c
)
target_link_libraries(startup_app_debug PRIVATE
    startup_headers
    board_device
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_app_debug
)

# Application Release startup
add_library(startup_app_release OBJECT
    startup.c
    gcc/startup_ch32f20x_app.s
    gcc/syscalls.c
)
target_link_libraries(startup_app_release PRIVATE
    startup_headers
    board_device
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_app_release
)
