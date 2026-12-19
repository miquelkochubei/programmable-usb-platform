set(usb "${stm32}/usb")
set(vendor "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
set(tiny "${vendor}/tinyusb/src")
set(dwc2 "${tiny}/portable/synopsys/dwc2")

set(USB_VID "0xCAFE" CACHE STRING "USB vendor ID, default for isolated lab tests only")
set(USB_PID "0x4001" CACHE STRING "USB product ID, default for isolated lab tests only")
foreach(id IN ITEMS USB_VID USB_PID)
    if(NOT "${${id}}" MATCHES "^0x[0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F]$")
        message(FATAL_ERROR "${id} must use the form 0x1234")
    endif()
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${usb}/version.txt")
file(STRINGS "${usb}/version.txt" version LIMIT_COUNT 1)
message(STATUS "REV0 usb-diag ${version}, VID/PID ${USB_VID}/${USB_PID} (lab build)")

add_library(tinyusb STATIC
    "${tiny}/tusb.c"
    "${tiny}/common/tusb_fifo.c"
    "${tiny}/device/usbd.c"
    "${tiny}/class/cdc/cdc_device.c")
target_include_directories(tinyusb PUBLIC "${usb}")
target_include_directories(tinyusb SYSTEM PUBLIC "${tiny}")
if(CMAKE_CROSSCOMPILING)
    target_sources(tinyusb PRIVATE "${dwc2}/dcd_dwc2.c" "${dwc2}/dwc2_common.c")
    target_include_directories(tinyusb SYSTEM PUBLIC
        "${vendor}/cmsis-u5/Include" "${vendor}/cmsis-core/CMSIS/Core/Include")
    target_compile_definitions(tinyusb PUBLIC STM32U5A5xx)
    target_compile_options(tinyusb PRIVATE -Os)
endif()

function(add_usb_device target)
    target_sources(${target} PRIVATE "${usb}/descriptors.c" "${usb}/usb_diag.c")
    target_compile_definitions(${target} PRIVATE USB_DIAG
        REV0_VERSION="${version}" REV0_VID=${USB_VID} REV0_PID=${USB_PID})
    target_link_libraries(${target} PRIVATE tinyusb)
endfunction()
