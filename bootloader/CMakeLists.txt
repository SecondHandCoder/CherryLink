# CherryLink Bootloader target (8 KB at 0x08000000)

add_executable(CherryLinkBoot
    boot_main.c
    boot_usb.c
)

target_include_directories(CherryLinkBoot PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(CherryLinkBoot PRIVATE
    startup_boot
    board_boot
    cherryusb_boot
    board_device
    board_drivers_headers
    startup_headers
    cherryusb_boot_headers
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_boot
)

set(_boot_lds "${CMAKE_SOURCE_DIR}/linker/CherryLinkBoot.lds")
set_target_properties(CherryLinkBoot PROPERTIES LINK_DEPENDS "${_boot_lds}")

target_link_options(CherryLinkBoot PRIVATE
    -T "${_boot_lds}"
    -Wl,-e,Reset_Handler
    -Wl,-Map=${CHERRYLINK_OUTPUT_DIR}/CherryLinkBoot.map
)

cherrylink_add_firmware_artifacts(CherryLinkBoot)
