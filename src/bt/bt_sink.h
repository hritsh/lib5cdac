// A2DP sink + AVRCP on BTstack. Decoded audio goes to the PocketReceiver app on localhost.
#ifndef BT_SINK_H
#define BT_SINK_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    const char *name, *uart, *state_dir;
    uint32_t baud;
    bool probe_only;      // start the chip, print its version, stop
    bool packet_log;
} bt_sink_options;
int bt_sink_run(const bt_sink_options *o);   // returns the exit code when the stack stops
#endif
