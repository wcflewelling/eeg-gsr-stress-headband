# EEG + Skin Conductance Stress Biofeedback Headband

A single-electrode-pair headband that measures **frontal EEG** and **skin conductance (GSR/EDA)** at the same time, combines them into a stress index, and turns on a biofeedback light when stress rises above the wearer's resting level.

Wyatt Flewelling and Mason Hanneman · BME 462 Medical Instrumentation, University of Wisconsin–Madison · Fall 2026

![Block diagram](docs/block-diagram.png)

## The idea

EEG lives at 0.5–40 Hz. Skin conductance can be measured by pushing a tiny constant current through the skin and reading the voltage. If that current is a **1 kHz carrier**, both signals can share **one electrode pair** (Fp1/Fp2, mastoid reference) and be pulled apart with filters: a low-pass path for EEG and a 1 kHz band-pass path for skin impedance. Prior work with this single-channel approach raised stress-classification accuracy from 70.3% (EEG alone) to 84.6% (EEG + skin conductance) [Abdul Kader et al., *Sensors* 2024].

## Hardware: 9-amplifier analog front end

| Block | Design |
|---|---|
| Carrier | Pico GP16 1 kHz square wave → Sallen-Key low-pass (f<sub>c</sub> = 1.07 kHz) → sine |
| Skin current | Two Howland current pumps drive equal and opposite **1.66 µA** into Fp1/Fp2, independent of skin impedance |
| Front end | LT1920 instrumentation amplifier, G = 10 |
| EEG path | 40 Hz Sallen-Key + inverting band-pass, 0.48–48 Hz, total gain 2,200 V/V → **0.73 µV per ADC step at the electrodes** |
| GSR path | Multiple-feedback band-pass, f<sub>0</sub> = 1.04 kHz, Q = 1.5 |
| ADC interface | Level shifters center both paths at 1.65 V for the Pico 2's 0–3.3 V ADC |

One LT1920 and eight op-amps on ±3.3 V. Full schematic (LTspice):

![LTspice schematic](docs/ltspice-schematic.png)

## Firmware (Raspberry Pi Pico 2 / RP2350, C)

- An **8 kHz timer interrupt** generates the carrier and samples both ADC channels into a ring buffer
- Each block of 32 samples (four carrier periods) averages to one **250 S/s EEG sample**, cancelling the carrier
- Carrier amplitude on ADC1 → skin impedance |Z| → skin conductance level (SCL = 1/|Z|)
- Digital filters give **alpha (8–13 Hz)** and **beta (13–25 Hz)** power per 1 s epoch
- A **120 s resting baseline** sets the mean and SD of the beta/alpha ratio and SCL; the stress index is the average of their z-scores, and the LED turns on while it exceeds 1
- Signal processing (`stress_core.c`) has no hardware calls, so it is **unit-tested on a laptop** with synthetic signals before every flash
- Build targets for real hardware, swapped channels, a **synthetic-subject simulator** (no sensor needed), an ADC diagnostic, and an output test

```bash
cc -O2 firmware/test_stress_host.c firmware/stress_core.c -lm -o test_stress && ./test_stress
# |Z| recovery 5–100 kΩ within 2%, alpha/beta separation, stress flag timing ... ALL PASS
```

Build and flash instructions: [`firmware/README.md`](firmware/README.md). Prebuilt `.uf2` files are in [`firmware/uf2/`](firmware/uf2/).

## Verification

**Simulation (LTspice): met all six design specifications.**

| Specification | Result |
|---|---|
| EEG gain 2,000 V/V ± 10% | 2,067 V/V at 20 Hz |
| EEG passband 0.5–40 Hz | 0.517–42.3 Hz |
| Carrier rejection in EEG path ≥ 80 dB | 82.8 dB |
| GSR band-pass centered on 1 kHz | 1.016 kHz; 60 Hz rejected by a further 28.5 dB |
| Constant skin current | 1.73 µA peak; 0.1% change from 5 to 100 kΩ |
| Skin-impedance accuracy ± 5% | +2.2% to −0.1% from 5 to 100 kΩ |

**Bench (breadboard):** carrier frequency (997 ± 5 Hz), in-amp output, and both ADC bias points matched the design. Firmware threshold logic switched the LED 4.6 s after stress onset on a skin-conductance trace.

**What didn't work yet, and the fixes.** On the breadboard, CMRR measured 57 dB against an 80 dB target, so 60 Hz pickup from unshielded leads swamped the EEG, and the GSR path did not track load changes. A human Stroop-task session therefore did not separate stress from recovery. The planned fixes: a driven-right-leg circuit and shielded leads for CMRR, lock-in (synchronous) demodulation of the carrier, a higher carrier-filter cutoff, overlapping epochs for faster response, and a PCB headband with dry electrodes and isolated battery power.

## Safety and regulatory

- Skin current is AC-coupled at 1.3–1.7 µA peak, far below IEC 60601-1 patient auxiliary current limits (10 µA DC, 100 µA AC)
- As a stress-biofeedback device it would be **FDA Class II under 21 CFR 882.5050** (product code HCC; SEN when labeled for adjunctive treatment of stress and anxiety), requiring 510(k) clearance; the Freespira Breathing System (K233337) is a candidate predicate

Course project for education and research. Not a medical device.

## Repository

```
firmware/     Pico 2 C firmware, host unit test, CMake build, prebuilt .uf2 files
simulation/   LTspice schematics: AC sweep, full transient, EEG transient
docs/         Block diagram, firmware flowchart, schematic, threshold-logic plot
```

The LTspice files use TI's `TLC072.lib` op-amp model, available from ti.com; put it next to the `.asc` files.
