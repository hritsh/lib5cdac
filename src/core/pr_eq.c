#include "pr_eq.h"
#include <math.h>
#include <string.h>

static double bands_db(const pr_eq *e, double hz, double rate) {
    double w = 2 * M_PI * hz / rate, c1 = cos(w), s1 = sin(w), c2 = cos(2 * w), s2 = sin(2 * w), db = 0;
    for (int i = 0; i < e->n; i++) {
        const float *c = e->c[i];
        double nr = c[0] + c[1] * c1 + c[2] * c2, ni = c[1] * s1 + c[2] * s2;
        double dr = 1 + c[3] * c1 + c[4] * c2, di = c[3] * s1 + c[4] * s2;
        db += 10 * log10((nr * nr + ni * ni) / (dr * dr + di * di));
    }
    return db;
}
double pr_eq_response_db(const pr_eq *e, double hz, double rate) { return bands_db(e, hz, rate) + 20 * log10(e->pre); }

void pr_eq_set(pr_eq *e, const pr_eq_band *b, int n, double rate) {
    pr_eq old = *e;
    memset(e, 0, sizeof *e);
    for (int i = 0; i < n && i < PR_EQ_BANDS; i++) {
        if (!(fabsf(b[i].db) >= 0.05f && fabsf(b[i].db) <= 24) || !(b[i].hz > 0 && b[i].hz < rate * 0.45) || !(b[i].q > 0.05f)) continue;
        // Peaking filter from the Audio EQ Cookbook.
        double A = pow(10, b[i].db / 40), w = 2 * M_PI * b[i].hz / rate, al = sin(w) / (2 * b[i].q), a0 = 1 + al / A;
        float *c = e->c[e->n];
        c[0] = (float)((1 + al * A) / a0); c[1] = c[3] = (float)(-2 * cos(w) / a0);
        c[2] = (float)((1 - al * A) / a0); c[4] = (float)((1 - al / A) / a0);
        for (int k = 0; k < old.n; k++) if (old.slot[k] == i) memcpy(e->z[e->n], old.z[k], sizeof e->z[0]);   // no click
        e->slot[e->n++] = i;
    }
    double top = 0;
    for (int i = 0; i <= 300 && e->n; i++) {        // log steps for the bass, even steps where filters get narrow
        double d = bands_db(e, i < 150 ? 20 * pow(250, i / 150.0) : 5000 + (i - 150) * 100, rate);
        if (d > top) top = d;
    }
    e->pre = (float)pow(10, -top / 20);
}

static inline int16_t clip(float v) { return v >= 32767.f ? 32767 : v <= -32768.f ? -32768 : (int16_t)lrintf(v); }

void pr_eq_run(pr_eq *e, const int16_t *in, int channels, int frames, float gain, int16_t *out) {
    float g = gain * (e->n ? e->pre : 1.f);
    if (g == 1.f && !e->n && channels == 2) { memcpy(out, in, (size_t)frames * 4); return; }
    pr_eq_lr buf[256];
    while (frames > 0) {
        int n = frames < 256 ? frames : 256;
        for (int i = 0; i < n; i++) buf[i] = (pr_eq_lr){ (float)in[channels * i] * g, (float)in[channels * i + channels - 1] * g };
        for (int k = 0; k < e->n; k++) {
            const float *c = e->c[k], b0 = c[0], b1 = c[1], b2 = c[2], a1 = c[3], a2 = c[4];
            pr_eq_lr z1 = e->z[k][0], z2 = e->z[k][1];
            for (int i = 0; i < n; i++) {
                pr_eq_lr x = buf[i], y = x * b0 + z1;
                z1 = x * b1 - y * a1 + z2; z2 = x * b2 - y * a2;
                buf[i] = y;
            }
            e->z[k][0] = z1; e->z[k][1] = z2;
        }
        for (int i = 0; i < n; i++) { out[2 * i] = clip(buf[i][0]); out[2 * i + 1] = clip(buf[i][1]); }
        in += channels * n; out += 2 * n; frames -= n;
    }
}
