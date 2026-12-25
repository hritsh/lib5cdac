// Host tests for the playback engine: drift, jitter, underrun, flush, fidelity.
#include "../src/core/pr_engine.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("  FAIL %s: ", #c); printf(__VA_ARGS__); puts(""); } } while (0)

typedef struct { double ph, inc; } osc;
static void tone(osc *o, int16_t *b, int n) {
    for (int i = 0; i < n; i++) { b[2*i] = b[2*i+1] = (int16_t)lrint(16000 * sin(o->ph)); o->ph += o->inc; }
}
// Residual after least-squares removal of a sine at w (rad/sample), in dB re signal.
static double thd_n(const int16_t *b, int n, double w) {
    double ss=0, cc=0, sc=0, xs=0, xc=0, xx=0;
    for (int i = 0; i < n; i++) { double s=sin(w*i), c=cos(w*i), x=b[2*i]; ss+=s*s; cc+=c*c; sc+=s*c; xs+=x*s; xc+=x*c; xx+=x*x; }
    double d=ss*cc-sc*sc, a=(xs*cc-xc*sc)/d, k=(xc*ss-xs*sc)/d, fit=a*xs+k*xc;
    return 10*log10((xx-fit)/fit);
}

static void drift(double ppm) {
    pr_engine *e = pr_engine_create(4096);
    osc o = {0, 2*M_PI*1000/44100};
    int16_t in[2*700], out[2*512]; double owed = 0; pr_stats s; uint32_t settled = 0;
    const int blocks = 44100/512*600;                       // ten minutes
    for (int b = 0; b < blocks; b++) {
        owed += 512 * (1 + ppm*1e-6);
        while (owed >= 672) { tone(&o, in, 672); pr_engine_push(e, in, 672); owed -= 672; }
        pr_engine_pull(e, out, 512);
        if (b == blocks/2) { pr_engine_get_stats(e, &s); settled = s.underruns; }
    }
    pr_engine_get_stats(e, &s);
    printf("drift %+5.0f ppm: buffered %u, correction %+d ppm, underruns %u, dropped %llu\n", ppm, s.buffered, s.drift_ppm, s.underruns, (unsigned long long)s.frames_dropped);
    CHECK(s.underruns == settled && s.underruns == 0, "%u", s.underruns);
    CHECK(s.frames_dropped == 0, "dropped");
    CHECK(abs((int)s.buffered - 4096) < 1200, "level %u", s.buffered);
    CHECK(fabs(s.drift_ppm - ppm) < 400, "ppm %d", s.drift_ppm);
    pr_engine_destroy(e);
}

static void fidelity(double hz, double limit_db) {
    pr_engine *e = pr_engine_create(4096);
    osc o = {0, 2*M_PI*hz/44100};
    enum { N = 44100 }; int16_t *in = malloc(N*4), *out = malloc(N*4); memset(out, 0, N*4);
    tone(&o, in, N); pr_engine_push(e, in, 4096);            // exact level: ratio stays 1
    int fed = 4096;
    for (int i = 0; i + 256 <= 30000; i += 256) { pr_engine_pull(e, out + 2*i, 256); pr_engine_push(e, in + 2*fed, 256); fed += 256; }
    double db = thd_n(out + 2*1000, 20000, 2*M_PI*hz/44100);
    printf("fidelity %5.0f Hz: residual %.1f dB\n", hz, db);
    CHECK(db < limit_db, "%.1f dB", db);
    free(in); free(out); pr_engine_destroy(e);
}

static void underrun_and_flush(void) {
    pr_engine *e = pr_engine_create(1024); pr_stats s;
    int16_t in[2*1024], out[2*512]; osc o = {0, 0.1}; tone(&o, in, 1024);
    pr_engine_pull(e, out, 512); pr_engine_get_stats(e, &s);
    CHECK(!s.playing && s.underruns == 0, "idle must be silent, not an underrun");
    pr_engine_push(e, in, 1000); pr_engine_pull(e, out, 512); pr_engine_get_stats(e, &s);
    CHECK(!s.playing, "must pre-fill");
    pr_engine_push(e, in, 1024); pr_engine_pull(e, out, 512); pr_engine_get_stats(e, &s);
    CHECK(s.playing, "should start");
    for (int i = 0; i < 8; i++) pr_engine_pull(e, out, 512);
    pr_engine_get_stats(e, &s);
    CHECK(s.underruns == 1 && !s.playing, "one underrun, then rebuffer (%u)", s.underruns);
    pr_engine_push(e, in, 1024); pr_engine_flush(e); pr_engine_pull(e, out, 512); pr_engine_get_stats(e, &s);
    CHECK(s.buffered == 0 && !s.playing, "flush left %u", s.buffered);
    for (int i = 0; i < 100; i++) pr_engine_push(e, in, 1024);
    pr_engine_get_stats(e, &s);
    CHECK(s.frames_dropped > 0 && s.buffered == 65536, "overflow is bounded (%u)", s.buffered);
    puts("underrun / flush / overflow: done");
    pr_engine_destroy(e);
}

int main(void) {
    drift(0); drift(50); drift(-50); drift(300); drift(-300);
    fidelity(1000, -80); fidelity(10000, -80);
    underrun_and_flush();
    puts(failures ? "FAILED" : "ALL PASSED");
    return failures != 0;
}
