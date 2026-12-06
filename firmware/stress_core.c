// stress_core.c — simple EEG + GSR processing; see stress_core.h for the overview.
#include "stress_core.h"
#include <math.h>
#include <string.h>

#define PI_F 3.14159265f

// Standard 2nd-order band-pass (peak gain 1 at f0)
static void bp_design(biquad_t *f, float f0, float q) {
    float w = 2 * PI_F * f0 / FS_EEG, al = sinf(w) / (2 * q), a0 = 1 + al;
    memset(f, 0, sizeof(*f));
    f->b0 = al / a0; f->b1 = 0; f->b2 = -al / a0;
    f->a1 = -2 * cosf(w) / a0; f->a2 = (1 - al) / a0;
}
static float bp_step(biquad_t *f, float x) {
    float y = f->b0 * x + f->b1 * f->x1 + f->b2 * f->x2 - f->a1 * f->y1 - f->a2 * f->y2;
    f->x2 = f->x1; f->x1 = x; f->y2 = f->y1; f->y1 = y;
    return y;
}

void stress_init(stress_t *s) {
    memset(s, 0, sizeof(*s));
    for (int k = 0; k < 2; k++) {
        bp_design(&s->alpha[k], 10.5f, 2.5f);   // 8-13 Hz
        bp_design(&s->beta[k], 19.0f, 2.0f);    // 13-25 Hz
    }
}

bool stress_update(stress_t *s, float eeg_v, float gsr_v) {
    s->eeg_sum += eeg_v;
    s->gsr_buf[s->blk_n] = gsr_v;
    if (++s->blk_n < BLOCK_N) return false;
    s->blk_n = 0;

    // ---- one block (4 carrier periods) ----
    float mean = 0, rect = 0;
    for (int i = 0; i < BLOCK_N; i++) mean += s->gsr_buf[i];
    mean /= BLOCK_N;
    for (int i = 0; i < BLOCK_N; i++) rect += fabsf(s->gsr_buf[i] - mean);
    float amp = (PI_F / 2) * rect / BLOCK_N;              // carrier peak amplitude (V)
    float z = amp > 1e-4f ? amp / K_Z : 1e9f;        // skin |Z| in ohms
    s->y_sum += 1e6f / z; s->y_n++;

    float eeg_uv = (s->eeg_sum / BLOCK_N - ADC_MID_V) / EEG_GAIN * 1e6f;
    s->eeg_sum = 0;
    float a = bp_step(&s->alpha[1], bp_step(&s->alpha[0], eeg_uv));
    float b = bp_step(&s->beta[1], bp_step(&s->beta[0], eeg_uv));
    s->pa += a * a; s->pb += b * b;
    if (++s->eeg_n < EPOCH_N) return false;

    // ---- one epoch (1 s) ----
    sm_epoch_t *e = &s->last;
    e->alpha_uv2 = s->pa / EPOCH_N; e->beta_uv2 = s->pb / EPOCH_N;
    e->ratio = e->alpha_uv2 > 1e-9f ? e->beta_uv2 / e->alpha_uv2 : 0;
    e->scl_us = s->y_sum / s->y_n;
    e->z_kohm = 1e3f / e->scl_us;
    s->pa = s->pb = s->y_sum = 0; s->eeg_n = s->y_n = 0;
    e->epoch = ++s->epoch;

    if (s->epoch <= BASELINE_EPOCHS) {                     // resting baseline
        s->r_sum += e->ratio; s->r_sq += e->ratio * e->ratio;
        s->y_bsum += e->scl_us; s->y_bsq += e->scl_us * e->scl_us;
        e->stress_idx = 0; e->stressed = false;
    } else {
        double n = BASELINE_EPOCHS;
        double rm = s->r_sum / n, ym = s->y_bsum / n;
        double rsd = sqrt(fmax(s->r_sq / n - rm * rm, 0)), ysd = sqrt(fmax(s->y_bsq / n - ym * ym, 0));
        if (rsd < 0.05 * rm) rsd = 0.05 * rm + 1e-9;           // avoid dividing by ~0
        if (ysd < 0.05) ysd = 0.05;
        e->stress_idx = 0.5f * (float)((e->ratio - rm) / rsd + (e->scl_us - ym) / ysd);
        e->stressed = e->stress_idx > STRESS_Z_THRESH;
    }
    return true;
}
