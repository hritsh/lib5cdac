// AVRCP: track info, play state, transport buttons, volume and cover art of the source.
#ifndef BT_MEDIA_H
#define BT_MEDIA_H
#include <stdbool.h>
#include <stdint.h>
enum { MEDIA_PLAY, MEDIA_PAUSE, MEDIA_TOGGLE, MEDIA_NEXT, MEDIA_PREV };
void  media_init(void);
void  media_link_up(const uint8_t addr[6]);     // audio is connected: make sure AVRCP follows
void  media_link_down(void);
void  media_streaming(bool on);
void  media_button(int which);                  // on the BTstack thread
void  media_refresh(void);                      // ask for the position again
float media_gain(void);
#endif
