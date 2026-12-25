#include "bt_audio.h"
#include "../core/pr_engine.h"
#include "../core/pr_output.h"
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/time.h>
#include <unistd.h>

// iOS can take a while to start or stop audio, so that happens on its own thread and never
// holds up Bluetooth. The newest request wins.
static pr_engine *engine;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static uint32_t wanted, serial;

static void *worker(void *arg) {
    (void)arg;
    pthread_setname_np("pr.audio");
    uint32_t done = 0;
    pthread_mutex_lock(&lock);
    for (;;) {
        while (serial == done) pthread_cond_wait(&changed, &lock);
        uint32_t rate = wanted; done = serial;
        pthread_mutex_unlock(&lock);
        if (rate) {
            int e = pr_output_start(engine, rate);
            printf("audio output at %u Hz: %s (%d)\n", (unsigned)rate, e ? "FAILED" : "ok", e);
        } else pr_output_stop();
        pthread_mutex_lock(&lock);
    }
    return NULL;
}
static void request(uint32_t rate) {
    if (!engine) {
        pthread_t t;
        engine = pr_engine_create(8192);
        pthread_create(&t, NULL, worker, NULL);
    }
    pr_engine_flush(engine);
    pthread_mutex_lock(&lock);
    wanted = rate; serial++;
    pthread_cond_signal(&changed);
    pthread_mutex_unlock(&lock);
}
void bt_audio_start(uint32_t rate) { request(rate); }
void bt_audio_stop(void) { if (engine) request(0); }
void bt_audio_push(const int16_t *s, uint32_t frames) { if (engine) pr_engine_push(engine, s, frames); }
void bt_audio_peaks(int *l, int *r) {                      // 0..32767
    pr_stats s = {0};
    if (engine) pr_engine_get_stats(engine, &s);
    *l = s.peak_l; *r = s.peak_r;
}
void bt_audio_status(char *json, int len) {
    pr_stats s = {0}; char route[48] = ""; double hw = 0, ms = 0;
    if (engine) { pr_engine_get_stats(engine, &s); pr_output_route(route, sizeof route, &hw, &ms); }
    snprintf(json, (size_t)len, "\"route\":\"%s\",\"hw\":%.0f,\"sound\":%s,\"buffer_ms\":%.0f,\"under\":%u,\"dropped\":%llu,\"ppm\":%d",
        route, hw, s.playing && wanted ? "true" : "false", wanted ? (double)s.buffered / 44.1 + ms : 0, (unsigned)s.underruns, s.frames_dropped, (int)s.drift_ppm);
}
// iOS took the output away (call, another app, media server restart) and gave it back, or the
// headphones were unplugged.
static void (*pause_source)(void);
static void on_output(int event) {
    if (event == PR_OUTPUT_LOST || event == PR_OUTPUT_UNPLUGGED) { if (wanted && pause_source) pause_source(); }
    else if (event == PR_OUTPUT_BACK && wanted) request(wanted);
}
void bt_audio_watch(void (*pause)(void)) { pause_source = pause; pr_output_watch(on_output); }
static double now(void) { struct timeval t; gettimeofday(&t, NULL); return (double)t.tv_sec + t.tv_usec / 1e6; }
int bt_audio_tone(int seconds, double dbfs) {
    int16_t b[441 * 2]; double amp = 32767 * pow(10, dbfs / 20); uint64_t n = 0;
    bt_audio_start(44100);
    double start = now();
    for (int i = 0; i < seconds * 100; i++) {
        for (int k = 0; k < 441; k++, n++) b[2 * k] = b[2 * k + 1] = (int16_t)lrint(amp * sin(2 * M_PI * 1870 * (double)n / 44100));
        bt_audio_push(b, 441);
        // Pace by the clock: iOS stretches a daemon's short sleeps.
        while ((double)n / 44100 > now() - start) usleep(3000);
        if (i % 100 == 99) { char l[300]; bt_audio_status(l, sizeof l); printf("%.1f s: %s\n", now() - start, l); }
    }
    bt_audio_stop(); sleep(1);
    return 0;
}
