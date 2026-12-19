#ifndef REV0_HID_BOARD_H
#define REV0_HID_BOARD_H

#include <stdbool.h>

bool hid_board_init(void);
bool hid_board_button_down(void);
void hid_board_set_armed(bool armed);

#endif
