#import <Foundation/Foundation.h>
#include "bt_media.h"
#include "bt_nowplaying.h"

// MediaRemote is private; declared from its exported symbols and checked on iOS 10.3.3.
#define KEY(n) extern CFStringRef kMRMediaRemoteNowPlayingInfo##n
KEY(Title); KEY(Artist); KEY(Album); KEY(Duration); KEY(ElapsedTime); KEY(PlaybackRate); KEY(ArtworkData); KEY(ArtworkMIMEType);
#define K(n) (__bridge id)kMRMediaRemoteNowPlayingInfo##n
extern void MRMediaRemoteSetNowPlayingInfo(CFDictionaryRef);
extern void MRMediaRemoteSetCanBeNowPlayingApplication(Boolean);
extern void *MRMediaRemoteAddCommandHandlerBlock(CFArrayRef (^)(uint32_t, CFDictionaryRef));   // must return a retained array
extern CFTypeRef MRMediaRemoteCommandInfoCreate(CFAllocatorRef);
extern void MRMediaRemoteCommandInfoSetEnabled(CFTypeRef, Boolean);
extern void MRMediaRemoteCommandInfoSetCommand(CFTypeRef, uint32_t);
extern CFTypeRef MRMediaRemoteGetLocalOrigin(void);
extern void MRMediaRemoteSetSupportedCommands(CFArrayRef, CFTypeRef, dispatch_queue_t, void (^)(uint32_t));

static NSMutableDictionary *info;                // main thread only
static bool claimed;

static void claim(void (*button)(int)) {
    MRMediaRemoteAddCommandHandlerBlock(^CFArrayRef(uint32_t cmd, CFDictionaryRef o) {
        (void)o;
        static const int map[] = { MEDIA_PLAY, MEDIA_PAUSE, MEDIA_TOGGLE, MEDIA_PAUSE, MEDIA_NEXT, MEDIA_PREV };
        printf("iOS button %u\n", (unsigned)cmd);
        if (cmd < 6) button(map[cmd]);
        return (CFArrayRef)CFBridgingRetain(@[@0]);
    });
    NSMutableArray *a = [NSMutableArray array];
    for (uint32_t i = 0; i < 6; i++) {
        CFTypeRef c = MRMediaRemoteCommandInfoCreate(NULL);
        MRMediaRemoteCommandInfoSetCommand(c, i); MRMediaRemoteCommandInfoSetEnabled(c, 1);
        [a addObject:(__bridge_transfer id)c];
    }
    MRMediaRemoteSetSupportedCommands((__bridge CFArrayRef)a, MRMediaRemoteGetLocalOrigin(), dispatch_get_main_queue(), ^(uint32_t s) { (void)s; });
}
static void change(void (^edit)(void)) {
    dispatch_async(dispatch_get_main_queue(), ^{
        edit();
        if (claimed) MRMediaRemoteSetNowPlayingInfo((__bridge CFDictionaryRef)info);
    });
}
static void (*on_button)(int);
void np_start(void (*button)(int)) { on_button = button; info = [NSMutableDictionary dictionary]; }
void np_track(const char *t, const char *ar, const char *al, uint32_t ms) {
    NSString *title = @(t), *artist = @(ar), *album = @(al);          // nil if not valid UTF-8
    change(^{
        info[K(Title)] = title; info[K(Artist)] = artist; info[K(Album)] = album;
        info[K(Duration)] = @(ms / 1000.0);
    });
}
void np_play(bool playing, uint32_t pos) {
    change(^{
        // Take over the lock screen only when music starts, not merely because we are running.
        if (playing && !claimed) { claimed = true; claim(on_button); MRMediaRemoteSetCanBeNowPlayingApplication(1); }
        info[K(PlaybackRate)] = @(playing ? 1 : 0); info[K(ElapsedTime)] = @(pos / 1000.0);
    });
}
void np_art(const void *jpeg, uint32_t len) {
    NSData *d = jpeg ? [NSData dataWithBytes:jpeg length:len] : nil;
    change(^{ info[K(ArtworkData)] = d; info[K(ArtworkMIMEType)] = d ? @"image/jpeg" : nil; });
}
