// Plays decoded audio from the daemon. No app needed.
#ifndef BT_AUDIO_H
#define BT_AUDIO_H
#include <stdint.h>
void bt_audio_start(uint32_t rate);                          // returns at once
void bt_audio_stop(void);
void bt_audio_push(const int16_t *stereo, uint32_t frames);
void bt_audio_peaks(int *l, int *r);                         // 0..32767
void bt_audio_status(char *json, int len);                   // JSON members, no braces
void bt_audio_watch(void (*pause)(void));                    // pause() when iOS or a cable stops us
int  bt_audio_tone(int seconds, double dbfs);                // self-test, no Bluetooth
#endif
