#ifndef REV0_TUSB_CONFIG_H
#define REV0_TUSB_CONFIG_H

#ifdef STM32U5A5xx
#define CFG_TUSB_MCU OPT_MCU_STM32U5
#else
/* In-memory device controller used by the native test. */
#define CFG_TUSB_MCU OPT_MCU_NONE
#define TUP_DCD_ENDPOINT_MAX 9
#define TUP_RHPORT_HIGHSPEED 1
#endif

#define CFG_TUSB_OS OPT_OS_NONE
#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | OPT_MODE_HIGH_SPEED)
#define CFG_TUD_VBUS_DETECT_HW 0
#define CFG_TUD_ENDPOINT0_SIZE 64
#ifdef MSC_LAB_IMAGE
#define CFG_TUD_CDC 0
#define CFG_TUD_HID 0
#define CFG_TUD_MSC 1
#define CFG_TUD_MSC_EP_BUFSIZE 512
#elif defined(COMPOSITE_LAB_IMAGE)
#define CFG_TUD_CDC 1
#define CFG_TUD_HID 1
#elif defined(HID_LAB_IMAGE)
#define CFG_TUD_CDC 0
#define CFG_TUD_HID 1
#else
#define CFG_TUD_CDC 1
#endif
#define CFG_TUD_CDC_RX_BUFSIZE 512
#define CFG_TUD_CDC_TX_BUFSIZE 512
#define CFG_TUD_CDC_TX_OVERWRITABLE_IF_NOT_CONNECTED 0

#endif
