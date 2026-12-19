set(usb "${stm32}/usb")
set(vendor "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
set(tiny "${vendor}/tinyusb/src")
set(dwc2 "${tiny}/portable/synopsys/dwc2")

set(USB_VID "0xCAFE" CACHE STRING "USB vendor ID, default for isolated lab tests only")
option(REV0_MATCH_CDC_IDENTITY "Composite image uses CDC diagnostic USB identity for a matched policy test" OFF)
set(default_pid "0x4001")
if(REV0_IMAGE STREQUAL "hid-lab")
    set(default_pid "0x4002")
elseif(REV0_IMAGE STREQUAL "composite-lab")
    if(NOT REV0_MATCH_CDC_IDENTITY)
        set(default_pid "0x4003")
    endif()
endif()
set(USB_PID "${default_pid}" CACHE STRING "USB product ID, default for isolated lab tests only")
foreach(id IN ITEMS USB_VID USB_PID)
    if(NOT "${${id}}" MATCHES "^0x[0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F]$")
        message(FATAL_ERROR "${id} must use the form 0x1234")
    endif()
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${usb}/version.txt")
file(STRINGS "${usb}/version.txt" version LIMIT_COUNT 1)
if(REV0_IMAGE STREQUAL "hid-lab" OR REV0_IMAGE STREQUAL "composite-lab")
    message(STATUS "REV0 ${REV0_IMAGE}, VID/PID ${USB_VID}/${USB_PID} (lab build)")
else()
    message(STATUS "REV0 usb-diag ${version}, VID/PID ${USB_VID}/${USB_PID} (lab build)")
endif()

if(REV0_IMAGE STREQUAL "composite-lab")
    set(tiny_classes "${tiny}/class/cdc/cdc_device.c"
        "${tiny}/class/hid/hid_device.c")
elseif(REV0_IMAGE STREQUAL "hid-lab")
    set(tiny_classes "${tiny}/class/hid/hid_device.c")
else()
    set(tiny_classes "${tiny}/class/cdc/cdc_device.c")
endif()
add_library(tinyusb STATIC
    "${tiny}/tusb.c"
    "${tiny}/common/tusb_fifo.c"
    "${tiny}/device/usbd.c"
    ${tiny_classes})
target_include_directories(tinyusb PUBLIC "${usb}")
target_include_directories(tinyusb SYSTEM PUBLIC "${tiny}")
if(CMAKE_CROSSCOMPILING)
    target_sources(tinyusb PRIVATE "${dwc2}/dcd_dwc2.c" "${dwc2}/dwc2_common.c")
    target_link_libraries(tinyusb PUBLIC cmsis)
    target_compile_options(tinyusb PRIVATE -Os)
endif()

if(REV0_IMAGE STREQUAL "composite-lab")
    target_compile_definitions(tinyusb PUBLIC COMPOSITE_LAB_IMAGE)
elseif(REV0_IMAGE STREQUAL "hid-lab")
    target_compile_definitions(tinyusb PUBLIC HID_LAB_IMAGE)
endif()

function(add_usb_device target)
    target_sources(${target} PRIVATE "${usb}/descriptors.c" "${usb}/usb_diag.c")
    target_compile_definitions(${target} PRIVATE USB_DIAG
        REV0_VERSION="${version}" REV0_VID=${USB_VID} REV0_PID=${USB_PID})
    target_link_libraries(${target} PRIVATE tinyusb)
endfunction()

function(add_composite_device target)
    target_sources(${target} PRIVATE "${usb}/hid_descriptors.c"
        "${usb}/hid_lab_usb.c" "${usb}/usb_diag.c")
    target_compile_definitions(${target} PRIVATE
        REV0_VERSION="${version}" REV0_VID=${USB_VID} REV0_PID=${USB_PID})
    if(REV0_MATCH_CDC_IDENTITY)
        target_compile_definitions(${target} PRIVATE COMPOSITE_MATCH_CDC_IDENTITY)
    endif()
    target_link_libraries(${target} PRIVATE tinyusb hid_lab)
endfunction()

function(add_hid_device target)
    target_sources(${target} PRIVATE "${usb}/hid_descriptors.c"
        "${usb}/hid_lab_usb.c")
    target_compile_definitions(${target} PRIVATE
        REV0_VID=${USB_VID} REV0_PID=${USB_PID})
    target_link_libraries(${target} PRIVATE tinyusb hid_lab)
endfunction()
