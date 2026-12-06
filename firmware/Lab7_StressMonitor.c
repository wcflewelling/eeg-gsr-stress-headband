// Lab7_StressMonitor.c — BME 462 Lab 7, Project 13 (starter code)
// Wyatt Flew
//
// Single-channel EEG + GSR stress monitor on the Pico 2, after Abdul Kader et al., Sensors 2024
// (one Fp1/Fp2 electrode pair, mastoid reference, 1 kHz carrier for skin conductance).
//
//   GP16 -> 1 kHz square wave -> Sallen-Key low-pass (sine) -> Howland pumps A/B -> Fp1/Fp2 (1.5 uA)
//   ADC0 (GP26): EEG = LT1920 -> 0.5-40 Hz band-pass (gain -220) -> level shifter (1.65 V - 0.5 Vin)
//   ADC1 (GP27): GSR = LT1920 -> 1 kHz band-pass (gain -0.5)     -> level shifter (1.65 V - 0.5 Vin)
//
// A timer interrupt at 8 kHz toggles the carrier pin (4 samples high / 4 low) and reads both
// ADC channels. The main loop passes the samples to stress_core and prints one CSV line per
// second. Feedback: onboard LED + GP15 (LED or buzzer) ON while the stress index is high.
//
// Session: sit still, eyes open, for the 120-s baseline, then start the Stroop task.
// Build target Lab7_StressMonitor_SIM replaces the ADC with a synthetic subject (no hardware).

#include <stdio.h>
#include <math.h>
#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "stress_core.h"

#ifndef LAB7_SIMULATE
#define LAB7_SIMULATE 0
#endif

#ifndef LAB7_SWAP_CH
#define LAB7_SWAP_CH 0
#endif
#if LAB7_SWAP_CH                   // board wired with EEG on GP27 and GSR on GP26
#define EEG_ADC_CH    1            // GP27
#define GSR_ADC_CH    0            // GP26
#else
#define EEG_ADC_CH    0            // GP26
#define GSR_ADC_CH    1            // GP27
#endif
#define CARRIER_PIN   16
#define FEEDBACK_PIN  15
#define LED_PIN       PICO_DEFAULT_LED_PIN

#define RB_SIZE 2048               // ring buffer: 256 ms at 8 kHz
static volatile uint16_t rb_eeg[RB_SIZE], rb_gsr[RB_SIZE];
static volatile uint32_t rb_head = 0, rb_tail = 0, rb_overruns = 0, isr_n = 0;
static stress_t sm;

static inline float c2v(uint16_t c) { return c * 3.3f / 4096.0f; }

#if LAB7_SIMULATE
// Synthetic subject: skin 40 kOhm at rest, 32 kOhm during the task; beta 5 -> 12 uV.
static void sim_sample(uint32_t n, uint16_t *eeg, uint16_t *gsr) {
    const float PI = 3.14159265f;
    float t = (float)n / FS_RAW;
    bool task = t >= BASELINE_EPOCHS;
    float z = task ? 32e3f : 40e3f;
    float eeg_uv = 20 * sinf(2 * PI * 10.3f * t) + (task ? 12.0f : 5.0f) * sinf(2 * PI * 18.4f * t);
    float amp = K_Z * z;
    float ve = ADC_MID_V + EEG_GAIN * eeg_uv * 1e-6f;
    float vg = ADC_MID_V + amp * sinf(2 * PI * 1000 * t + 0.7f);
    *eeg = (uint16_t)(ve / 3.3f * 4095); *gsr = (uint16_t)(vg / 3.3f * 4095);
}
#endif

static bool sample_isr(repeating_timer_t *t) {
    gpio_put(CARRIER_PIN, (isr_n % SAMPLES_PER_CYC) < SAMPLES_PER_CYC / 2);   // 1 kHz square
    uint16_t e, g;
#if LAB7_SIMULATE
    sim_sample(isr_n, &e, &g);
#else
    adc_select_input(EEG_ADC_CH); e = adc_read();
    adc_select_input(GSR_ADC_CH); g = adc_read();
#endif
    isr_n++;
    uint32_t next = (rb_head + 1) % RB_SIZE;
    if (next != rb_tail) { rb_eeg[rb_head] = e; rb_gsr[rb_head] = g; rb_head = next; }
    else rb_overruns++;
    return true;
}

int main() {
    stdio_init_all();
    adc_init();
    adc_gpio_init(26);
    adc_gpio_init(27);
    gpio_init(LED_PIN);      gpio_set_dir(LED_PIN, GPIO_OUT);
    gpio_init(FEEDBACK_PIN); gpio_set_dir(FEEDBACK_PIN, GPIO_OUT);
    gpio_init(CARRIER_PIN);  gpio_set_dir(CARRIER_PIN, GPIO_OUT);

    stress_init(&sm);
    sleep_ms(2000);
    printf("\nBME 462 Lab 7 / Project 13 EEG+GSR stress monitor%s%s\n", LAB7_SIMULATE ? " (SIMULATION)" : "",
           LAB7_SWAP_CH ? " (EEG=GP27, GSR=GP26)" : "");
    printf("Sit still, eyes open: %d-s baseline, then start the Stroop task.\n", BASELINE_EPOCHS);
    printf("t_s,SCL_uS,Z_kOhm,alpha_uV2,beta_uV2,beta_alpha,stress_idx,stressed\n");

    repeating_timer_t timer;
    add_repeating_timer_us(-1000000 / FS_RAW, sample_isr, NULL, &timer);   // 125 us

    while (true) {
        if (rb_tail == rb_head) { tight_loop_contents(); continue; }
        uint32_t i = rb_tail;
        float ev = c2v(rb_eeg[i]), gv = c2v(rb_gsr[i]);
        rb_tail = (i + 1) % RB_SIZE;

        if (stress_update(&sm, ev, gv)) {
            const sm_epoch_t *r = &sm.last;
            printf("%lu,%.2f,%.1f,%.1f,%.1f,%.3f,%.2f,%d\n", (unsigned long)r->epoch, r->scl_us, r->z_kohm,
                   r->alpha_uv2, r->beta_uv2, r->ratio, r->stress_idx, r->stressed);
            if (r->epoch == BASELINE_EPOCHS) printf("# Baseline done. Start the Stroop task.\n");
            if (r->z_kohm > 300.0f) printf("# Check electrode contact: |Z| = %.0f kOhm\n", r->z_kohm);
            gpio_put(LED_PIN, r->stressed);
            gpio_put(FEEDBACK_PIN, r->stressed);
            if (rb_overruns) { printf("# WARNING: %lu samples dropped\n", (unsigned long)rb_overruns); rb_overruns = 0; }
        }
    }
}
