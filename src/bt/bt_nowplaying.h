// iOS side of playback: lock screen, control centre and the headphone cable's buttons.
// The process must have the main CFRunLoop running, or iOS never delivers a button.
#ifndef BT_NOWPLAYING_H
#define BT_NOWPLAYING_H
#include <stdbool.h>
#include <stdint.h>
void np_start(void (*button)(int));             // MEDIA_*; called on the main thread
void np_track(const char *title, const char *artist, const char *album, uint32_t ms);
void np_play(bool playing, uint32_t pos_ms);
void np_art(const void *jpeg, uint32_t len);
#endif
