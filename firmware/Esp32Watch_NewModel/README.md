# Esp32Watch_NewModel: the new models on the Waveshare watch

This is [`espwatch_prototype`](../espwatch_prototype/) with the models from `notebooks/falling-DL` and `notebooks/still-moving-DL`. It runs on the same watch (Waveshare ESP32-S3-Touch-AMOLED-2.06) and talks to the same laptop bridge over Wi-Fi. The screen, touch check-in, speaker, mic and the `r` `P` `L` `b` `m` `h` commands all work as before.

## What's new

| | espwatch_prototype | Esp32Watch_NewModel |
|---|---|---|
| Fall model | 2.5 g → forest on 14 features (accel + **gyro**) → wrist turned > 20° → falling motion (dip **and** rotation) | 2.5 g → forest on **8 accel features** → wrist turned > 20°. Falling-motion stage **off** (`FALL_STAGE4`) |
| Activity level | none | **XGBoost + live HMM every 30 s**: sleep / sedentary / light / moderate-vigorous, on the second CPU core |
| Still / moving every 0.5 s | HAR forest | same, unchanged |
| Calibration | none | every sample goes through `to_model_frame()` in `watch_setup.h` (**placeholders until measured**) |
| Gyro | used by the fall model | read and recorded, **not used by any model** |

**Why these choices** (details in `notebooks/falling-DL/`):
- **Accel-only fall forest.** With every person tested once, it catches as many falls as the gyro model (FallAllD 463 vs 464 of 523) with the same false alarms. On WEDA-FALL, another watch, it has 12.5 fewer false alarms per hour (Stage 3).
- **No falling-motion stage.** On the datasets it did almost nothing. Without the gyro, its dip-only version **loses real falls** (−3.8 points on FallAllD, −7.7 on WEDA-FALL). It was added for putting the watch down, so **test that** (below) before deciding.
- **The forest stays.** XGBoost, a 1D CNN and an SVM didn't beat it on both datasets (Stages 4–5).

## Sensor filter fix (falls were hard to trigger)

`espwatch_prototype` set the QMI8658 to `CTRL5 = 0x11`: the low-pass filter on, in its **narrowest** mode (2.66% of the 62.5 Hz output rate, about 1.7 Hz). That smooths a fall's impact spike away, so on the watch falls rarely reached the 2.5 g trigger and looked soft to the forest. The fall model was trained on data filtered at about 25 Hz, and the MPU-6050 prototype used ~21 Hz.

This sketch sets the output rate to ~125 Hz (`CTRL2 = 0x36`, `CTRL3 = 0x76`) and the **widest** filter mode (`CTRL5 = 0x77`, 13.37% of the rate, about 16 Hz). The watch still reads it every 20 ms (50 Hz). The bit meanings are from the QMI8658 datasheet. The boot lines `# reg CTRL2/3/5 ... OK` confirm the chip took them. **Check it worked:** a firm clap or a tap on the table should now show peaks well above 2.5 g in the `peak .. g` lines.

## Speaker volume and the mic test

- **Volume:** `espwatch_prototype` used volume 85, which sets the ES8311's digital volume to **+12.5 dB** (191 = 0 dB, 0.5 dB a step), loud enough to clip. The default is now **70 (−6.5 dB)** and the tones are a bit softer too. Send **`+` / `-`** in the Serial Monitor to change it by 5. It beeps at the new level and remembers it in flash. Keep the fall alert loud enough to hear across a room.
- **The mic is on an ES7210, not the ES8311.** Waveshare's docs list the ES7210 as the board's "Microphone ADC" (two mics, data on GPIO42); the ES8311 only drives the speaker. The first version set up only the ES8311, so `m` said **ALL ZEROS** (2026-12-02). The sketch now finds the ES7210 at 0x40–0x43 and sets it up with Espressif's own sequence (`esp_codec_dev` `es7210.c`: slave, 16 kHz, 16-bit, MIC1 + MIC2, 30 dB). The boot line now reads `# audio: I2S OK, ES8311 speaker (0x18) OK, ES7210 mic (0x40) OK`. Mic gain: `ES7210_MIC_GAIN` (0–14, 3 dB steps, default 10 = 30 dB). **Not yet checked on the watch.**
- **Mic:** no extra library is needed (`ESP_I2S` comes with the esp32 core). Send **`m`** once in silence and once while talking near the watch. It prints which chips answer on I2C, the ES8311's chip id and ADC registers, and for each channel the peak, level and share of zero samples, then a verdict:
  - **no frames:** the ESP32's I2S receive side isn't running (software).
  - **all zeros:** nothing arrives on the data-in pin (GPIO 42). Either the pin is wrong, the codec's ADC isn't sending, or the mic is wired to another chip. An ES7210 at 0x40–0x43 in the I2C scan would mean the mics go through that chip, which needs its own setup.
  - **noise that doesn't change when you talk:** the digital side works and the analog mic path doesn't. That points to the mic input setting or the hardware.
  - **a level that jumps when you talk:** the mic works. If the bridge's recordings are still too quiet, raise `MIC_GAIN` (0–7).
  `i` prints the I2C scan alone.

## Calibration button

**Hold BOOT for 3 s** while no fall alert is showing (or send `c`). The screen and beeps walk you through 6 positions: face up, face down, then each edge down. Hold each one still for about 3 s until it beeps. It works out an offset and gain for each axis (each axis points up and down once, so its readings should be +1 g and -1 g) and **saves them in the watch's flash**, so they're loaded at every boot.
- **The watch talks you through it** (`CAL_VOICE 1`): "Put the watch flat, with the screen facing up", "Stand the watch on its left edge", ..., "Calibration saved". Each instruction plays *before* the 3 s still measurement (the speaker shakes the watch a little), then the beep means it has that position. The phrases are in `make_voice_prompts.py`; change one, run `python firmware/Esp32Watch_NewModel/make_voice_prompts.py` (needs internet once), re-upload. They are stored in flash as `voice_prompts.h` (8 kHz, ~37 s, 574 KB), so no laptop is needed. `CAL_VOICE 0` = beeps only.
- It refuses a position that matches an earlier one, and refuses results that are out of range (offset over 0.3 g, gain outside 0.8–1.25). In both cases the old calibration stays.
- Press BOOT during calibration to cancel. Send `x` to forget the calibration.
- It prints `# CALIBRATION SAVED: offset_g=... gain=..., worst |a| error now ... g`. The error should be a few hundredths of a g at most.
- Fall detection pauses for that minute.
- This covers **calibration only**. The activity model's **axes** still need hours of normal wear analysed on the laptop (Stage 7), set in `watch_setup.h` with `AXES_DONE = true`.

## Files

| File | What it is |
|---|---|
| `Esp32Watch_NewModel.ino` | The sketch |
| `fall_features.h` | The 8 accel features + the 5 still/moving features, in C, matching the Python |
| `fall_model.h`, `fall_model_trees.h` | **Generated** by `notebooks/falling-DL/export_accel_fall_model.py`: the 30-tree forest and its threshold |
| `test_vectors.h` | **Generated** by the same script: 3 FallAllD windows + Python's answers, plus the still/moving vectors |
| `har_model.h` | Still / moving forest, unchanged |
| `sg_xgb.h`, `sg_xgb_model.h`, `sg_xgb_test_vectors.h` | Activity model, copied from `notebooks/still-moving-DL/export/` (Stage 8) |
| `watch_setup.h` | Calibration (offset, gain per axis) and the activity model's axes for **this** watch. Placeholders for now |
| `wifi_config.example.h` | Copy to `wifi_config.h` and fill in (git-ignored) |
| `voice_prompts.h` | **Generated** by `make_voice_prompts.py`: the spoken calibration instructions |

## Setup

Same as `espwatch_prototype`:
1. Copy `wifi_config.example.h` to `wifi_config.h` and fill in your 2.4 GHz hotspot.
2. In the Arduino IDE, install **GFX Library for Arduino** (by moononournation) for the screen. Without it the sketch still runs, just without the screen.
3. Board: **ESP32S3 Dev Module**, esp32 core 3.x, **USB CDC On Boot: Enabled**, **Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)"**. The sketch is about 1.24 MB *without* the screen library (94% of the default 1.25 MB app space; the old sketch was 79%), so with the screen library it won't fit the default. With Huge APP it uses 39%.
4. Upload, then open the Serial Monitor (115200). You should see:
   ```
   # self-test fall fall            features err ..., score ... (python ...)  PASS
   # self-test fall daily activity  ...  PASS
   # self-test fall still           ...  PASS
   # self-test still/moving window 0..2: ...  PASS
   # self-test activity model: worst probability error ..., N ms per 30 s window  PASS
   # self-test: all PASS
   # WARNING: watch_setup.h holds placeholders ...
   ```
   **If any line says FAIL, don't trust the models:** the C maths doesn't match Python on this chip.

Run the laptop bridge exactly as before: `python -m basestation.voice.watch_bridge --host <watch IP>`.

## What the watch prints

- **Every 30 s, a summary laid out like the caregiver dashboard** (`DASHBOARD_PRINT 1`), with the dashboard's names for the levels. The watch has no clock yet, so times are since boot:
  ```
  ==================== SilverGuard (on the watch) ====================
    Watch online | Battery 64% | Up 0:42:30 | Laptop connected
    Right now        Light activity  since 0:40:00 (0 h 02 m)
    Active, since boot   0 h 12 m   (active 0 h 02 m | light 0 h 10 m)
    Sleep, since boot    0 h 00 m   (resting 0 h 30 m)
    Events               1 possible fall(s), last at 0:31:05 (confidence 0.93) | 3 rejected bump(s)
    Fall stages          9 spike(s) > 2.5 g | forest said no: 5 | wrist didn't turn: 3 | alarms: 1
    Activity, last 30 min  |....lll..!...llAAl.....lll                          |
                           z Sleeping  . Resting  l Light activity  A Active  ! Flagged event  (1 char = 30 s)
    Model: Light activity 0.70 (sleeping 0.01, resting 0.20, light 0.70, active 0.09), 12.3 ms on core 0
    Calibration: done on this watch (worst |a| error 0.012 g)
    * Activity axes not set (watch_setup.h, Stage 7): activity levels are a smoke test, not real numbers.
  =====================================================================
  ```
  **Fall stages** shows where the 2.5 g spikes go on this watch: how many the forest turned down (roughly: spikes minus candidates) and how many the wrist-turn check rejected. After a set of test falls it shows which stage is too strict.
  `DASHBOARD_PRINT 0` prints one line instead: `Activity level (last 30 s): Light activity (...)`.
- The 0.5 s line `Activity: Still/Moving | peak .. g | fall check: ...` now prints only when still/moving changes or the 2.5 g trigger fires (`HALF_SECOND_LINES 0`). Set it to 1 to print it every 0.5 s, as before.
- The screen shows the level under the activity card (`Level (30 s): Light`), greyed with a `*` while uncalibrated.
- With `RAW_STREAM 1` (for `record.py`): `# EVENT ACTIVITY,last_sample_index,label,p_sleep,p_sedentary,p_light,p_mvpa,compute_us`, saved in the recording's events file. Fall lines are `# EVENT FALL` / `# EVENT REJECTED,...,min_g_before=..` (the old `max_dps_before` field is gone).
- Every 10 s: `# status: ... activity_windows=.. activity_skipped=.. activity_max_ms=..`. `activity_skipped` should stay 0.

## Switches (top of the sketch)

| Switch | Default | What it does |
|---|---|---|
| `FALL_STAGE4` | 0 | 1 = reject a fall candidate if \|a\| never dipped below 0.85 g in the 1 s before it. Only if putting the watch down keeps alarming |
| `ACTIVITY_MODEL` | 1 | 0 = no 30 s activity model |
| `DASHBOARD_PRINT` | 1 | the dashboard-style summary every 30 s (readable mode only) |
| `HALF_SECOND_LINES` | 0 | 1 = print the still/moving line every 0.5 s |
| `LOCKOUT_CONFIRMED_ONLY` | 0 | 1 = a **rejected** candidate releases the 5 s lockout once its spike has left the window, so a real fall right after a rejected bump can still alarm. Proposed from Stage 3, **not tested yet** |
| `RAW_STREAM`, `HALT_ON_FALL`, `SELF_TEST`, `ENABLE_TOUCH`, `ENABLE_SCREEN` | as before | as before |

## What to test on the watch

0. **The filter fix:** clap or tap the table and check the `peak .. g` lines go well above 2.5 g. Then redo the falls and check the dashboard's **Fall stages** line to see which stage stops them.
1. **Self-test all PASS**, and the time per 30 s window it prints (should be well under a second on the S3).
2. **Sampling stays at 50 Hz:** `dropped` in the status line stays 0, including when a 30 s window is processed.
3. **Falls onto a mattress** (with a spotter, after ethics/supervisor approval): forward, backward, sideways, from sitting. Note which alarm.
4. **The hard non-falls:** sitting down hard, dropping onto a sofa, clapping, hitting a table, **putting the watch down on a table**, taking it off, waving. Record which raise `FALL DETECTED`. If putting it down alarms often, try `FALL_STAGE4 1` and repeat both lists.
5. **Calibrate first** with the button (above). Then the **axes for the activity model:** 3+ hours of normal wear from 3–5 people, analysed with `notebooks/still-moving-DL/stage7_axis_alignment.ipynb` section 6. Put the result in `watch_setup.h` and set `AXES_DONE = true`. Until then, treat the 30 s levels as a smoke test only.

Recording any of these with `RAW_STREAM 1` and `record.py` keeps the raw data (accel **and** gyro) for re-testing on the laptop.

## Not tested yet

Not flashed on the watch yet. What was checked on the laptop (2026-12-01):
- **Compiles** for the ESP32-S3 (esp32 core 3.3.13): 1,244,171 bytes of program, 127 kB of RAM for globals. The screen library was not installed, so the screen code wasn't compiled.
- **Fall forest, C vs Python**, on all 5,370 FallAllD windows that pass the trigger: features within 7.5e-7. Every fall/not-fall decision is the same. The vote fraction differs by one tree (0.033) on windows sitting exactly on a split.
- **The boot self-test, run on the laptop:** all PASS (fall, still/moving, activity).
- **The exported forest in the simulated watch on WEDA-FALL:** 326/350 falls, 110.2 false alarms/h (young) and 63.3 (older), against Stage 3's 325, 109.6 and 63.3. It was retrained with scikit-learn 1.9.1, so it's not bit-identical to the Stage 3 forests. Threshold 0.233, the same as Stage 3.
