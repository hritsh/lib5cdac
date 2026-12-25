// Parametric EQ: up to 10 peaking filters. Pure C, no Apple dependencies.
// Boosts never clip: the whole signal is turned down by the highest boost.
#ifndef PR_EQ_H
#define PR_EQ_H
#include <stdint.h>
#define PR_EQ_BANDS 10
typedef struct { float hz, db, q; } pr_eq_band;
typedef float pr_eq_lr __attribute__((vector_size(8)));       // left and right together
typedef struct {
    int n, slot[PR_EQ_BANDS];                                  // bands in use; flat ones cost nothing
    float c[PR_EQ_BANDS][5], pre;
    pr_eq_lr z[PR_EQ_BANDS][2];
} pr_eq;
void  pr_eq_set(pr_eq *e, const pr_eq_band *b, int n, double rate);
// in: 1 or 2 channels; out: stereo. gain is the volume, 0..1.
void  pr_eq_run(pr_eq *e, const int16_t *in, int channels, int frames, float gain, int16_t *out);
double pr_eq_response_db(const pr_eq *e, double hz, double rate);   // with the turn-down included
#endif
