// Plays decoded audio from the daemon. No app needed.
#ifndef BT_AUDIO_H
#define BT_AUDIO_H
#include <stdint.h>
void bt_audio_start(uint32_t rate);                          // returns at once
void bt_audio_stop(void);
void bt_audio_push(const int16_t *stereo, uint32_t frames);
void bt_audio_status(char *line, int len);
int  bt_audio_tone(int seconds, double dbfs);                // self-test, no Bluetooth
#endif
