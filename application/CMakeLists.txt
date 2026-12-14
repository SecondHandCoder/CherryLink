# CherryLink Application targets (Debug and Release at 0x08002000)

set(APP_SOURCES
    app_main.c
    app_led.c
    usb_app.c
    usb_desc.c
    usb_dap.c
    usb_cdc.c
    usb_sdcard.c
)

set(_app_lds "${CMAKE_SOURCE_DIR}/linker/CherryLinkApp.lds")

function(cherrylink_define_app_target target_name profile_target startup_obj board_obj dap_obj prog_obj usb_obj rtos_obj)
    add_executable(${target_name} ${APP_SOURCES})

    target_include_directories(${target_name} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    target_link_libraries(${target_name} PRIVATE
        ${startup_obj}
        ${board_obj}
        ${dap_obj}
        ${prog_obj}
        ${usb_obj}
        ${rtos_obj}
        board_device
        board_drivers_headers
        board_rtos_headers
        startup_headers
        cmsis_dap_headers
        prog_headers
        cherryusb_app_headers
        rtthread_headers
        cmsis_core
        cherrylink_common_flags
        ${profile_target}
    )

    set_target_properties(${target_name} PROPERTIES LINK_DEPENDS "${_app_lds}")

    target_link_options(${target_name} PRIVATE
        -T "${_app_lds}"
        -Wl,-e,Reset_Handler
        -Wl,-Map=${CHERRYLINK_OUTPUT_DIR}/${target_name}.map
    )

    cherrylink_add_firmware_artifacts(${target_name})
endfunction()

cherrylink_define_app_target(
    CherryLinkApp_Debug
    cherrylink_profile_app_debug
    startup_app_debug
    board_app_debug
    cmsis_dap_debug
    prog_debug
    cherryusb_app_debug
    rtthread_debug
)

cherrylink_define_app_target(
    CherryLinkApp_Release
    cherrylink_profile_app_release
    startup_app_release
    board_app_release
    cmsis_dap_release
    prog_release
    cherryusb_app_release
    rtthread_release
)
