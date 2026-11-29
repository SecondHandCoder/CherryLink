cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake")
endif()

project(CherryLink LANGUAGES C ASM)

set(CHERRYLINK_OUTPUT_DIR "${CMAKE_BINARY_DIR}/output")
file(MAKE_DIRECTORY "${CHERRYLINK_OUTPUT_DIR}")

# Common Cortex-M3 compiler and linker flags
add_library(cherrylink_common_flags INTERFACE)
target_compile_options(cherrylink_common_flags INTERFACE
    $<$<COMPILE_LANGUAGE:C>:
        -mcpu=cortex-m3
        -mthumb
        -std=gnu11
        -ffunction-sections
        -fdata-sections
        -fno-common
        -Wall
        -Wextra
        -Wno-unused-parameter
    >
    $<$<COMPILE_LANGUAGE:ASM>:
        -mcpu=cortex-m3
        -mthumb
        -x assembler-with-cpp
    >
)
target_link_options(cherrylink_common_flags INTERFACE
    -mcpu=cortex-m3
    -mthumb
    -nostartfiles
    --specs=nano.specs
    --specs=nosys.specs
    -Wl,--gc-sections
    -Wl,--print-memory-usage
    -Wl,--no-warn-rwx-segments
)

# Profile: Bootloader (8 KB bare-metal)
add_library(cherrylink_profile_boot INTERFACE)
target_compile_definitions(cherrylink_profile_boot INTERFACE
    __BUILD_BOOT__
    __CONFIG_BOOT_SIZE__=0x2000
)
target_compile_options(cherrylink_profile_boot INTERFACE
    $<$<COMPILE_LANGUAGE:C>:-Os>
)

# Profile: Application Debug (RT-Thread FinSH enabled)
add_library(cherrylink_profile_app_debug INTERFACE)
target_compile_definitions(cherrylink_profile_app_debug INTERFACE
    __RTTHREAD__
    __CONFIG_BOOT_SIZE__=0x2000
    DEBUG
    __RT_KERNEL_SOURCE__
)
target_compile_options(cherrylink_profile_app_debug INTERFACE
    $<$<COMPILE_LANGUAGE:C>:-Og -g3>
    $<$<COMPILE_LANGUAGE:ASM>:-g3>
)

# Profile: Application Release (CDC bridge enabled)
add_library(cherrylink_profile_app_release INTERFACE)
target_compile_definitions(cherrylink_profile_app_release INTERFACE
    __RTTHREAD__
    __CONFIG_BOOT_SIZE__=0x2000
    __RT_KERNEL_SOURCE__
)
target_compile_options(cherrylink_profile_app_release INTERFACE
    $<$<COMPILE_LANGUAGE:C>:-Ofast>
)

function(cherrylink_add_firmware_artifacts target_name)
    set_target_properties(${target_name} PROPERTIES
        SUFFIX ".elf"
        RUNTIME_OUTPUT_DIRECTORY "${CHERRYLINK_OUTPUT_DIR}"
    )

    set(_elf "${CHERRYLINK_OUTPUT_DIR}/${target_name}.elf")
    set(_bin "${CHERRYLINK_OUTPUT_DIR}/${target_name}.bin")
    set(_hex "${CHERRYLINK_OUTPUT_DIR}/${target_name}.hex")

    add_custom_command(TARGET ${target_name} POST_BUILD
        COMMAND "${CMAKE_OBJCOPY}" -O binary "${_elf}" "${_bin}"
        COMMAND "${CMAKE_OBJCOPY}" -O ihex "${_elf}" "${_hex}"
        COMMAND "${CMAKE_SIZE}" --format=berkeley "${_elf}"
        COMMENT "Generating ${target_name}.bin/.hex and reporting section sizes"
        VERBATIM
    )
endfunction()

# Modular components
add_subdirectory(third_party)
add_subdirectory(board)
add_subdirectory(startup)
add_subdirectory(programmer)
add_subdirectory(cmsis-dap)
add_subdirectory(bootloader)
add_subdirectory(application)

# Combined Bootloader + Release Application image
set(_merged_bin "${CHERRYLINK_OUTPUT_DIR}/CherryLinkBootApp.bin")
set(_merged_hex "${CHERRYLINK_OUTPUT_DIR}/CherryLinkBootApp.hex")

add_custom_command(
    OUTPUT "${_merged_bin}" "${_merged_hex}"
    COMMAND "${CMAKE_COMMAND}"
        "-DBOOT_ELF=${CHERRYLINK_OUTPUT_DIR}/CherryLinkBoot.elf"
        "-DBOOT_BIN=${CHERRYLINK_OUTPUT_DIR}/CherryLinkBoot.bin"
        "-DAPP_BIN=${CHERRYLINK_OUTPUT_DIR}/CherryLinkApp_Release.bin"
        "-DOUT_BIN=${_merged_bin}"
        "-DOUT_HEX=${_merged_hex}"
        "-DOBJCOPY=${CMAKE_OBJCOPY}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/merge_firmware.cmake"
    DEPENDS CherryLinkBoot CherryLinkApp_Release
    COMMENT "Merging CherryLinkBoot and CherryLinkApp_Release into CherryLinkBootApp.bin/.hex"
    VERBATIM
)

add_custom_target(CherryLinkBootApp ALL
    DEPENDS "${_merged_bin}" "${_merged_hex}"
)
