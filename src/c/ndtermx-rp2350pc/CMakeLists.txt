# ndtermx for the Olimex RP2350pc (docs/c/rp2350pc/README.md, PLAN.md phase 9). A project of its
# own, not a folder of src/c/CMakeLists.txt, which always builds the PC programs. The library
# sources come from the same list as the PC build: src/c/cmake/sources.cmake.
#
# Needs PICO_SDK_PATH at the version in pico-sdk-version.txt, and arm-none-eabi-gcc.
cmake_minimum_required(VERSION 3.13)

file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/pico-sdk-version.txt" RT_PICO_SDK_VERSION LIMIT_COUNT 1)
if(NOT DEFINED ENV{PICO_SDK_PATH})
    message(FATAL_ERROR "PICO_SDK_PATH is not set: see src/c/ndtermx-rp2350pc/README.md")
endif()
# TinyUSB at the commit in tinyusb-version.txt, not the older one inside pico-sdk 2.3.1 (0.18.0):
# - from 0.19.0 it has host drivers for PL2303 beside CDC-ACM, FTDI, CP210x and CH34x
#   (Ronny, 6 December 2026: support all);
# - a master commit, not release 0.21.0 (30 June 2026): 0.21.0 panicked on the board with
#   "buf_ctrl @ 0x50100080 already available" when one FTDI adapter (0403:6001) was plugged in,
#   TinyUSB issue #3874, fixed by commit e20482387575 (PR #4166, 8 October 2026), after 0.21.0.
# Fetched once into the build folder; nothing outside it is changed. PICO_TINYUSB_PATH is read
# by the pico-sdk (src/rp2_common/tinyusb/CMakeLists.txt).
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/tinyusb-version.txt" RT_TINYUSB_VERSION LIMIT_COUNT 1)
set(RT_TINYUSB_DIR "${CMAKE_BINARY_DIR}/tinyusb-${RT_TINYUSB_VERSION}")
if(NOT EXISTS "${RT_TINYUSB_DIR}/src/tusb.h")
    find_package(Git REQUIRED)
    # One commit by its hash: init, fetch that commit only, check it out.
    foreach(RT_STEP IN ITEMS
            "init --quiet"
            "remote add origin https://github.com/hathach/tinyusb.git"
            "fetch --quiet --depth 1 origin ${RT_TINYUSB_VERSION}"
            "checkout --quiet FETCH_HEAD")
        separate_arguments(RT_ARGS UNIX_COMMAND "${RT_STEP}")
        file(MAKE_DIRECTORY "${RT_TINYUSB_DIR}")
        execute_process(COMMAND "${GIT_EXECUTABLE}" ${RT_ARGS} WORKING_DIRECTORY "${RT_TINYUSB_DIR}"
                        RESULT_VARIABLE RT_TINYUSB_STEP)
        if(NOT RT_TINYUSB_STEP EQUAL 0)
            message(FATAL_ERROR "could not get TinyUSB ${RT_TINYUSB_VERSION}: git ${RT_STEP}")
        endif()
    endforeach()
endif()
set(PICO_TINYUSB_PATH "${RT_TINYUSB_DIR}")

set(PICO_BOARD olimex_rp2350pc)
set(PICO_BOARD_HEADER_DIRS "${CMAKE_CURRENT_LIST_DIR}/boards")
include("$ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake")

project(ndtermx_rp2350pc C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

if(NOT PICO_SDK_VERSION_STRING STREQUAL RT_PICO_SDK_VERSION)
    message(FATAL_ERROR "pico-sdk ${PICO_SDK_VERSION_STRING} at $ENV{PICO_SDK_PATH}, but this "
        "build is made with ${RT_PICO_SDK_VERSION} (pico-sdk-version.txt)")
endif()
# The debug build (Ronny, 7 December 2026: "all enhanced debug and logging ... behind a #ifdef
# and make statement so we can compile a clean fast version"). ON: the log (debug_log.c) with
# its ring kept across a restart, on UART0 and on RTT (the SWD wires, pico_stdio_rtt), the
# status lines every 2 s, and in the keyboard build LOG.TXT and Ctrl+Alt+S screenshots on a USB
# stick (usb_storage.c, screenshot.c, FatFs). OFF: none of it is built.
# make c-rp2350pc RP2350PC_DEBUG=0 gives the clean build.
option(RP2350PC_DEBUG "Log, RTT, status lines, and log file and screenshots on a USB stick" ON)
set(RP2350PC_TUSB_DEBUG 0 CACHE STRING "TinyUSB's own messages in the debug build, 0 to 3")
# TinyUSB takes its CFG_TUSB_DEBUG from LOG (hw/bsp/rp2040/family.cmake), read in pico_sdk_init.
# It prints from inside USB handling, so a high level slows USB.
if(RP2350PC_DEBUG)
    set(LOG ${RP2350PC_TUSB_DEBUG})
else()
    set(LOG 0)
endif()
pico_sdk_init()

# 80 columns only (Ronny, 5 December 2026): a terminal of about 122 KB instead of 200 KB.
set(RT_MAX_COLS 80)
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/sources.cmake")

add_library(retroterm STATIC ${RT_LIBRARY_SOURCES})
target_include_directories(retroterm PUBLIC ${RT_LIBRARY_INCLUDE_DIR})
target_compile_definitions(retroterm PUBLIC RT_MAX_COLS=${RT_MAX_COLS})
target_compile_options(retroterm PRIVATE -Wall -Wextra -Wformat=2 -Wstrict-prototypes
    -Wmissing-prototypes -Wshadow -Wvla)

# The RP2350 has ONE USB controller: it is either host (a keyboard through the hub) or device
# (USB serial to a PC through USB-PGM1), and a cable in USB-PGM1 holds the hub in reset
# (hardware.md, "USB"). Until the program follows the cable (PLAN.md phase 9) the build picks:
# ON = keyboard (load builds with BOOT1 and RST1), OFF = USB serial (load with the 1200 baud
# reset, docs/c/rp2350pc/flashing.md). The status line is on UART0 in both.
option(RP2350PC_USB_KEYBOARD "USB host for a keyboard instead of USB serial" ON)

# rtnet: the same connection code as the PC programs (src/c/cmake/sources.cmake), with the board's
# lines: serial_rp2350pc.c (USB adapter and UART1) in the program, and no network
# (tcp_none.c, ssh_none.c, exec_none.c).
add_library(rtnet STATIC ${RTNET_COMMON_SOURCES} ${RT_SOURCE_ROOT}/shared/net/tcp_none.c
    ${RT_SOURCE_ROOT}/shared/net/ssh_none.c ${RT_SOURCE_ROOT}/shared/net/exec_none.c)
target_include_directories(rtnet PUBLIC ${RTNET_INCLUDE_DIR} PRIVATE ${RT_SOURCE_ROOT}/shared/net)
target_compile_options(rtnet PRIVATE -Wall -Wextra -Wformat=2 -Wstrict-prototypes
    -Wmissing-prototypes -Wshadow -Wvla)

# The program logic of ndterm and ndtermx (src/c/cmake/sources.cmake, APP_COMMON_SOURCES), with the
# board's app_host_rp2350pc.c in the program; version.h as on the PC (src/c/cmake/version.cmake).
include("${RT_SOURCE_ROOT}/cmake/version.cmake")
rt_write_version_header("${CMAKE_BINARY_DIR}/version")
add_library(app_common STATIC ${APP_COMMON_SOURCES})
# copied code, not edited here (src/c/shared/ui/nd100dis/SOURCE.md; c-coding-standard 0)
set_source_files_properties(${RT_SOURCE_ROOT}/shared/ui/nd100dis/decode.c PROPERTIES
    COMPILE_OPTIONS -w)
target_include_directories(app_common PUBLIC ${APP_COMMON_INCLUDE_DIR}
    "${CMAKE_BINARY_DIR}/version")
target_link_libraries(app_common PUBLIC retroterm rtnet)
target_compile_options(app_common PRIVATE -Wall -Wextra -Wformat=2 -Wstrict-prototypes
    -Wmissing-prototypes -Wshadow -Wvla)

add_executable(ndtermx_rp2350pc main.c hdmi.c fault.c test_picture.c edid.c serial_rp2350pc.c uart_line.c byte_ring.c flash_store.c
    app_host_rp2350pc.c board_psram.c board_info.c board_sd.c)
# conn_internal.h of rtnet, for serial_rp2350pc.c. This folder is not added here: it holds the
# USB host tusb_config.h, which the USB serial build's stdio_usb must not take.
target_include_directories(ndtermx_rp2350pc PRIVATE ${RT_SOURCE_ROOT}/shared/net)
target_link_libraries(ndtermx_rp2350pc PRIVATE app_common retroterm rtnet pico_stdlib hardware_dma
    hardware_watchdog hardware_uart hardware_flash hardware_i2c pico_flash pico_multicore hardware_psram
    pico_unique_id hardware_spi)
target_compile_options(ndtermx_rp2350pc PRIVATE -Wall -Wextra)
# Core 1 runs only from RAM (hdmi.c, video_core1), so a flash write need not hold it and HDMI
# goes on during a settings save (flash_store.c; pico/flash.h).
target_compile_definitions(ndtermx_rp2350pc PRIVATE PICO_FLASH_ASSUME_CORE1_SAFE=1)
pico_enable_stdio_uart(ndtermx_rp2350pc 1)
# panic() (pico-sdk, and TinyUSB's host driver) goes to __wrap_panic in fault.c, which keeps the
# message across the restart.
target_link_options(ndtermx_rp2350pc PRIVATE -Wl,--wrap=panic)
if(RP2350PC_USB_KEYBOARD)
    target_sources(ndtermx_rp2350pc PRIVATE usb_keyboard.c usb_host_task.c win_key.c hid_mouse.c
        usb_serial.c usb_devices.c icons.c pc_layout.c)
    # keys_in.h: the shared KeyEvent of src/c/shared/ui; tusb_config.h is in this folder.
    target_include_directories(ndtermx_rp2350pc PRIVATE
        ${CMAKE_CURRENT_LIST_DIR} ${APP_COMMON_INCLUDE_DIR})
    target_link_libraries(ndtermx_rp2350pc PRIVATE tinyusb_host tinyusb_board)
    target_compile_definitions(ndtermx_rp2350pc PRIVATE RP2350PC_USB_KEYBOARD=1)
    pico_enable_stdio_usb(ndtermx_rp2350pc 0)
else()
    target_compile_definitions(ndtermx_rp2350pc PRIVATE RP2350PC_USB_KEYBOARD=0)
    pico_enable_stdio_usb(ndtermx_rp2350pc 1)
endif()

# The debug build: see RP2350PC_DEBUG above pico_sdk_init.
if(RP2350PC_DEBUG)
    target_sources(ndtermx_rp2350pc PRIVATE debug_log.c)
    target_compile_definitions(ndtermx_rp2350pc PRIVATE RP2350PC_DEBUG=1)
    pico_enable_stdio_rtt(ndtermx_rp2350pc 1)
    if(RP2350PC_USB_KEYBOARD)
        # FatFs at the commit in fatfs-version.txt (R0.16 patch 1; the copy TinyUSB's own
        # tools/get_deps.py names), fetched once into the build folder like TinyUSB above.
        file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/fatfs-version.txt" RT_FATFS_VERSION LIMIT_COUNT 1)
        set(RT_FATFS_DIR "${CMAKE_BINARY_DIR}/fatfs-${RT_FATFS_VERSION}")
        if(NOT EXISTS "${RT_FATFS_DIR}/source/ff.c")
            find_package(Git REQUIRED)
            foreach(RT_STEP IN ITEMS
                    "init --quiet"
                    "remote add origin https://github.com/abbrev/fatfs.git"
                    "fetch --quiet --depth 1 origin ${RT_FATFS_VERSION}"
                    "checkout --quiet FETCH_HEAD")
                separate_arguments(RT_ARGS UNIX_COMMAND "${RT_STEP}")
                file(MAKE_DIRECTORY "${RT_FATFS_DIR}")
                execute_process(COMMAND "${GIT_EXECUTABLE}" ${RT_ARGS}
                                WORKING_DIRECTORY "${RT_FATFS_DIR}" RESULT_VARIABLE RT_FATFS_STEP)
                if(NOT RT_FATFS_STEP EQUAL 0)
                    message(FATAL_ERROR "could not get FatFs ${RT_FATFS_VERSION}: git ${RT_STEP}")
                endif()
            endforeach()
        endif()
        # ff.h includes the ffconf.h of its own folder first, so ff.c, ff.h and diskio.h are
        # copied next to ours; FatFs's own ffconf.h is not used.
        set(RT_FATFS_BUILD "${CMAKE_BINARY_DIR}/fatfs-build")
        foreach(RT_FILE IN ITEMS ff.c ff.h diskio.h ffunicode.c)
            configure_file("${RT_FATFS_DIR}/source/${RT_FILE}" "${RT_FATFS_BUILD}/${RT_FILE}"
                           COPYONLY)
        endforeach()
        configure_file("${CMAKE_CURRENT_LIST_DIR}/ffconf.h" "${RT_FATFS_BUILD}/ffconf.h" COPYONLY)
        add_library(fatfs STATIC "${RT_FATFS_BUILD}/ff.c" "${RT_FATFS_BUILD}/ffunicode.c")
        target_include_directories(fatfs PUBLIC "${RT_FATFS_BUILD}")
        target_compile_options(fatfs PRIVATE -w) # not our code (c-coding-standard 0)
        target_sources(ndtermx_rp2350pc PRIVATE usb_storage.c file_queue.c screenshot.c usb_log_device.c)
        # usb_log_device.c: the log to the PC over USB-PGM1 before the board becomes the host.
        target_link_libraries(ndtermx_rp2350pc PRIVATE fatfs tinyusb_device pico_unique_id
            pico_bootrom)
    endif()
else()
    target_compile_definitions(ndtermx_rp2350pc PRIVATE RP2350PC_DEBUG=0)
endif()
pico_add_extra_outputs(ndtermx_rp2350pc)

# The build id (build_id.cmake): made new on every build, logged at start and kept in a fault
# record; the ELF of each build is kept under it (keep_elf.cmake) so a logged FAULT address is
# looked up in the build that crashed (tools/rp2350pc_fault.sh).
add_custom_target(rp2350pc_build_id ALL
    COMMAND ${CMAKE_COMMAND} -DOUT_DIR=${CMAKE_BINARY_DIR} -DSOURCE_DIR=${RT_SOURCE_ROOT}
        -P ${CMAKE_CURRENT_LIST_DIR}/build_id.cmake
    BYPRODUCTS ${CMAKE_BINARY_DIR}/build_id.c ${CMAKE_BINARY_DIR}/build_id.txt
    COMMENT "build id")
target_sources(ndtermx_rp2350pc PRIVATE ${CMAKE_BINARY_DIR}/build_id.c)
add_dependencies(ndtermx_rp2350pc rp2350pc_build_id)
add_custom_command(TARGET ndtermx_rp2350pc POST_BUILD
    COMMAND ${CMAKE_COMMAND} -DOUT_DIR=${CMAKE_BINARY_DIR}
        -DELF=$<TARGET_FILE:ndtermx_rp2350pc> -P ${CMAKE_CURRENT_LIST_DIR}/keep_elf.cmake)
