// Who may connect: known devices, pairing on request, reconnecting.
#ifndef BT_PAIR_H
#define BT_PAIR_H
#include <stdbool.h>
#include <stdint.h>
void pair_init(const char *state_dir);
void pair_ready(void);                                   // chip is up
void pair_hci_event(uint8_t *packet);
bool pair_command(const char *cmd, const char *arg);     // false: not one of ours
void pair_audio_up(const uint8_t addr[6], uint16_t a2dp_cid);
void pair_audio_failed(uint8_t status);
void pair_audio_down(void);
const uint8_t *pair_peer(void);
void pair_poll_signal(void);
int  pair_signal(void);                                  // dB from the ideal range: 0 is best, below -10 is poor
#endif
