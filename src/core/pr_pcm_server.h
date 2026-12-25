// Raw PCM over TCP. Works over Wi-Fi, or over the USB cable through usbmuxd,
// which gives a wired "DAC mode" for a Mac or PC.
//
// Client sends 12 bytes: "PRP1", u32le sample rate, u32le reserved (0),
// then interleaved stereo s16le until it closes. The server answers with one
// JSON status line per second.
#ifndef PR_PCM_SERVER_H
#define PR_PCM_SERVER_H
#include "pr_engine.h"
#define PR_PCM_PORT 7790
typedef struct {
    void (*begin)(void *ctx, double rate, const char *peer);
    void (*end)(void *ctx);
    int  (*status)(void *ctx, char *buf, int len);   // write one JSON object, no newline
    void *ctx;
} pr_pcm_callbacks;
int pr_pcm_server_start(pr_engine *engine, int port, const pr_pcm_callbacks *cb);
#endif
