# CMake script mode (-P) helper to merge Bootloader and Release Application images.
#
# Required variables:
#   BOOT_ELF  - Path to Bootloader ELF file
#   BOOT_BIN  - Path to Bootloader binary file
#   APP_BIN   - Path to Release Application binary file
#   OUT_BIN   - Path to merged output binary file
#   OUT_HEX   - Path to merged output Intel HEX file
#   OBJCOPY   - Path to arm-none-eabi-objcopy

foreach(_var IN ITEMS BOOT_ELF BOOT_BIN APP_BIN OUT_BIN OUT_HEX OBJCOPY)
    if(NOT DEFINED ${_var} OR "${${_var}}" STREQUAL "")
        message(FATAL_ERROR "merge_firmware.cmake: missing required variable '${_var}'")
    endif()
endforeach()

set(BOOT_PARTITION_SIZE 8192)
set(FLASH_TOTAL_SIZE 131072)

if(NOT EXISTS "${BOOT_ELF}")
    message(FATAL_ERROR "Boot ELF not found: ${BOOT_ELF}")
endif()
if(NOT EXISTS "${BOOT_BIN}")
    message(FATAL_ERROR "Boot BIN not found: ${BOOT_BIN}")
endif()
if(NOT EXISTS "${APP_BIN}")
    message(FATAL_ERROR "App BIN not found: ${APP_BIN}")
endif()

file(SIZE "${BOOT_BIN}" _boot_size)
file(SIZE "${APP_BIN}" _app_size)

if(_boot_size GREATER BOOT_PARTITION_SIZE)
    message(FATAL_ERROR "Boot binary exceeds 8 KB partition: ${_boot_size} > ${BOOT_PARTITION_SIZE} bytes")
endif()

get_filename_component(_out_dir "${OUT_BIN}" DIRECTORY)
file(MAKE_DIRECTORY "${_out_dir}")
set(_boot_padded_bin "${_out_dir}/.CherryLinkBoot_padded.tmp.bin")

execute_process(
    COMMAND "${OBJCOPY}" -O binary --pad-to=0x08002000 --gap-fill=0xFF "${BOOT_ELF}" "${_boot_padded_bin}"
    RESULT_VARIABLE _pad_res
)
if(NOT _pad_res EQUAL 0)
    message(FATAL_ERROR "objcopy pad failed with exit code ${_pad_res}")
endif()

file(SIZE "${_boot_padded_bin}" _padded_size)
if(NOT _padded_size EQUAL BOOT_PARTITION_SIZE)
    file(REMOVE "${_boot_padded_bin}")
    message(FATAL_ERROR "Unexpected padded boot size: ${_padded_size} != ${BOOT_PARTITION_SIZE}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E cat "${_boot_padded_bin}" "${APP_BIN}"
    OUTPUT_FILE "${OUT_BIN}"
    RESULT_VARIABLE _cat_res
)
file(REMOVE "${_boot_padded_bin}")
if(NOT _cat_res EQUAL 0)
    message(FATAL_ERROR "cmake -E cat failed with exit code ${_cat_res}")
endif()

file(SIZE "${OUT_BIN}" _merged_size)
math(EXPR _expected_size "${BOOT_PARTITION_SIZE} + ${_app_size}")
if(NOT _merged_size EQUAL _expected_size)
    message(FATAL_ERROR "Merged size mismatch: ${_merged_size} != ${_expected_size}")
endif()
if(_merged_size GREATER FLASH_TOTAL_SIZE)
    message(FATAL_ERROR "Merged firmware exceeds 128 KB flash: ${_merged_size} > ${FLASH_TOTAL_SIZE}")
endif()

execute_process(
    COMMAND "${OBJCOPY}" -I binary -O ihex --change-addresses=0x08000000 "${OUT_BIN}" "${OUT_HEX}"
    RESULT_VARIABLE _hex_res
)
if(NOT _hex_res EQUAL 0)
    message(FATAL_ERROR "objcopy ihex failed with exit code ${_hex_res}")
endif()

math(EXPR _pad_bytes "${BOOT_PARTITION_SIZE} - ${_boot_size}")
message(STATUS "Merged firmware: Boot=${_boot_size} B + Padding=${_pad_bytes} B + App=${_app_size} B => ${_merged_size} B (${OUT_BIN})")
