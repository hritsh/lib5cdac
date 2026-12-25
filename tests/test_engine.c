// Host tests for the playback engine: drift, jitter, underrun, flush, fidelity.
#include "../src/core/pr_engine.h"
#include "../src/core/pr_eq.h"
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

// Audio waiting when output starts: silence is skipped, music is not, and the level settles smoothly.
static void late_start(int silent) {
    pr_engine *e = pr_engine_create(8192); pr_stats s; osc o = {0, 0.1};
    int16_t in[2*1000], out[2*1024]; int low = 1 << 20, worst = 0;
    for (int i = 0; i < 16; i++) { if (silent) memset(in, 0, sizeof in); else tone(&o, in, 1000); pr_engine_push(e, in, 1000); }
    double owed = 0;
    for (int b = 0; b < 44100/1024*240; b++) {
        pr_engine_pull(e, out, 1024); pr_engine_get_stats(e, &s);
        if ((int)s.buffered < low) low = (int)s.buffered;
        if (b > 44100/1024*180 && abs(s.drift_ppm) > worst) worst = abs(s.drift_ppm);
        for (owed += 1024; owed >= 1000; owed -= 1000) { tone(&o, in, 1000); pr_engine_push(e, in, 1000); }
    }
    printf("late start, %s waiting: lowest buffer %d, correction after 3 min %d ppm\n", silent ? "silence" : "music", low, worst);
    CHECK(low > 5500 && s.underruns == 0, "low %d", low); CHECK(worst < 700, "%d ppm", worst);
    pr_engine_destroy(e);
}

static double eq_gain_db(pr_eq *q, double hz) {
    osc o = {0, 2*M_PI*hz/44100}; double in2 = 0, out2 = 0;
    static int16_t in[2*44100], out[2*44100]; tone(&o, in, 44100);
    for (int i = 0; i < 44100; i += 128) { int n = 44100 - i < 128 ? 44100 - i : 128; pr_eq_run(q, in + 2*i, 2, n, 1, out + 2*i); }
    for (int i = 22050; i < 44100; i++) { in2 += (double)in[2*i]*in[2*i]; out2 += (double)out[2*i+1]*out[2*i+1]; }
    return 10*log10(out2/in2);
}
static void eq(void) {
    pr_eq q = {0}; pr_eq_band b[] = {{62, 6, 1.41f}, {250, 0, 1.41f}, {1000, -9, 1.41f}, {8000, 4, 1.41f}, {16000, 12, 1.41f}};
    pr_eq_set(&q, b, 5, 44100);
    CHECK(q.n == 4, "flat band must cost nothing (%d)", q.n);
    double top = -99;
    for (double f = 20; f < 20000; f *= 1.01) { double d = pr_eq_response_db(&q, f, 44100); if (d > top) top = d; }
    CHECK(top < 0.01 && top > -0.1, "headroom: peak %.2f dB", top);
    for (double f = 62; f < 17000; f *= 2.3) {
        double want = pr_eq_response_db(&q, f, 44100), got = eq_gain_db(&q, f);
        CHECK(fabs(want - got) < 0.1, "%.0f Hz: want %.2f got %.2f", f, want, got);
    }
    int16_t loud[512], out[512]; for (int i = 0; i < 512; i++) loud[i] = (i / 2) % 50 < 25 ? 32767 : -32768;
    pr_eq_set(&q, NULL, 0, 44100); pr_eq_run(&q, loud, 2, 256, 1, out); CHECK(!memcmp(loud, out, sizeof out), "flat is bit exact");
    int16_t mono[2] = {1000, -1000}; pr_eq_run(&q, mono, 1, 2, 0.5f, out); CHECK(out[0] == 500 && out[1] == 500 && out[2] == -500, "mono");
    b[0].db = NAN; b[1].db = 900; b[2].hz = -5; pr_eq_set(&q, b, 3, 44100); CHECK(q.n == 0, "bad input ignored");
    puts("eq: done");
}

int main(void) {
    late_start(1); late_start(0); eq();
    drift(0); drift(50); drift(-50); drift(300); drift(-300);
    fidelity(1000, -80); fidelity(10000, -80);
    underrun_and_flush();
    puts(failures ? "FAILED" : "ALL PASSED");
    return failures != 0;
}
