// Borrow the Bluetooth chip from iOS, and give it back.
#ifndef BT_CONTROL_H
#define BT_CONTROL_H
#include <stdbool.h>
#include <stdint.h>
bool bt_control_hw_info(uint8_t mac[6], uint32_t *baud);        // from the device tree, read only
int  bt_control_take(const uint8_t mac[6], uint32_t baud);      // stop Apple's daemons, load firmware
void bt_control_release(void);                                  // start them again
#endif
