// The Bluetooth stack: A2DP sink, decoding, status reports.
#ifndef BT_SINK_H
#define BT_SINK_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    const char *name, *uart, *state_dir;
    uint32_t baud;
    int control_fd;       // to the supervisor
    bool probe_only;      // start the chip, print its version, stop
    bool packet_log;
} bt_sink_options;
void sink_drop(void);                                    // stop playing the current source; its later events are ignored
int bt_sink_run(const bt_sink_options *o);   // blocks; returns the exit code
#endif
