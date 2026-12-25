// lib5cdac playback engine: jitter buffer + clock-drift compensation.
// Pure C, no Apple dependencies, so it can be tested on any host.
//
// One producer thread (network / Bluetooth) calls pr_engine_push().
// One consumer (the audio render callback) calls pr_engine_pull(). It never
// locks, allocates or logs.
#ifndef PR_ENGINE_H
#define PR_ENGINE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct pr_engine pr_engine;

typedef struct {
    uint64_t frames_in;       // frames accepted from the source
    uint64_t frames_out;      // source frames actually played
    uint64_t frames_dropped;  // frames refused because the buffer was full
    uint32_t underruns;       // times playback ran dry
    uint32_t buffered;        // frames waiting now
    int32_t  drift_ppm;       // current rate correction (+ = source runs fast)
    int16_t  peak, peak_l, peak_r;   // output peaks, decaying (~0.3 s)
    bool     playing;         // false while pre-filling
} pr_stats;

// target_frames: level the jitter buffer is held at (sets latency).
pr_engine *pr_engine_create(uint32_t target_frames);
void       pr_engine_destroy(pr_engine *e);

// Producer side. Interleaved stereo s16. Returns frames accepted.
uint32_t   pr_engine_push(pr_engine *e, const int16_t *stereo, uint32_t frames);
// Producer side. Drop everything queued, e.g. on pause/seek.
void       pr_engine_flush(pr_engine *e);

// Consumer side. Always fills `frames`, with silence if there is no data.
void       pr_engine_pull(pr_engine *e, int16_t *stereo, uint32_t frames);

uint32_t   pr_engine_target(const pr_engine *e);
void       pr_engine_get_stats(pr_engine *e, pr_stats *out);

#endif
