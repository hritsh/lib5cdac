// The Bluetooth UART on 32-bit iOS 10: a kernel control socket, not a /dev node.
#ifndef BT_KCTL_H
#define BT_KCTL_H
#include <stdint.h>
#include <termios.h>
#define BT_KCTL_UART    "com.apple.uart.bluetooth"
#define BT_KCTL_SKYWALK "com.apple.uart.sk.bluetooth"
int bt_kctl_lookup(const char *name, uint32_t *id);   // read only; 0 or -errno
int bt_kctl_open(const char *name);                   // connected fd or -errno
int bt_kctl_get(int fd, struct termios *t);
int bt_kctl_set(int fd, const struct termios *t);
#endif
