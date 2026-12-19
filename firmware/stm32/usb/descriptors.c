#include "tusb.h"

static const tusb_desc_device_t device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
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
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .bNumConfigurations = 1,
};

/* Bus powered, 100 mA provisional descriptor budget. No remote wakeup. */
#define CONFIG(mps) \
    TUD_CONFIG_DESCRIPTOR(1, 2, 0, TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN, 0, 100), \
    TUD_CDC_DESCRIPTOR(0, 0, 0x81, 8, 0x02, 0x82, mps)

static const uint8_t full_speed[] = {CONFIG(64)};
static const uint8_t high_speed[] = {CONFIG(512)};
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
    if (index != 0) {
        return NULL;
    }
    return tud_speed_get() == TUSB_SPEED_HIGH ? high_speed : full_speed;
}

const uint8_t *tud_descriptor_other_speed_configuration_cb(uint8_t index)
{
    static uint8_t other[sizeof(full_speed)];
    if (index != 0) {
        return NULL;
    }
    memcpy(other, tud_speed_get() == TUSB_SPEED_HIGH ? full_speed : high_speed, sizeof(other));
    other[1] = TUSB_DESC_OTHER_SPEED_CONFIG;
    return other;
}

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t language)
{
    static const char *const strings[] = {"USB Platform", "REV0 usb-diag"};
    static uint16_t descriptor[32];
    if (index == 0) {
        descriptor[0] = (TUSB_DESC_STRING << 8) | 4;
        descriptor[1] = 0x0409;
        return descriptor;
    }
    if (index > TU_ARRAY_SIZE(strings) || language != 0x0409) {
        return NULL;
    }

    const char *s = strings[index - 1u];
    size_t n = 0;
    while (s[n] != '\0' && n + 1 < TU_ARRAY_SIZE(descriptor)) {
        descriptor[n + 1] = (uint8_t)s[n];
        ++n;
    }
    descriptor[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2u * (n + 1u)));
    return descriptor;
}
