# SilverGuard recorder (test firmware)

Firmware for **collecting our own recordings** (Obj 4): staged falls, hard non-falls, sensor checks and daily wear.
It is not the product watch: a detected fall never raises an alarm, nobody is called, nothing goes to the cloud.

It reads the sensor **exactly like the real watch** (`firmware/esp32W-models-upgraded` 1.2): same QMI8658 settings,
same 50 Hz timing, same calibration, same fall pipelines (today's + V2) and activity model. The model and sensor
`.h` files here are copies. `tests/test_recorder.py` fails if they drift apart. If you retrain a model, copy the new
headers into both folders.

The laptop side is `evaluation/recorder` (a recorder plus a dashboard). Trials and sessions come from
`evaluation/recorder/protocol.json`.

## One-time setup

1. **Wi-Fi:** copy `wifi_config.example.h` to `wifi_config.h` and enter a **phone hotspot** (2.4 GHz). School Wi-Fi
   usually blocks devices from talking to each other, and the laptop must reach the watch.
2. **Build and flash** (Arduino IDE or arduino-cli): board *ESP32S3 Dev Module*, *USB CDC On Boot: Enabled*,
   *Partition Scheme: Huge APP*. Needs *GFX Library for Arduino*.
   ```
   arduino-cli compile --fqbn "esp32:esp32:esp32s3:CDCOnBoot=cdc,PartitionScheme=huge_app" firmware/silverguard-recorder
   arduino-cli upload  --fqbn "esp32:esp32:esp32s3:CDCOnBoot=cdc,PartitionScheme=huge_app" -p COM8 firmware/silverguard-recorder
   ```
3. **Laptop:** the project's `.venv` already has everything (standard library only).
4. **First boot checks (5 min):**
   - Tap **LEFT wrist**. If **RIGHT** lights up instead, set `TOUCH_FLIP_X 1` and re-flash.
   - The setup screen's checklist must show **OK** for all six lines (below).
   - Volume: send `+` / `-` over USB serial (saved in flash).

## Recording day

**Laptop** (same hotspot as the watch):
```
.venv/Scripts/python.exe -m evaluation.recorder
.venv/Scripts/python.exe -m evaluation.recorder --host 192.168.43.12     (if silverguard.local isn't found)
```
The IP is shown on the watch's setup screen. The dashboard opens at http://localhost:8766/. Files go to
`data/raw/own_recordings/<date>/` and are copied to Google Drive (`My Drive/SilverGuard recordings`) if Drive for
desktop is installed (`--backup DIR` for another folder, `--no-backup` to turn it off). Windows is kept awake while it
runs, but **don't close the laptop lid**.

**Watch: setup screen**

| Item | What to do |
|---|---|
| `- P01 +` | the participant ID (never names). Each participant's progress is kept separately |
| LEFT / RIGHT wrist | the wrist the watch is on (non-dominant, the same for everyone) |
| Checklist | Self-test, Calibrated, Gyro sign, Battery ≥ 30% (or charging), Recorder connected, 50 Hz with no gaps in the last 10 s. **Sessions stay grey until all six are OK** |
| Hold BOOT 3 s | calibration (7 positions, spoken). Do it once per watch, and again if the gyro sign isn't measured |
| Session A / B / C / D | A sensor check · B staged falls · C hard non-falls · D daily wear |

**Watch: one trial (sessions A–C)**

1. The trial screen shows the trial, what to do, and "Repeat 2 of 3". Use `<` / `>` to change trial.
2. Tap **START**. The watch says *"Hold still"*, shows a countdown, ticks 3-2-1, then gives a high **GO** beep (use it
   to line up phone videos).
3. Do the action. For falls, **lie still until it says "Done, you can get up now"**.
4. **KEEP** (top, green) or **REDO** (bottom, red). The middle strip shows the laptop's check: **CHECK OK**,
   **WARNING** (usable, look at it) or **REDO** (unusable, e.g. missing samples or the link dropped).
   REDO never deletes data; the trial is just marked bad.
5. After KEEP the watch moves to the next repeat, then the next unfinished trial.

While a trial runs, the touchscreen is ignored (the mat presses it). **Hold BOOT 1 s to stop a trial.**

**Watch: daily wear (session D)**

Tap what you're doing now (walking, desk, eating, transport, exercise, other) whenever it changes, and **WATCH OFF**
when you take it off. The screen turns off after 20 s; a tap wakes it. If either fall pipeline fires, the watch asks
**"Did you fall?"** (NO / YES). That labels real-life false alarms. To end, tap **STOP** twice.

**Dashboard (laptop):** connection, battery, dropped samples, live |a| plot, the running trial, the progress grid for
the participant on the watch, pipeline events, and the trial table with a **notes** box per trial (saved to
`log.csv`). The buttons do the same as the watch's (START, ABORT, KEEP, REDO, < >).

## Files

```
data/raw/own_recordings/<date>/
  session_<time>.log                    everything the watch sent: the source of truth
  trials/p01_B_fall_forward_r2_t0037.csv          one trial (same format as record.py: g, deg/s)
  trials/p01_B_fall_forward_r2_t0037_events.csv   the watch's model lines in that trial
  daily/p01_daily_<time>.csv (+ _markers.csv)     daily wear, with tags, fall questions, pipeline events
  log.csv                               one row per trial: check, reasons, today / V2 verdicts, outcome, KEEP/REDO, notes
```
If the recorder crashed or the splitting changes, rebuild the trials from the raw log:
`.venv/Scripts/python.exe -m evaluation.recorder.split data/raw/own_recordings/<date>/session_<time>.log`

## How it works (for whoever changes it)

- **Markers.** The watch writes `# TRIAL START tid=.. go_at=.. stop_at=.. at=..`, `# TRIAL GO`, `# TRIAL STOP`,
  `# TRIAL KEEP|REDO|ABORT`, `# DAILY START|STOP`, `# TAG activity=..`, `# LABEL fall_question ..` and
  `# STATE ..` into the stream. `at=` is the `sample_index` of the next sample, so trial windows are exact.
- **Nothing blocks the 50 Hz loop.**
  - Output goes into a RAM ring (up to 96 KB, about 40 s) that a network task on core 0 sends. Short Wi-Fi dropouts
    lose nothing; if the ring overflows, the next connection starts clean and the gap shows in `sample_index`.
  - Sound cues play from their own task on core 0.
  - The screen is drawn one piece per sample (a full-screen fill would cost 2 samples).
- **Laptop → watch:** `!hello` (on connect), `!qc <tid> ok|warn|bad <text>`, `!start`, `!abort`, `!keep`, `!redo`,
  `!next`, `!prev`. USB serial still takes `h` (header), `c` (calibrate, setup screen only), `+` / `-`, `b` (beep).
- **Protocol.** Change `evaluation/recorder/protocol.json`, then run
  `.venv/Scripts/python.exe -m evaluation.recorder.make_firmware_files` (writes `protocol.h` and the spoken cues in
  `trial_prompts.h`; `--no-voice` to skip the cues), then re-flash. The watch prints its protocol hash, and the
  dashboard warns if it doesn't match the laptop's.

## Not tested on the watch yet

Built 2026-12-08: compiles (2,177,731 bytes, 69%; no warnings). The laptop side passes `tests/test_recorder.py` and
a run against a fake watch over TCP. Still to check on the real watch:
- touch x direction (`TOUCH_FLIP_X`)
- the link buffer size printed at boot (`# link buffer: .. KB`)
- `dropped` stays 0 while screens change and cues play
- cue volume
