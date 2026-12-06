// stress_core.h — BME 462 Lab 7, Project 13: EEG + GSR stress monitor (simple version)
// One forehead electrode pair carries both signals (after Abdul Kader et al., Sensors 2024):
//   Two Howland pumps drive a constant 1 kHz current (I = V_SIN / 1 Mohm = 1.5 uA) through Fp1-Fp2.
//   ADC0 (EEG): LT1920 (G=10) -> 0.5-40 Hz band-pass (gain -220) -> Lab 3 level shifter (1.65 V - 0.5 Vin)
//   ADC1 (GSR): LT1920 (G=10) -> 1 kHz band-pass (gain -0.5)     -> Lab 3 level shifter (1.65 V - 0.5 Vin)
//
// Processing (no FFT, no lock-in):
//   * Every 32 samples (= 4 carrier periods at 8 kS/s):
//       EEG sample  = average of the 32 ADC0 samples (the 1 kHz carrier averages out)
//       GSR amplitude = (pi/2) x average |ADC1 - its mean|  (rectified average of a sine)
//       skin |Z| = A / K_Z  (constant current, so the carrier amplitude is proportional to |Z|)
//   * EEG at 250 S/s goes through two digital band-pass filters (alpha 8-13 Hz, beta 13-25 Hz,
//     each a 2nd-order biquad applied twice);
//     band power = mean square of each filter output over a 1-s epoch.
//   * First 120 s = resting baseline (mean, SD). After that:
//       stress index = average z-score of (beta/alpha) and skin conductance; LED on if > 1.
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define CARRIER_HZ      1000
#define SAMPLES_PER_CYC 8
#define FS_RAW          8000        // per channel
#define BLOCK_N         32          // 4 carrier periods
#define FS_EEG          250         // FS_RAW / BLOCK_N
#define EPOCH_N         250         // 1-s epoch of EEG samples
#define BASELINE_EPOCHS 120         // 2-min resting baseline
#define STRESS_Z_THRESH 1.0f

#define ADC_MID_V       1.65f       // level-shifter output for 0 V input
#define EEG_GAIN        1100.0f     // ADC0 volts per volt of EEG at the electrodes (10 x 220 x 0.5)
#define K_Z             3.47e-6f    // ADC1 carrier volts per ohm of skin |Z| (0.5 x 0.5 x 10 x 1.5 uA, simulated);
                                    // calibrate: K_Z = A_measured / R_test with a known test resistor

typedef struct {
    uint32_t epoch;
    float scl_us;       // skin conductance level (1/|Z|), uS
    float z_kohm;       // skin-electrode |Z|, kOhm
    float alpha_uv2, beta_uv2, ratio;   // band powers (uV^2) and beta/alpha
    float stress_idx;
    bool  stressed;
} sm_epoch_t;

typedef struct { float b0, b1, b2, a1, a2, x1, x2, y1, y2; } biquad_t;

typedef struct {
    int      blk_n;
    float    eeg_sum, gsr_buf[BLOCK_N];
    biquad_t alpha[2], beta[2];   // each band = two identical biquads in series (4th order)
    float    pa, pb, y_sum;
    int      eeg_n, y_n;
    uint32_t epoch;
    double   r_sum, r_sq, y_bsum, y_bsq;   // baseline sums
    sm_epoch_t last;
} stress_t;

void stress_init(stress_t *s);
// Feed one simultaneous (EEG, GSR) ADC pair in volts at FS_RAW. Returns true once per epoch.
bool stress_update(stress_t *s, float eeg_volts, float gsr_volts);
