# Project 13: EEG + GSR Stress Biofeedback Headband (Pico 2 firmware)

BME 462, Wyatt Flewelling and Mason Hanneman

The firmware runs on a Raspberry Pi Pico 2 (RP2350). It reads one forehead electrode pair (Fp1/Fp2, mastoid reference). That pair carries both the EEG and a 1 kHz constant-current carrier, which is used to measure skin conductance (GSR). Once per second the firmware computes alpha and beta band power and the skin conductance level, and combines them into a stress index. The onboard LED and GP15 turn on while the index is high.

## Files

| File | Purpose |
|---|---|
| `Lab7_StressMonitor.c` | Main program. An 8 kHz timer interrupt drives the 1 kHz carrier on GP16 and samples both ADC channels into a ring buffer. The main loop passes the samples to `stress_core` and prints one CSV line per second over USB. |
| `stress_core.h` / `stress_core.c` | Signal processing, with no hardware calls: carrier demodulation (skin \|Z\| and SCL), alpha (8–13 Hz) and beta (13–25 Hz) band-pass filters, a 120 s resting baseline, and the z-score stress index. |
| `Lab7_ADC_Diag.c` | Bench diagnostic. Prints the mean, min/max, peak-to-peak and 1 kHz amplitude on GP26 and GP27 every 0.5 s, with a pass/fail note, to check the analog front end. |
| `Lab7_LED_Test.c` | Output test. Turns the onboard LED and GP15 on for 2 s and off for 3 s. It does not sense anything. |
| `test_stress_host.c` | Desktop unit test of `stress_core` using synthetic signals. It does not need a Pico. |
| `CMakeLists.txt`, `pico_sdk_import.cmake` | Build files for the Pico SDK. |
| `uf2/` | Prebuilt binaries of every target, built with Pico SDK 2.3.1 for `pico2`. |

## Hardware connections

| Pico 2 pin | Connection |
|---|---|
| GP16 | 1 kHz square-wave carrier out → Sallen-Key low-pass → Howland current pumps → Fp1/Fp2 (1.5 µA) |
| GP26 (ADC0) | EEG: LT1920 (G = 10) → 0.5–40 Hz band-pass (gain −220) → level shifter (centered at 1.65 V) |
| GP27 (ADC1) | GSR: LT1920 (G = 10) → 1 kHz band-pass (gain −0.5) → level shifter (centered at 1.65 V) |
| GP15 | Feedback LED or buzzer (active high) |
| Onboard LED | Mirrors GP15 |

If your board has EEG on GP27 and GSR on GP26, flash `Lab7_StressMonitor_SWAP` instead.

## Build targets

| Target | What it does |
|---|---|
| `Lab7_StressMonitor` | Real hardware: EEG on GP26, GSR on GP27 |
| `Lab7_StressMonitor_SWAP` | Real hardware with the channels swapped: EEG on GP27, GSR on GP26 |
| `Lab7_StressMonitor_SIM` | No sensor needed: a synthetic subject (rest, then stress at 120 s) replaces the ADC |
| `Lab7_ADC_Diag` | Raw ADC and carrier check |
| `Lab7_LED_Test` | Feedback output check |

## Compiling

### Requirements

- Raspberry Pi Pico SDK 2.x. The build was tested with 2.3.1. SDK 2.0 or later is needed for Pico 2 support.
- The Arm GNU toolchain (`arm-none-eabi-gcc`)
- CMake 3.13 or later, and Ninja or Make

The simplest setup is the **Raspberry Pi Pico extension for VS Code**. It installs the SDK, the toolchain, CMake and Ninja under `~/.pico-sdk`.

### Option A: VS Code with the Pico extension

1. Open this folder in VS Code and choose **Import Project** in the Pico extension. Select SDK 2.x and board **pico2**.
2. Choose the target in the CMake status bar, for example `Lab7_StressMonitor`.
3. Click **Compile**. The `.uf2` file is written to `build/`.

### Option B: Command line (macOS, Linux or WSL)

```bash
export PICO_SDK_PATH=~/.pico-sdk/sdk/2.3.1          # or wherever your SDK is installed
# If arm-none-eabi-gcc is not on PATH, also run:
# export PICO_TOOLCHAIN_PATH=~/.pico-sdk/toolchain/<version>

cmake -S . -B build -G Ninja -DPICO_BOARD=pico2     # omit -G Ninja to use Make
cmake --build build                                 # builds all targets
# or a single target:
cmake --build build --target Lab7_StressMonitor
```

Each target produces `build/<target>.uf2`.

### Desktop test (optional, no Pico needed)

```bash
cc -O2 test_stress_host.c stress_core.c -lm -o test_stress && ./test_stress
```

The test checks \|Z\| recovery at 5–100 kΩ, alpha/beta band separation, and that the stress flag turns on within 3 s after the task starts. It should end with `ALL PASS`.

## Uploading to the Pico 2

### Drag and drop (BOOTSEL)

1. Hold the **BOOTSEL** button on the Pico 2 while plugging it into USB.
2. The board mounts as a drive named **RP2350**.
3. Copy the `.uf2` file, for example `build/Lab7_StressMonitor.uf2` or `uf2/Lab7_StressMonitor.uf2`, onto that drive.
4. The Pico reboots and runs the program.

### picotool (alternative)

With the board in BOOTSEL mode:

```bash
picotool load -x build/Lab7_StressMonitor.uf2
```

## Running a session

1. Open the USB serial port at 115200 baud. You can use the VS Code Serial Monitor, PuTTY, `screen /dev/tty.usbmodem* 115200` or the Arduino Serial Monitor.
2. Wait about 2 s after reset for the banner and the CSV header:
   `t_s,SCL_uS,Z_kOhm,alpha_uV2,beta_uV2,beta_alpha,stress_idx,stressed`
3. Sit still with your eyes open for the **120 s baseline**. The stress index reads 0 during this time.
4. When `# Baseline done. Start the Stroop task.` prints, start the Stroop task.
5. The LED and GP15 turn on whenever the stress index is above 1.0. The index is the average z-score of the beta/alpha ratio and the skin conductance, both relative to the baseline.
6. If `# Check electrode contact` appears, \|Z\| is above 300 kΩ. Re-seat or re-gel the electrodes.

To save the output, copy it from the serial monitor or log it to a CSV file.

## Calibration

`K_Z` in `stress_core.h` converts the ADC1 carrier amplitude (V) into skin \|Z\| (Ω). The value 3.47e-6 V/Ω comes from the circuit design. To calibrate it for your board:

1. Put a known resistor (for example 47 kΩ) in place of the electrodes.
2. Flash `Lab7_ADC_Diag` and read `A_1k_V` for GP27.
3. Set `K_Z = A_1k_V / R_test` in `stress_core.h` and in `Lab7_ADC_Diag.c`, then rebuild.
