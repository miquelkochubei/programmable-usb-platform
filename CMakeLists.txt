cmake_minimum_required(VERSION 3.20)
project(usb_platform LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
enable_testing()
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)

set(stm32 "${CMAKE_CURRENT_SOURCE_DIR}/firmware/stm32")
add_library(boot STATIC "${stm32}/app/boot.c")
target_include_directories(boot PUBLIC "${stm32}/app" "${stm32}/bsp")
set(warnings -Wall -Wextra -Werror -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes)
target_compile_options(boot PRIVATE ${warnings})

set(io_source "${stm32}/app/io_diag.c")
add_library(storage_core STATIC
    "${stm32}/storage/nor.c" "${stm32}/storage/config.c")
target_include_directories(storage_core PUBLIC "${stm32}/storage")
target_compile_options(storage_core PRIVATE ${warnings})
add_library(esp_link STATIC "${CMAKE_CURRENT_SOURCE_DIR}/firmware/common/link.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/firmware/common/esp_manager.c")
target_include_directories(esp_link PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/firmware/common")
target_compile_options(esp_link PRIVATE ${warnings})
add_library(hid_lab STATIC "${CMAKE_CURRENT_SOURCE_DIR}/firmware/common/hid_lab.c")
target_include_directories(hid_lab PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/firmware/common")
target_compile_options(hid_lab PRIVATE ${warnings})
if(NOT CMAKE_CROSSCOMPILING)
    add_executable(test_boot tests/host/test_boot.c)
    target_compile_options(test_boot PRIVATE ${warnings})
    target_link_libraries(test_boot PRIVATE boot)
    foreach(case IN ITEMS normal data_missing bss_dirty bss_stage bss_flags
            wrong_source source_changed clock_unready clock_unstable clock_last_pair
            component_missing component_last_poll component_no_budget prior_error)
        add_test(NAME boot.${case} COMMAND test_boot ${case})
        set_tests_properties(boot.${case} PROPERTIES TIMEOUT 3)
    endforeach()
    add_executable(test_io tests/host/test_io.c "${io_source}")
    target_include_directories(test_io PRIVATE "${stm32}/app")
    target_compile_options(test_io PRIVATE ${warnings} -UNDEBUG)
    foreach(case IN ITEMS bounce held_at_reset rollover sampling_gap missing_timer missing_tick history)
        add_test(NAME io.${case} COMMAND test_io ${case})
        set_tests_properties(io.${case} PROPERTIES TIMEOUT 3)
    endforeach()
    add_executable(test_storage tests/host/test_storage.c)
    target_link_libraries(test_storage PRIVATE storage_core)
    target_compile_options(test_storage PRIVATE ${warnings} -UNDEBUG)
    foreach(case IN ITEMS identity bounds operations lifecycle power_cuts partial corruption timeout)
        add_test(NAME storage.${case} COMMAND test_storage ${case})
        set_tests_properties(storage.${case} PROPERTIES TIMEOUT 5)
    endforeach()
    add_executable(test_link tests/host/test_link.c)
    target_link_libraries(test_link PRIVATE esp_link)
    target_compile_options(test_link PRIVATE ${warnings} -UNDEBUG)
    foreach(case IN ITEMS parser invalid supply reset timeout)
        add_test(NAME esp.${case} COMMAND test_link ${case})
        set_tests_properties(esp.${case} PROPERTIES TIMEOUT 3)
    endforeach()
    add_executable(test_hid_lab tests/host/test_hid_lab.c)
    target_link_libraries(test_hid_lab PRIVATE hid_lab)
    target_compile_options(test_hid_lab PRIVATE ${warnings} -UNDEBUG)
    foreach(case IN ITEMS normal cancel delayed_release disconnect wrap)
        add_test(NAME hid.${case} COMMAND test_hid_lab ${case})
        set_tests_properties(hid.${case} PROPERTIES TIMEOUT 3)
    endforeach()
    include(cmake/usb.cmake)
    add_executable(test_usb tests/host/test_usb.c)
    target_compile_options(test_usb PRIVATE ${warnings} -UNDEBUG)
    target_link_libraries(test_usb PRIVATE boot)
    add_usb_device(test_usb)
    add_test(NAME usb.device COMMAND test_usb)
    add_test(NAME usb.malformed COMMAND test_usb --mutate)
    add_test(NAME usb.reader COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/host/test_reader.py" "$<TARGET_FILE:test_usb>")
    set_tests_properties(usb.device usb.malformed usb.reader PROPERTIES TIMEOUT 15)
    add_library(tinyusb_hid STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src/tusb.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src/common/tusb_fifo.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src/device/usbd.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src/class/hid/hid_device.c")
    target_include_directories(tinyusb_hid PUBLIC "${stm32}/usb")
    target_include_directories(tinyusb_hid SYSTEM PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src")
    target_compile_definitions(tinyusb_hid PUBLIC HID_LAB_IMAGE)
    add_executable(test_hid_usb tests/host/test_hid_usb.c
        "${stm32}/usb/hid_descriptors.c" "${stm32}/usb/hid_lab_usb.c")
    target_compile_definitions(test_hid_usb PRIVATE REV0_VID=0xCAFE REV0_PID=0x4002)
    target_compile_options(test_hid_usb PRIVATE ${warnings} -UNDEBUG)
    target_link_libraries(test_hid_usb PRIVATE tinyusb_hid hid_lab)
    add_test(NAME hid.usb COMMAND test_hid_usb)
    set_tests_properties(hid.usb PROPERTIES TIMEOUT 5)
    add_library(tinyusb_composite STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src/tusb.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src/common/tusb_fifo.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src/device/usbd.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src/class/cdc/cdc_device.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src/class/hid/hid_device.c")
    target_include_directories(tinyusb_composite PUBLIC "${stm32}/usb")
    target_include_directories(tinyusb_composite SYSTEM PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src")
    target_compile_definitions(tinyusb_composite PUBLIC COMPOSITE_LAB_IMAGE)
    add_executable(test_composite_usb tests/host/test_hid_usb.c
        "${stm32}/usb/hid_descriptors.c" "${stm32}/usb/hid_lab_usb.c"
        "${stm32}/usb/usb_diag.c")
    target_compile_definitions(test_composite_usb PRIVATE REV0_VID=0xCAFE REV0_PID=0x4003
        REV0_VERSION="${version}")
    target_compile_options(test_composite_usb PRIVATE ${warnings} -UNDEBUG)
    target_link_libraries(test_composite_usb PRIVATE tinyusb_composite hid_lab boot)
    add_test(NAME composite.usb COMMAND test_composite_usb)
    set_tests_properties(composite.usb PROPERTIES TIMEOUT 5)
    add_executable(test_composite_matched tests/host/test_hid_usb.c
        "${stm32}/usb/hid_descriptors.c" "${stm32}/usb/hid_lab_usb.c"
        "${stm32}/usb/usb_diag.c")
    target_compile_definitions(test_composite_matched PRIVATE
        COMPOSITE_MATCH_CDC_IDENTITY REV0_VID=0xCAFE REV0_PID=0x4001
        REV0_VERSION="${version}")
    target_compile_options(test_composite_matched PRIVATE ${warnings} -UNDEBUG)
    target_link_libraries(test_composite_matched PRIVATE tinyusb_composite hid_lab boot)
    add_test(NAME composite.matched COMMAND test_composite_matched)
    set_tests_properties(composite.matched PROPERTIES TIMEOUT 5)
    add_library(tinyusb_msc STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src/tusb.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src/common/tusb_fifo.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src/device/usbd.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src/class/msc/msc_device.c")
    target_include_directories(tinyusb_msc PUBLIC "${stm32}/usb")
    target_include_directories(tinyusb_msc SYSTEM PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyusb/src")
    target_compile_definitions(tinyusb_msc PUBLIC MSC_LAB_IMAGE)
    add_executable(test_msc_usb tests/host/test_msc_usb.c
        "${stm32}/usb/msc_descriptors.c" "${stm32}/usb/msc_lun.c")
    target_compile_definitions(test_msc_usb PRIVATE REV0_VID=0xCAFE REV0_PID=0x4004)
    target_compile_options(test_msc_usb PRIVATE ${warnings} -UNDEBUG)
    target_link_libraries(test_msc_usb PRIVATE tinyusb_msc)
    add_test(NAME msc.usb COMMAND test_msc_usb)
    set_tests_properties(msc.usb PROPERTIES TIMEOUT 5)
    add_test(NAME bench.record COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/host/test_run_record.py")
    set_tests_properties(bench.record PROPERTIES TIMEOUT 5)
    add_test(NAME policy.snapshot COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/host/test_policy_snapshot.py")
    set_tests_properties(policy.snapshot PROPERTIES TIMEOUT 5)
    add_test(NAME hid.receiver COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/host/test_hid_event_probe.py")
    set_tests_properties(hid.receiver PROPERTIES TIMEOUT 5)
    add_test(NAME bench.preflight COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/host/test_hil_preflight.py")
    set_tests_properties(bench.preflight PROPERTIES TIMEOUT 5)
    return()
endif()

enable_language(ASM)
find_program(ARM_SIZE arm-none-eabi-size REQUIRED)
set(layout "${stm32}/bsp/stm32u5a5rj.ld")
set(REV0_IMAGE "minimal" CACHE STRING "Build minimal, io-diag, nor-diag, usb-diag, hid-lab, composite-lab or msc-lab")
if(NOT REV0_IMAGE MATCHES "^(minimal|io-diag|nor-diag|usb-diag|hid-lab|composite-lab|msc-lab)$")
    message(FATAL_ERROR "Unknown REV0 image")
endif()
set(image "${REV0_IMAGE}")
add_executable(${image}
    "${stm32}/bsp/startup.S"
    "${stm32}/bsp/main.c"
    "${stm32}/bsp/clock.c")
target_compile_options(${image} PRIVATE "$<$<COMPILE_LANGUAGE:C>:${warnings}>")
target_link_libraries(${image} PRIVATE boot)
if(NOT image STREQUAL "minimal")
    add_library(cmsis INTERFACE)
    target_include_directories(cmsis SYSTEM INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cmsis-u5/Include"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cmsis-core/CMSIS/Core/Include")
    target_compile_definitions(cmsis INTERFACE STM32U5A5xx)
endif()
if(image STREQUAL "usb-diag")
    include(cmake/usb.cmake)
    add_usb_device(usb-diag)
    target_sources(usb-diag PRIVATE "${stm32}/bsp/usb_board.c")
    target_compile_options(usb-diag PRIVATE -Os)
    target_link_options(usb-diag PRIVATE -Wl,--defsym=__usb_diag=1)
    target_link_libraries(usb-diag PRIVATE c gcc)
elseif(image STREQUAL "hid-lab")
    include(cmake/usb.cmake)
    add_hid_device(hid-lab)
    target_sources(hid-lab PRIVATE "${stm32}/bsp/usb_board.c"
        "${stm32}/bsp/hid_board.c")
    target_compile_options(hid-lab PRIVATE -Os)
    target_link_options(hid-lab PRIVATE -Wl,--defsym=__usb_diag=1)
    target_link_libraries(hid-lab PRIVATE cmsis c gcc)
elseif(image STREQUAL "composite-lab")
    include(cmake/usb.cmake)
    add_composite_device(composite-lab)
    target_sources(composite-lab PRIVATE "${stm32}/bsp/usb_board.c"
        "${stm32}/bsp/hid_board.c")
    target_compile_options(composite-lab PRIVATE -Os)
    target_link_options(composite-lab PRIVATE -Wl,--defsym=__usb_diag=1)
    target_link_libraries(composite-lab PRIVATE cmsis c gcc)
elseif(image STREQUAL "msc-lab")
    include(cmake/usb.cmake)
    add_msc_device(msc-lab)
    target_sources(msc-lab PRIVATE "${stm32}/bsp/usb_board.c")
    target_compile_options(msc-lab PRIVATE -Os)
    target_link_options(msc-lab PRIVATE -Wl,--defsym=__usb_diag=1)
    target_link_libraries(msc-lab PRIVATE cmsis c gcc)
elseif(image STREQUAL "io-diag")
    target_sources(io-diag PRIVATE "${io_source}" "${stm32}/bsp/io_board.c")
    target_compile_definitions(io-diag PRIVATE IO_DIAG)
    target_compile_options(io-diag PRIVATE -Os)
    target_link_libraries(io-diag PRIVATE cmsis)
elseif(image STREQUAL "nor-diag")
    target_sources(nor-diag PRIVATE "${stm32}/bsp/nor_board.c"
        "${stm32}/bsp/nor_ospi.c")
    target_compile_definitions(nor-diag PRIVATE NOR_DIAG)
    target_compile_options(nor-diag PRIVATE -Os)
    target_link_libraries(nor-diag PRIVATE cmsis storage_core)
endif()

target_link_options(${image} PRIVATE
    -nostdlib "-T${layout}" -Wl,-z,noexecstack
    -Wl,--gc-sections,--build-id=none,--fatal-warnings,-Map=${image}.map)
set_target_properties(${image} PROPERTIES SUFFIX ".elf" LINK_DEPENDS "${layout}")

add_custom_command(TARGET ${image} POST_BUILD
    BYPRODUCTS ${image}.bin ${image}.map
    COMMAND "${CMAKE_OBJCOPY}" -O binary "$<TARGET_FILE:${image}>" ${image}.bin
    COMMAND "${ARM_SIZE}" "$<TARGET_FILE:${image}>"
    VERBATIM)

add_test(NAME ${image}.layout COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/arm/check_image.py"
    "${CMAKE_CURRENT_BINARY_DIR}" --image "${image}")
