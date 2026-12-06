// test_stress_host.c — desktop test of stress_core (no Pico needed).
// Build and run: cc -O2 test_stress_host.c stress_core.c -lm -o test_stress && ./test_stress
#include "stress_core.h"
#include <stdio.h>
#include <math.h>

static const float PI = 3.14159265f;
static int fails = 0;

static void check(const char *n, float got, float want, float tol) {
    float e = fabsf(got - want) / want; bool ok = e <= tol; if (!ok) fails++;
    printf("%-40s got %9.3f want %9.3f err %5.1f%% %s\n", n, got, want, 100 * e, ok ? "PASS" : "FAIL");
}

// One raw sample pair at sample index n for a subject with skin Z (ohm), EEG alpha and beta amplitudes (uV)
static void sample(long n, float z, float beta_uv, float alpha_uv, float *eeg_v, float *gsr_v) {
    float t = (float)n / FS_RAW;
    float eeg_uv = alpha_uv * sinf(2 * PI * 10.3f * t) + beta_uv * sinf(2 * PI * 18.4f * t);
    float carrier_eeg = 0.2f * sinf(2 * PI * 1000 * t);             // carrier leaking into ADC0
    *eeg_v = ADC_MID_V + EEG_GAIN * eeg_uv * 1e-6f + carrier_eeg;
    float amp = K_Z * z;
    *gsr_v = ADC_MID_V + amp * sinf(2 * PI * 1000 * t + 0.7f) + 0.005f * sinf(2 * PI * 3000 * t);
}

int main(void) {
    static stress_t s;
    // 1) |Z| recovery at fixed loads
    const float loads[] = {5e3f, 10e3f, 40e3f, 100e3f};
    for (int i = 0; i < 4; i++) {
        float z = loads[i];
        stress_init(&s);
        for (long n = 0; n < FS_RAW * 2; n++) { float a, b; sample(n, z, 5, 20, &a, &b); stress_update(&s, a, b); }
        char nm[64]; snprintf(nm, sizeof nm, "|Z| for %.0f kOhm (kOhm)", z / 1e3);
        check(nm, s.last.z_kohm, z / 1e3f, 0.05f);
    }
    // 2) band separation with pure tones: alpha-only (20 uV -> 200 uV^2), beta-only (10 uV -> 50 uV^2)
    for (int k = 0; k < 2; k++) {
        stress_init(&s);
        for (long n = 0; n < FS_RAW * 3; n++) { float a, b; sample(n, 40e3f, k ? 10 : 0, k ? 0 : 20, &a, &b); stress_update(&s, a, b); }
        float in = k ? s.last.beta_uv2 : s.last.alpha_uv2, out = k ? s.last.alpha_uv2 : s.last.beta_uv2;
        check(k ? "beta power, beta-only input (uV^2)" : "alpha power, alpha-only input (uV^2)", in, k ? 50 : 200, 0.25f);
        printf("   leakage into other band: %.1f%%  %s\n", 100 * out / in, out < 0.15f * in ? "PASS" : "FAIL");
        if (out >= 0.15f * in) fails++;
    }
    // 3) session: 120 s rest (Z 40k, beta 5 uV) then stress (Z falls to 32k, beta 12 uV)
    stress_init(&s);
    int first = -1;
    for (long n = 0; n < (long)FS_RAW * 150; n++) {
        float t = (float)n / FS_RAW; bool st = t >= 120;
        float a, b; sample(n, st ? 32e3f : 40e3f * (1 + 0.01f * sinf(0.2f * t)), st ? 12 : 5, 20, &a, &b);
        if (stress_update(&s, a, b) && s.last.stressed && first < 0) first = (int)s.last.epoch;
    }
    printf("stress flag first at epoch %d (task starts after epoch 120)  %s\n", first, (first > 120 && first <= 123) ? "PASS" : "FAIL");
    if (!(first > 120 && first <= 123)) fails++;
    printf(fails ? "FAILURES: %d\n" : "ALL PASS\n", fails);
    return fails;
}
