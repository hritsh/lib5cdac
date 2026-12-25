// Mac tool: renders artwork to PNG. preview icon SIZE OUT.png | preview sheet OUT.png
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#include "../src/app/art.h"
static CGContextRef canvas(CGFloat w, CGFloat h, CGFloat k, bool opaque) {
    CGColorSpaceRef s = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef c = CGBitmapContextCreate(NULL, w * k, h * k, 8, 0, s, opaque ? kCGImageAlphaNoneSkipLast : kCGImageAlphaPremultipliedLast);
    CGContextTranslateCTM(c, 0, h * k); CGContextScaleCTM(c, k, -k); return c;
}
static void save(CGContextRef c, const char *path) {
    CGImageRef i = CGBitmapContextCreateImage(c);
    CGImageDestinationRef d = CGImageDestinationCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:@(path)], CFSTR("public.png"), 1, NULL);
    CGImageDestinationAddImage(d, i, NULL); if (!CGImageDestinationFinalize(d)) exit(1);
}
int main(int argc, char **v) { @autoreleasepool {
    if (argc == 4) { int s = atoi(v[2]); CGContextRef c = canvas(s, s, 1, true); art_icon(c, s); save(c, v[3]); return 0; }
    if (argc != 3) return 1;
    if (!strcmp(v[1], "launch")) { CGContextRef c = canvas(320, 568, 2, true); art_body(c, CGRectMake(0, 0, 320, 568), (rgb){0.95, 0.95, 0.96}); save(c, v[2]); return 0; }
    CGContextRef c = canvas(320, 568, 2, true); rgb white = {0.95, 0.95, 0.96}, dark = {0.13, 0.13, 0.14}, k = {0.15, 0.15, 0.17};
    art_body(c, CGRectMake(0, 0, 320, 568), white);
    art_lcd(c, CGRectMake(14, 48, 292, 72)); CGContextSetRGBFillColor(c, .1, .15, .1, .85); art_digits(c, CGPointMake(26, 82), 24, "12:34");
    art_recess(c, CGRectMake(14, 130, 292, 192), 10, dark); art_cassette(c, CGRectMake(22, 140, 276, 172));
    art_reel(c, CGRectMake(22+88-20, 140+98-20, 40, 40)); art_reel(c, CGRectMake(22+188-20, 140+98-20, 40, 40));
    art_recess(c, CGRectMake(14, 332, 292, 34), 5, dark); art_meter(c, CGRectMake(40, 338, 258, 9), 24, true); art_meter(c, CGRectMake(40, 351, 258, 9), 24, false);
    for (int i = 0; i < 5; i++) art_key(c, CGRectMake(14 + i * 59, 378, 56, 58), i == 1 ? (rgb){.92,.42,.16} : (rgb){.86,.86,.88}, i == 1, (int[]){SYM_PREV, SYM_PLAY, SYM_PAUSE, SYM_NEXT, SYM_EJECT}[i], i == 1 ? (rgb){1,1,1} : k);
    art_fader(c, CGRectMake(20, 460, 26, 40)); art_led(c, CGRectMake(70, 470, 10, 10), (rgb){.3,1,.3}, true); art_led(c, CGRectMake(90, 470, 10, 10), (rgb){.3,1,.3}, false);
    save(c, v[2]); return 0; } }
