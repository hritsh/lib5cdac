#include "pr_engine.h"

#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define RING_FRAMES (1u << 16)          // ~1.5 s at 44.1 kHz
#define RING_MASK   (RING_FRAMES - 1)
#define TAPS        16                  // windowed-sinc length
#define PHASES      256
#define MAX_PPM     3000.0f             // 0.3 %: inaudible, far above real drift
#define FADE_FRAMES 64

struct pr_engine {
    int16_t ring[RING_FRAMES][2];
    atomic_uint head;                   // written by the producer
    atomic_uint tail;                   // written by the consumer
    atomic_uint flush_to;               // producer asks consumer to skip to here
    atomic_bool flush_pending;

    uint32_t target;
    float    coeff[PHASES + 1][TAPS];

    // consumer-only state
    bool     playing;
    double   phase;                     // fractional read position, 0..1
    float    level;                     // smoothed fill level
    float    integral;                  // learned steady-state drift
    uint32_t fade;

    atomic_uint_fast64_t in, out, dropped;
    atomic_uint underruns;
    atomic_int  ppm, peak[2];
    atomic_bool playing_pub;
};

static void build_filter(pr_engine *e) {
    const double fc = 0.96;             // slightly below Nyquist
    for (int p = 0; p <= PHASES; p++) {
        double sum = 0, frac = (double)p / PHASES;
        for (int t = 0; t < TAPS; t++) {
            double x = (t - (TAPS / 2 - 1)) - frac;
            double s = x == 0 ? fc : sin(M_PI * fc * x) / (M_PI * x);
            double w = x / (TAPS / 2.0);
            w = fabs(w) >= 1 ? 0 : 0.42 + 0.5 * cos(M_PI * w) + 0.08 * cos(2 * M_PI * w);
            e->coeff[p][t] = (float)(s * w);
            sum += s * w;
        }
        for (int t = 0; t < TAPS; t++) e->coeff[p][t] /= (float)sum;
    }
}

pr_engine *pr_engine_create(uint32_t target_frames) {
    pr_engine *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    if (target_frames < 256) target_frames = 256;
    if (target_frames > RING_FRAMES / 2) target_frames = RING_FRAMES / 2;
    e->target = target_frames;
    build_filter(e);
    return e;
}

void pr_engine_destroy(pr_engine *e) { free(e); }

uint32_t pr_engine_push(pr_engine *e, const int16_t *src, uint32_t frames) {
    uint32_t head = atomic_load_explicit(&e->head, memory_order_relaxed);
    uint32_t tail = atomic_load_explicit(&e->tail, memory_order_acquire);
    uint32_t space = RING_FRAMES - (head - tail);
    uint32_t n = frames < space ? frames : space;
    uint32_t at = head & RING_MASK, first = RING_FRAMES - at;
    if (first > n) first = n;
    memcpy(e->ring[at], src, first * 4);
    memcpy(e->ring[0], src + first * 2, (n - first) * 4);
    atomic_store_explicit(&e->head, head + n, memory_order_release);
    atomic_fetch_add(&e->in, n);
    if (n < frames) atomic_fetch_add(&e->dropped, frames - n);
    return n;
}

void pr_engine_flush(pr_engine *e) {
    atomic_store(&e->flush_to, atomic_load(&e->head));
    atomic_store_explicit(&e->flush_pending, true, memory_order_release);
}

static inline int16_t clip16(float v) {
    if (v > 32767.f) return 32767;
    if (v < -32768.f) return -32768;
    return (int16_t)lrintf(v);
}

// Slow PI loop: hold the buffer at its target by changing speed very slightly.
static double update_rate(pr_engine *e, uint32_t avail, uint32_t frames) {
    float dt = (float)frames / 44100.f;
    float a = dt / 2.0f;                 // ~2 s smoothing hides packet jitter
    if (a > 1) a = 1;
    e->level += ((float)avail - e->level) * a;
    float err = e->level - (float)e->target;
    float ppm = err * 1.2f + e->integral;      // overdamped: settles without swinging
    if (fabsf(ppm) < MAX_PPM) e->integral += err * dt * 0.01f;
    if (ppm > MAX_PPM) ppm = MAX_PPM;
    if (ppm < -MAX_PPM) ppm = -MAX_PPM;
    atomic_store_explicit(&e->ppm, (int)ppm, memory_order_relaxed);
    return 1.0 + ppm * 1e-6;
}

void pr_engine_pull(pr_engine *e, int16_t *dst, uint32_t frames) {
    uint32_t tail = atomic_load_explicit(&e->tail, memory_order_relaxed);
    if (atomic_exchange_explicit(&e->flush_pending, false, memory_order_acquire)) {
        uint32_t to = atomic_load(&e->flush_to);
        if ((int32_t)(to - tail) > 0) tail = to;
        atomic_store_explicit(&e->tail, tail, memory_order_release);
        e->playing = false;
    }
    uint32_t head = atomic_load_explicit(&e->head, memory_order_acquire);
    uint32_t avail = head - tail, start = tail, i = 0;

    if (!e->playing && avail >= e->target) {
        // Output can take a moment to start while audio piles up. Drop that excess, but only
        // while it is silence, so the start of a song is never cut.
        while (avail > e->target && abs(e->ring[tail & RING_MASK][0]) < 4 && abs(e->ring[tail & RING_MASK][1]) < 4) { tail++; avail--; }
        start = tail;
        e->playing = true;
        e->phase = 0;
        e->level = (float)avail;
        e->fade = 0;
    }
    if (e->playing) {
        double step = update_rate(e, avail, frames);
        int pl = atomic_load_explicit(&e->peak[0], memory_order_relaxed), pr = atomic_load_explicit(&e->peak[1], memory_order_relaxed);
        pl -= pl * (int)frames / 13000; pr -= pr * (int)frames / 13000;        // meter decay
        for (; i < frames; i++) {
            if (head - tail < TAPS + 1) {          // ran dry
                atomic_fetch_add(&e->underruns, 1);
                e->playing = false;
                break;
            }
            double fp = e->phase * PHASES;
            int ph = (int)fp;
            float mix = (float)(fp - ph), l = 0, r = 0;
            const float *c0 = e->coeff[ph], *c1 = e->coeff[ph + 1];
            for (int t = 0; t < TAPS; t++) {
                const int16_t *s = e->ring[(tail + t) & RING_MASK];
                float c = c0[t] + (c1[t] - c0[t]) * mix;
                l += c * s[0];
                r += c * s[1];
            }
            if (e->fade < FADE_FRAMES) {
                float g = (float)++e->fade / FADE_FRAMES;
                l *= g; r *= g;
            }
            dst[2 * i] = clip16(l);
            dst[2 * i + 1] = clip16(r);
            int al = abs((int)dst[2 * i]), ar = abs((int)dst[2 * i + 1]);
            if (al > pl) pl = al;
            if (ar > pr) pr = ar;
            e->phase += step;
            while (e->phase >= 1.0) { e->phase -= 1.0; tail++; }
        }
        atomic_store_explicit(&e->peak[0], pl > 32767 ? 32767 : pl, memory_order_relaxed);
        atomic_store_explicit(&e->peak[1], pr > 32767 ? 32767 : pr, memory_order_relaxed);
    } else { atomic_store_explicit(&e->peak[0], 0, memory_order_relaxed); atomic_store_explicit(&e->peak[1], 0, memory_order_relaxed); }
    if (i < frames) memset(dst + 2 * i, 0, (frames - i) * 4);
    atomic_store_explicit(&e->tail, tail, memory_order_release);
    atomic_fetch_add(&e->out, tail - start);
    atomic_store_explicit(&e->playing_pub, e->playing, memory_order_relaxed);
}

uint32_t pr_engine_target(const pr_engine *e) { return e->target; }

void pr_engine_get_stats(pr_engine *e, pr_stats *s) {
    s->frames_in = atomic_load(&e->in);
    s->frames_out = atomic_load(&e->out);
    s->frames_dropped = atomic_load(&e->dropped);
    s->underruns = atomic_load(&e->underruns);
    s->buffered = atomic_load(&e->head) - atomic_load(&e->tail);
    s->drift_ppm = atomic_load(&e->ppm);
    s->peak_l = (int16_t)atomic_load(&e->peak[0]);
    s->peak_r = (int16_t)atomic_load(&e->peak[1]);
    s->peak = s->peak_l > s->peak_r ? s->peak_l : s->peak_r;
    s->playing = atomic_load(&e->playing_pub);
}
