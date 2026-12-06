// Lab7_ADC_Diag.c — raw ADC check for the Lab 7 EEG+GSR front end.
// Same hardware setup as Lab7_StressMonitor: 1 kHz square carrier on GP16, both ADCs sampled at 8 kS/s.
// Every 0.5 s prints, for GP26 (EEG) and GP27 (GSR):
//   mean, min, max, peak-to-peak (V), and the 1 kHz component amplitude (V, single-bin DFT).
// For GP27 it also prints the |Z| the stress firmware would report (A_1k / K_Z).
#include <stdio.h>
#include <math.h>
#include "pico/stdlib.h"
#include "hardware/adc.h"

#define CARRIER_PIN 16
#define FS          8000
#define SPC         8                 // samples per carrier cycle
#define WIN_N       (FS / 2)          // 0.5-s window
#define K_Z         3.47e-6f          // must match stress_core.h

typedef struct {
    uint32_t n;
    uint32_t sum[2];
    uint16_t mn[2], mx[2];
    float    re[2], im[2];            // 1 kHz DFT accumulators (ADC counts)
} stats_t;

static stats_t acc, ready;            // acc: ISR only; ready: handed over via ready_flag
static volatile bool ready_flag = false;
static volatile uint32_t isr_n = 0;
static float cos_t[SPC], sin_t[SPC];

static void reset_acc(void) {
    acc.n = 0;
    for (int c = 0; c < 2; c++) { acc.sum[c] = 0; acc.mn[c] = 4095; acc.mx[c] = 0; acc.re[c] = 0; acc.im[c] = 0; }
}

static bool sample_isr(repeating_timer_t *t) {
    uint32_t k = isr_n % SPC;
    gpio_put(CARRIER_PIN, k < SPC / 2);                 // identical carrier to the stress firmware
    uint16_t v[2];
    adc_select_input(0); v[0] = adc_read();             // GP26 EEG
    adc_select_input(1); v[1] = adc_read();             // GP27 GSR
    isr_n++;
    for (int c = 0; c < 2; c++) {
        acc.sum[c] += v[c];
        if (v[c] < acc.mn[c]) acc.mn[c] = v[c];
        if (v[c] > acc.mx[c]) acc.mx[c] = v[c];
        acc.re[c] += v[c] * cos_t[k];
        acc.im[c] += v[c] * sin_t[k];
    }
    if (++acc.n >= WIN_N) {
        if (!ready_flag) { ready = acc; __sync_synchronize(); ready_flag = true; }
        reset_acc();
    }
    return true;
}

static inline float c2v(float c) { return c * 3.3f / 4096.0f; }

// RP2350 ADC noise alone is ~40-50 mV p-p, so judge signal by p-p above that and by the 1 kHz bin.
static const char *flag(int ch, float mean, float pp, float a1k) {
    if (mean < 0.05f) return "STUCK LOW (0 V: open/grounded/no level shift)";
    if (mean > 3.25f) return "STUCK HIGH (3.3 V: railed)";
    bool off = fabsf(mean - 1.65f) > 0.25f;
    if (ch == 1 && a1k < 0.020f) return off ? "NO CARRIER + DC OFF-CENTER (expect ~1.65 V)" : "NO CARRIER (<20 mV at 1 kHz)";
    if (ch == 0 && pp < 0.080f)  return off ? "FLAT (ADC noise only) + DC OFF-CENTER (expect ~1.65 V)" : "FLAT (ADC noise only)";
    return off ? "signal, but DC OFF-CENTER (expect ~1.65 V)" : "ok";
}

int main() {
    stdio_init_all();
    adc_init();
    adc_gpio_init(26);
    adc_gpio_init(27);
    gpio_init(CARRIER_PIN); gpio_set_dir(CARRIER_PIN, GPIO_OUT);
    for (int k = 0; k < SPC; k++) {
        cos_t[k] = cosf(2 * 3.14159265f * k / SPC);
        sin_t[k] = sinf(2 * 3.14159265f * k / SPC);
    }
    reset_acc();
    sleep_ms(2000);
    printf("\nBME 462 Lab 7 ADC diagnostic (1 kHz carrier on GP16, 8 kS/s, 0.5-s windows)\n");
    printf("Expect: GP26 mean ~1.65 V with small wiggle; GP27 mean ~1.65 V with a 1 kHz sine,\n");
    printf("        A_1k ~0.17-1.7 V for 50-500 kOhm skin (|Z| = A_1k / %.2e V/Ohm).\n", K_Z);
    printf("t_s,ch,mean_V,min_V,max_V,pp_V,A_1k_V,note\n");

    repeating_timer_t timer;
    add_repeating_timer_us(-1000000 / FS, sample_isr, NULL, &timer);

    uint32_t win = 0;
    while (true) {
        if (!ready_flag) { tight_loop_contents(); continue; }
        __sync_synchronize();
        stats_t s = ready;
        __sync_synchronize();
        ready_flag = false;
        win++;
        float t = win * 0.5f;
        for (int c = 0; c < 2; c++) {
            float mean = c2v((float)s.sum[c] / s.n);
            float mn = c2v(s.mn[c]), mx = c2v(s.mx[c]), pp = mx - mn;
            float a1k = c2v(2.0f * sqrtf(s.re[c] * s.re[c] + s.im[c] * s.im[c]) / s.n);
            printf("%.1f,%s,%.3f,%.3f,%.3f,%.3f,%.4f,%s", t, c ? "GP27_GSR" : "GP26_EEG",
                   mean, mn, mx, pp, a1k, flag(c, mean, pp, a1k));
            if (c == 1) printf(" | |Z|=%.1f kOhm", a1k / K_Z / 1e3f);
            printf("\n");
        }
    }
}
