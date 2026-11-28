# Third-party libraries (CMSIS_6, CherryUSB, RT-Thread)

# CMSIS 6 Core headers
add_library(cmsis_core INTERFACE)
target_include_directories(cmsis_core SYSTEM INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/CMSIS_6/CMSIS/Core/Include"
)

# CherryUSB header interfaces
add_library(cherryusb_boot_headers INTERFACE)
target_include_directories(cherryusb_boot_headers SYSTEM INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/cherry-usb"
    "${CMAKE_CURRENT_SOURCE_DIR}/cherry-usb/common"
    "${CMAKE_CURRENT_SOURCE_DIR}/cherry-usb/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/cherry-usb/port/ch32/ch32hs"
)

add_library(cherryusb_app_headers INTERFACE)
target_include_directories(cherryusb_app_headers SYSTEM INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/cherry-usb"
    "${CMAKE_CURRENT_SOURCE_DIR}/cherry-usb/class/cdc"
    "${CMAKE_CURRENT_SOURCE_DIR}/cherry-usb/class/msc"
    "${CMAKE_CURRENT_SOURCE_DIR}/cherry-usb/common"
    "${CMAKE_CURRENT_SOURCE_DIR}/cherry-usb/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/cherry-usb/port/ch32/ch32hs"
)

# CherryUSB for Bootloader
add_library(cherryusb_boot OBJECT
    cherry-usb/core/usbd_core.c
    cherry-usb/port/ch32/ch32hs/usb_dc_usbhs.c
)
target_include_directories(cherryusb_boot PRIVATE
    "${CMAKE_SOURCE_DIR}/board/device"
    "${CMAKE_SOURCE_DIR}/board/drivers"
)
target_link_libraries(cherryusb_boot PRIVATE
    cherryusb_boot_headers
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_boot
)
target_compile_options(cherryusb_boot PRIVATE -w)

# RT-Thread headers
add_library(rtthread_headers INTERFACE)
target_include_directories(rtthread_headers SYSTEM INTERFACE
    "${CMAKE_SOURCE_DIR}/board/rtos"
    "${CMAKE_CURRENT_SOURCE_DIR}/rt-thread/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/rt-thread/include/klibc"
    "${CMAKE_CURRENT_SOURCE_DIR}/rt-thread/components/drivers/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/rt-thread/components/drivers/include/ipc"
    "${CMAKE_CURRENT_SOURCE_DIR}/rt-thread/components/finsh"
)

set(RTTHREAD_CORE_SOURCES
    rt-thread/src/scheduler_up.c
    rt-thread/src/clock.c
    rt-thread/src/idle.c
    rt-thread/src/ipc.c
    rt-thread/src/irq.c
    rt-thread/src/kservice.c
    rt-thread/src/mem.c
    rt-thread/src/mempool.c
    rt-thread/src/object.c
    rt-thread/src/thread.c
    rt-thread/src/timer.c
    rt-thread/src/scheduler_comm.c
    rt-thread/src/cpu_up.c
    rt-thread/src/defunct.c
    rt-thread/src/components.c
    rt-thread/src/klibc/kerrno.c
    rt-thread/src/klibc/kstdio.c
    rt-thread/src/klibc/kstring.c
    rt-thread/src/klibc/rt_vsnprintf_tiny.c
    rt-thread/src/klibc/rt_vsscanf.c
    rt-thread/libcpu/arm/common/atomic_arm.c
    rt-thread/libcpu/arm/cortex-m3/cpuport.c
    rt-thread/libcpu/arm/cortex-m3/context_gcc.S
    rt-thread/components/drivers/ipc/ringbuffer.c
    rt-thread/components/drivers/ipc/completion_comm.c
    rt-thread/components/drivers/ipc/completion_up.c
    rt-thread/components/drivers/core/device.c
)

set(RTTHREAD_FINSH_SOURCES
    rt-thread/components/drivers/serial/dev_serial.c
    rt-thread/components/finsh/shell.c
    rt-thread/components/finsh/msh.c
    rt-thread/components/finsh/msh_parse.c
    rt-thread/components/finsh/cmd.c
)

# RT-Thread for Application Debug
add_library(rtthread_debug OBJECT
    ${RTTHREAD_CORE_SOURCES}
    ${RTTHREAD_FINSH_SOURCES}
)
target_link_libraries(rtthread_debug PRIVATE
    rtthread_headers
    cherrylink_common_flags
    cherrylink_profile_app_debug
)
target_compile_options(rtthread_debug PRIVATE -w)

# RT-Thread for Application Release
add_library(rtthread_release OBJECT
    ${RTTHREAD_CORE_SOURCES}
)
target_link_libraries(rtthread_release PRIVATE
    rtthread_headers
    cherrylink_common_flags
    cherrylink_profile_app_release
)
target_compile_options(rtthread_release PRIVATE -w)

set(CHERRYUSB_APP_SOURCES
    cherry-usb/class/cdc/usbd_cdc_acm.c
    cherry-usb/class/msc/usbd_msc.c
    cherry-usb/core/usbd_core.c
    cherry-usb/port/ch32/ch32hs/usb_dc_usbhs.c
    cherry-usb/osal/usb_osal_rtthread.c
)

# CherryUSB for Application Debug
add_library(cherryusb_app_debug OBJECT ${CHERRYUSB_APP_SOURCES})
target_include_directories(cherryusb_app_debug PRIVATE
    "${CMAKE_SOURCE_DIR}/board/device"
    "${CMAKE_SOURCE_DIR}/board/drivers"
)
target_link_libraries(cherryusb_app_debug PRIVATE
    cherryusb_app_headers
    rtthread_headers
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_app_debug
)
target_compile_options(cherryusb_app_debug PRIVATE -w)

# CherryUSB for Application Release
add_library(cherryusb_app_release OBJECT ${CHERRYUSB_APP_SOURCES})
target_include_directories(cherryusb_app_release PRIVATE
    "${CMAKE_SOURCE_DIR}/board/device"
    "${CMAKE_SOURCE_DIR}/board/drivers"
)
target_link_libraries(cherryusb_app_release PRIVATE
    cherryusb_app_headers
    rtthread_headers
    cmsis_core
    cherrylink_common_flags
    cherrylink_profile_app_release
)
target_compile_options(cherryusb_app_release PRIVATE -w)
