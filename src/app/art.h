// All artwork, drawn in code with CoreGraphics (y down). Original; no image files.
#ifndef ART_H
#define ART_H
#include <CoreGraphics/CoreGraphics.h>
#include <stdbool.h>
typedef struct { CGFloat r, g, b; } rgb;
enum { SYM_NONE, SYM_PREV, SYM_PLAY, SYM_PAUSE, SYM_NEXT, SYM_EJECT, SYM_LEFT, SYM_RIGHT };
void art_body(CGContextRef c, CGRect r, rgb shell);
void art_recess(CGContextRef c, CGRect r, CGFloat radius, rgb fill);
void art_lcd(CGContextRef c, CGRect r);
void art_cassette(CGContextRef c, CGRect r);                          // 276 x 172 design size
void art_reel(CGContextRef c, CGRect r);
void art_key(CGContextRef c, CGRect r, rgb face, bool down, int symbol, rgb ink);
void art_symbol(CGContextRef c, CGPoint mid, CGFloat size, int symbol);
void art_fader(CGContextRef c, CGRect r);                             // slider cap
void art_led(CGContextRef c, CGRect r, rgb color, bool on);
void art_meter(CGContextRef c, CGRect r, int segments, bool lit);
void art_digits(CGContextRef c, CGPoint at, CGFloat height, const char *text);   // seven segments: 0-9 : -
void art_icon(CGContextRef c, CGFloat size);
bool art_is_dark(rgb c);
#endif
