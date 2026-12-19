#include "tusb.h"

static const uint8_t keyboard_report[] = {TUD_HID_REPORT_DESC_KEYBOARD()};

static const tusb_desc_device_t device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
#ifdef COMPOSITE_LAB_IMAGE
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
#else
    .bDeviceClass = 0,
#endif
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = REV0_VID,
    .idProduct = REV0_PID,
    .bcdDevice = 0x0010,
    .iManufacturer = 1,
    .iProduct = 2,
    .bNumConfigurations = 1,
};

static const tusb_desc_device_qualifier_t qualifier = {
    .bLength = sizeof(tusb_desc_device_qualifier_t),
    .bDescriptorType = TUSB_DESC_DEVICE_QUALIFIER,
    .bcdUSB = 0x0200,
#ifdef COMPOSITE_LAB_IMAGE
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
#else
    .bDeviceClass = 0,
#endif
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .bNumConfigurations = 1,
};

/* 100 mA provisional; no report is sent on attach. */
#ifdef COMPOSITE_LAB_IMAGE
#define CONFIG(mps, interval) \
    TUD_CONFIG_DESCRIPTOR(1, 3, 0, TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN + TUD_HID_DESC_LEN, 0, 100), \
    TUD_CDC_DESCRIPTOR(0, 0, 0x81, 8, 0x02, 0x82, mps), \
    TUD_HID_DESCRIPTOR(2, 0, HID_ITF_PROTOCOL_KEYBOARD, sizeof(keyboard_report), \
                       0x83, 8, interval)
#else
#define CONFIG(mps, interval) \
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN, 0, 100), \
    TUD_HID_DESCRIPTOR(0, 0, HID_ITF_PROTOCOL_KEYBOARD, sizeof(keyboard_report), \
                       0x81, 8, interval)
#endif

static const uint8_t full_speed[] = {CONFIG(64, 10)};
static const uint8_t high_speed[] = {CONFIG(512, 4)};
_Static_assert(sizeof(full_speed) == sizeof(high_speed), "configuration size");

const uint8_t *tud_descriptor_device_cb(void)
{
    return (const uint8_t *)&device;
}

const uint8_t *tud_descriptor_device_qualifier_cb(void)
{
    return (const uint8_t *)&qualifier;
}

const uint8_t *tud_descriptor_configuration_cb(uint8_t index)
{
    if (index != 0) return NULL;
    return tud_speed_get() == TUSB_SPEED_HIGH ? high_speed : full_speed;
}

const uint8_t *tud_descriptor_other_speed_configuration_cb(uint8_t index)
{
    static uint8_t other[sizeof(full_speed)];
    if (index != 0) return NULL;
    memcpy(other, tud_speed_get() == TUSB_SPEED_HIGH ? full_speed : high_speed,
           sizeof other);
    other[1] = TUSB_DESC_OTHER_SPEED_CONFIG;
    return other;
}

const uint8_t *tud_hid_descriptor_report_cb(uint8_t instance)
{
    return instance == 0 ? keyboard_report : NULL;
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id,
                               hid_report_type_t report_type, uint8_t *buffer,
                               uint16_t requested)
{
    if (instance != 0 || report_id != 0 || report_type != HID_REPORT_TYPE_INPUT ||
        requested < 8) return 0;
    memset(buffer, 0, 8); /* Never expose a held key through GET_REPORT. */
    return 8;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id,
                           hid_report_type_t report_type, const uint8_t *buffer,
                           uint16_t length)
{
    (void)instance;
    (void)report_id;
    (void)report_type;
    (void)buffer;
    (void)length; /* Host keyboard LED state does not control local arming. */
}

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t language)
{
#ifdef COMPOSITE_LAB_IMAGE
#ifdef COMPOSITE_MATCH_CDC_IDENTITY
    static const char *const strings[] = {"USB Platform", "REV0 usb-diag"};
#else
    static const char *const strings[] = {"USB Platform", "REV0 composite-lab"};
#endif
#else
    static const char *const strings[] = {"USB Platform", "REV0 hid-lab"};
#endif
    static uint16_t descriptor[32];
    if (index == 0) {
        descriptor[0] = (TUSB_DESC_STRING << 8) | 4;
        descriptor[1] = 0x0409;
        return descriptor;
    }
    if (index > TU_ARRAY_SIZE(strings) || language != 0x0409) return NULL;
    const char *s = strings[index - 1u];
    size_t n = 0;
    while (s[n] != '\0' && n + 1 < TU_ARRAY_SIZE(descriptor)) {
        descriptor[n + 1] = (uint8_t)s[n];
        ++n;
    }
    descriptor[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2u * (n + 1u)));
    return descriptor;
}
