# latest-ui: the new watch screens (2.1)

[`esp32W-models-upgraded`](../esp32W-models-upgraded/) 1.2 with a new touch UI. The fall pipelines, activity model,
cloud stream and voice check-in are unchanged. Design canvas with every screen:
https://claude.ai/artifact/MVrkEBQ6zgyJ8tUGjqxL4A

- **Look:** black background, white text, mint `#D4F4DC` buttons (black text on them), soft red for help actions.
  Roboto text (anti-aliased, 4 bits per pixel), made by `make_fonts.py` into `ui_fonts.h`, drawn by `ui_text.h`.
- **Pages:** Quick Help (swipe right) / Home (clock) / Settings (swipe left), with page dots on each (tap a grey one).
  Quick Help = Send help alert. Settings = Wi-Fi, Display, Sound, Language, Emergency contacts, About.
- **Languages:** English, Mandarin Chinese, Malay, Tamil (Settings > Language, saved). The screens switch, and the
  voice check-in asks and listens in that language only (`?lang=` on `/prompt` and `/checkin`), which is shorter
  than English then Mandarin. Words: `ui_strings.py` (Chinese, Malay and Tamil written by Claude: have a native
  speaker check them). Tamil letters are shaped with HarfBuzz and stored as one picture per written unit.
- **Fall:** Fall detected / Are you okay? (I'm OK, Call for help) -> Listening -> Processing -> You're OK or Help requested.
- **Wi-Fi, like a phone:** no `wifi_config.h` any more. The watch remembers up to 5 networks it has joined (flash,
  most recent first) and joins the strongest one in range at boot and whenever it is not connected (every 20 s).
  None saved: it stays off Wi-Fi (fall detection still runs; alerts need Wi-Fi). Settings > Wi-Fi > Choose Wi-Fi
  lists the 5 strongest networks: a saved one joins at once; an open one joins at once; any other starts a hotspot
  `SilverGuard-XXXX` (random password) shown as a QR code, and the phone gets a sign-in page asking for the password
  (or open 192.168.4.1). A network is saved only if joining works. "Forget this network" removes the current one.
- **Screen quirk:** the CO5300 only takes drawing windows with an even start column and even width/height. Text and
  shapes go through `uiTextBox` / `uiShape` in `ui_text.h`, which keep to this (odd sizes drew slanted text and stray lines).

Regenerate the fonts and the word table: `python make_fonts.py` → `ui_fonts.h` + `ui_lang.h` (Pillow, uharfbuzz,
freetype-py; matplotlib for the DejaVu icon glyphs; Roboto in `fonts/`, Apache 2.0; Noto Sans SC / Tamil, OFL,
downloaded into `fonts/` on the first run and not in git). It warns about any translation too wide for its space.

Everything below is the README of `esp32W-models-upgraded`, which this sketch is built on.

---

# esp32W-models-upgraded: the upgraded fall pipeline, in shadow mode

This is [`Esp32Watch_NewModel`](../Esp32Watch_NewModel/) 0.9 with **the upgraded fall pipeline ("P4 + score")
running alongside today's**. Everything else (screen, touch check-in, speaker, mic, calibration, activity model,
cloud streaming, laptop bridge) works as before. Firmware version: `esp32W-models-upgraded 1.2`.

## Voice check-in on the cloud (1.2, 2026-12-07)

After a fall the watch now runs the voice check-in **itself**, with the Cloud Run voice server
(`silverguard-voice`, [`wifi_server.py`](../../Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py)). No laptop needed.

```
fall → alert tone + I'M OK / NEED HELP screen
     → GET  /prompt/question  → plays "Are you okay?" (EN + ZH)
     → POST /checkin          → streams 7 s of mic while recording → Whisper + Claude on the server
     → plays the reply; "retry" → asks once more
     → ok: back to monitoring   help / no reply: the server has sent the Telegram alert ("ALERT SENT!")
```

- **Buttons work throughout.** I'M OK (top half or BOOT) stops the audio and resumes; if it's tapped while recording,
  the upload is cut off and the server drops that check-in (no alert). NEED HELP alerts at once.
- **NEED HELP, the 30 s countdown and a failed check-in now alert through `POST /alert`** (reason `help_button`,
  `no_answer` or `checkin_failed`). Before, without the laptop, they only printed a line and nobody was told. If
  `/alert` fails, the screen says "Alert NOT sent - retrying" and it tries again every 15 s.
- **Cold start:** the first request after a quiet spell waits up to 45 s (the server takes ~30 s to wake). The
  screen shows "Connecting...", "Listening... speak now", "Thinking...". If the server can't be reached, the old
  on-watch countdown takes over (a full 30 s from then).
- **The laptop bridge only watches.** The watch prints `# voice: cloud ...` (at boot, on connect and before every
  fall line); `watch_bridge.py` then shows the fall but doesn't run its own check-in, and during a fall alert the
  watch refuses the laptop's play / record requests anyway. The bridge's manual mode (`--manual`) still works.
- **Setup:** `VOICE_HOST` in `stream_config.h` (host only, e.g. `silverguard-voice-....a.run.app`). Without it the
  watch behaves like 1.1. Needs the voice server from 2026-12-07 (with `/alert`).
- **Serial lines:** `# voice: cloud check-in with ... (free heap .., largest block ..)`, `# voice: question played`,
  `# voice: listening 7 s (attempt 1)`, `# voice: server -> reply=ok next=done (x s after the recording)`,
  `# voice: /alert help_button -> sent`.
- **Not yet:** the voice server has no device key (anyone with the URL can call `/checkin` and `/alert`; `/alert`
  is limited to one per device per 30 s); the server isn't verified (`setInsecure`, as the ingest stream).

## What runs

```
                       ┌─► today's pipeline (UNCHANGED, raises every alarm):
                       │     forest (8 accel features) → wrist turned > 20° at +2.5 s → ALARM + check-in
QMI8658, 50 Hz ── |a| > 2.5 g ┤
                       │
                       └─► V2 shadow (prints only):
                             XGBoost stage 2 (8 accel features, axes clipped to ±4 g)
                             → +3.0 s: XGBoost confirmation on [stage 2 score, wrist turn, stillness after,
                               impact momentum, downward speed + drop height (gyro-tracked "up"), rotation after]
                             → "[V2 shadow] FALL / not a fall | today's pipeline: ..."
```

| | Today's pipeline | V2 (shadow) |
|---|---|---|
| Stage 2 | 30-tree random forest (FallAllD only) | XGBoost, 200 trees depth 4 (FallAllD + WEDA-FALL, 38 people) |
| After the spike | fixed rule: wrist turned > 20° (+2.5 s) | XGBoost, 100 trees depth 3, on the stage 2 score + turn + physics (+3.0 s) |
| Gyro | read, not used | tracks "up" for the descent features, and rotation after the spike |
| Cross-validated (31 people) | 620/690 falls, 43.5 false alarms/h | **646/690 falls, 41.8 /h** |
| Confirmed on new people? | yes (the earlier studies) | **no**: hence shadow mode |

Sources: `notebooks/fall/fall physics features/` (04_stacking_cv.ipynb picked the design). The models were trained on all
38 people by `notebooks/fall/fall physics features/export_upgraded_models.py`, which also compiles `fall_v2.h` on the laptop
(zig cc) and checks it against Python on 1,641 candidates (no decision differs).

## Why shadow mode

V2 caught 26 more falls in cross-validation, but cross-validation was optimistic before (the physics stage lost 2.2
points of falls on the test people, not the 1.0 it promised). A safety device shouldn't switch on an unconfirmed
model. In shadow mode **today's pipeline still decides every alarm**, and V2 prints what it would have done, so our
own recordings (Phase A: staged falls onto a mattress, table hits, normal wear) compare the two with no risk.

One small change to today's pipeline: when both are looking at the same spike, today's alarm waits **up to 0.5 s**
for V2's verdict (the check-in stops sampling, so V2 would otherwise never see its last half second). Today's
decision never changes, and if the data breaks the alarm goes ahead at once.

## Gyro sign: run the calibration once

The descent features need the gyro's rotation sign on this watch (+1 or −1; the two datasets used opposite ones).
**Hold BOOT 3 s** to run the calibration. It now has a **7th step (face up again)**: the watch follows "up" with the
gyro through each turn between positions and keeps the sign that lands on the measured position. 180-degree flips
can't tell (both ways end in the same place), so it needs 2 clear 90-degree turns that agree. The sign is saved in
flash with the calibration (`gsign`). Until it's measured, V2 runs without the two descent features (the trees take
their "missing" branch) and the boot log says `V2 gyro sign: NOT MEASURED`.

## What to look for in the serial log

| Line | Meaning |
|---|---|
| `# self-test V2 fall pipeline: ... PASS` | the watch's maths matches Python (at boot) |
| `# V2 gyro sign: +1 (measured at calibration)` | the descent features are on |
| `[V2 shadow] candidate: stage 2 score 0.71` | V2 stage 2 fired; it decides 3.0 s after the spike |
| `[V2 shadow] FALL (confirmation 0.412) \| today's pipeline: FALL` | both agree |
| `[V2 shadow] FALL ... \| today's pipeline: not a fall` | a fall today's pipeline missed (e.g. a "quiet" fall), **or** a V2 false alarm |
| `# status_v2: candidates=.. falls=.. not_falls=..` | every minute, with today's falls count |
| `# V2 EVENT FALL\|NOT,...` (RAW_STREAM 1) | machine-readable, all inputs, for analysing recordings |

To switch V2 off: `#define FALL_V2_SHADOW 0`. To re-export after retraining: run the script above with this folder as
its argument; it rewrites `fall_v2_model.h` and `fall_v2_test_vectors.h`.

## Files added to Esp32Watch_NewModel

| File | What |
|---|---|
| `fall_v2.h` | hand-written, plain C: tree walker (with XGBoost's missing-value branch), physics features, gyro tracking of "up", gyro sign vote |
| `fall_v2_model.h` | generated: both XGBoost models as flat tables, thresholds |
| `fall_v2_test_vectors.h` | generated: 6 real candidates + 8 stage 2 windows with Python's answers; `fv2_self_test()` |

---

# (Below: the Esp32Watch_NewModel README this sketch is based on)

# Esp32Watch_NewModel: the new models on the Waveshare watch

This is [`espwatch_prototype`](../espwatch_prototype/) with the models from `notebooks/fall/falling-DL` and `notebooks/adl/still-moving-DL`. It runs on the same watch (Waveshare ESP32-S3-Touch-AMOLED-2.06) and talks to the same laptop bridge over Wi-Fi. The screen, touch check-in, speaker, mic and the `r` `P` `L` `b` `m` `h` commands all work as before.

## What's new

| | espwatch_prototype | Esp32Watch_NewModel |
|---|---|---|
| Fall model | 2.5 g → forest on 14 features (accel + **gyro**) → wrist turned > 20° → falling motion (dip **and** rotation) | 2.5 g → forest on **8 accel features** → wrist turned > 20°. Falling-motion stage **off** (`FALL_STAGE4`) |
| Activity level | none | **XGBoost + live HMM every 30 s**: sleep / sedentary / light / moderate-vigorous, on the second CPU core |
| Still / moving every 0.5 s | HAR forest | same, unchanged |
| Calibration | none | every sample goes through `to_model_frame()` in `watch_setup.h` (**placeholders until measured**) |
| Gyro | used by the fall model | read and recorded, **not used by any model** |

**Why these choices** (details in `notebooks/fall/falling-DL/`):
- **Accel-only fall forest.** With every person tested once, it catches as many falls as the gyro model (FallAllD 463 vs 464 of 523) with the same false alarms. On WEDA-FALL, another watch, it has 12.5 fewer false alarms per hour (Stage 3).
- **No falling-motion stage.** On the datasets it did almost nothing. Without the gyro, its dip-only version **loses real falls** (−3.8 points on FallAllD, −7.7 on WEDA-FALL). It was added for putting the watch down, so **test that** (below) before deciding.
- **The forest stays.** XGBoost, a 1D CNN and an SVM didn't beat it on both datasets (Stages 4–5).

## Cloud streaming (0.9, 2026-12-04)

Whenever Wi-Fi is up, the watch now sends its data **straight to the cloud by itself**, with or without the laptop bridge:

```
watch ──HTTPS POST + device key──► Cloud Run "silverguard-ingest" ──► Firestore ──► caregiver dashboard
```

- **What is sent** (each is one small POST):
  - the **30 s activity level** (`sleep` / `sedentary` / `light` / `mvpa`, from the XGBoost + HMM model) whenever it **changes**, plus `trusted` (watch calibrated and axes set). It is the level the screen shows, so sleep counts as `sedentary` while `SHOW_SLEEP` is 0. **Since 1.1 (2026-12-07); still/moving is no longer sent** (it stays on the watch screen);
  - every **confirmed fall** at once, with score, peak g and wrist turn;
  - a **heartbeat** every 60 s with the current level and `trusted`, so the dashboard can tell "resting for an hour" from "watch off".
- **Offline:** messages wait in a queue (32) and go out in order when Wi-Fi is back. Failed sends retry after 1, 2, 4 ... up to 30 s. A wrong key (HTTP 401) or bad data (422) is dropped with a message, because retrying won't help.
- **Doesn't slow the watch:** the HTTPS work runs in its own task on **core 0**; sampling and the fall pipeline stay on core 1 and only drop messages into the queue.
- **Same Wi-Fi as the laptop link** (latest-ui: the saved network joined on the watch). The laptop bridge, voice check-in and I'M OK work exactly as before, at the same time.
- The code is `silverguard_stream.h`. Since 1.1 this copy **differs** from the ones in `streaming/firmware/` and `Esp32Watch_NewModel/`: it has `onLevel()` instead of `onHar()`. The hook lines in the sketch are marked `CLOUD:`.
- **Needs the ingest server from 2026-12-07** (`streaming/server/main.py` accepts the four levels and `trusted`; it still accepts still/moving from older firmware). An older server refuses the levels with 422 and the watch drops them, so deploy the server first.
- **Not sent yet:** check-ins, battery.

**Setup:** copy `stream_config.example.h` to `stream_config.h` (git-ignored) and fill in `STREAM_URL` (ends in `/ingest`) and `STREAM_DEVICE_KEY`. Without that file the sketch still builds, and boot says `# cloud: OFF`. `CLOUD_STREAM 0` turns it off on purpose.

**What it prints:** boot `# cloud: streaming to https://.../ingest as watch-01 ...`; every 10 s `# cloud: posted=.. failed=.. dropped=.. waiting=.. wifi=up`; on USB only, `# stream: ...` lines (Wi-Fi up/down, each change queued, send failures). **Check it worked:** `posted` goes up about once a minute with the watch still, a `# stream: activity level -> ...` line appears when the 30 s level changes, and the dashboard's Right now card follows the watch.

**Security:** anyone can POST to the ingest URL, so the device key is what stops fake data. The current key appeared in a screenshot: run `streaming/server/deploy.ps1 -Project silverguard-3cde2 -NewKey`, then paste the new key into `stream_config.h` and re-upload. The connection is encrypted, but the server's certificate isn't checked yet (`STREAM_ROOT_CA` in the config turns that on).

## Home screen and I'M OK (0.8, 2026-12-04)

**Home screen:** a big clock (HH:MM) and date, a battery icon with % (cyan with `+` while charging, yellow at 35% or less, red at 15% or less), a link dot (green **Connected** = the laptop bridge is connected, so the voice check-in works; yellow **Wi-Fi only**; grey **Offline**), and the Still / Moving card with the 30 s level. Each part is redrawn only when it changes, one part per loop pass, right after a sample, so the 50 Hz sampling isn't held up. The old "Peak Accel" line is gone from the screen (the Serial lines still have it).

**Time:** from Wi-Fi (NTP, `TIME_ZONE` = `SGT-8`, Singapore / Malaysia). Each time it syncs, it's written to the watch's PCF85063 clock chip, so after a reboot without Wi-Fi the clock still shows the right time. Before the first sync it shows `--:--` and "Waiting for Wi-Fi time". Boot prints `# clock: ...`.

**I'M OK stops the voice check-in.** Before, tapping I'M OK (or BOOT) only ended the alarm on the watch: the laptop kept talking and could still send the Telegram alert. Now:
- After the tap, the watch answers the laptop's next play (`P`) or record (`L`) request with the byte **0x18** instead of `K` / `M`, and doesn't play or record. The bridge (`basestation/voice/esp32_audio.py`) raises `CheckInCancelled` and stops with **no alert** (outcome `no_alert_watch_ok`).
- The tap is also caught **while** the watch is talking or recording (checked every ~0.1 s), not only between requests.
- Before sending any alert, the bridge asks **`Q`**: the watch answers 0x18 (they tapped I'M OK) or 0x06 (no). This covers a tap while Whisper / Claude were working.
- The bridge's `r` at the end of the check-in clears it; so does the next fall.
- The screen shows a green "OK, glad you're fine" card for 4 s with a soft two-note chime.
- A tap **after** the Telegram alert has gone out doesn't take it back; the log says so.
- Control bytes, not letters, so a printed text line can never look like a cancel.
- The I'M OK half of the alert screen now says "Tap here if you're OK (stops the voice check-in)".

Needs the updated bridge (same commit). An older bridge ignores 0x18 and works as before; an older watch never sends it, and `Q` just times out (0.6 s) before the alert.

**The screen was never compiled in before (fixed 2026-12-04).** The sketch included the library as `#if ENABLE_SCREEN && __has_include(<Arduino_GFX_Library.h>)`. The Arduino tools only add a library to the build when they see its `#include`, and `__has_include` is false until it's added, so the screen code was always left out, even with the library installed (boot line `# note: install 'GFX Library for Arduino'...`, and a black screen). It's a plain `#include` now: without the library, the build stops with an error instead of quietly dropping the screen. The first build with it takes several minutes (the library has ~100 files). With the screen, the sketch is 1,926,987 bytes (61% of Huge APP).

**Checked on the laptop (2026-12-04):** compiles for the ESP32-S3 (esp32 core 3.3.13, GFX Library for Arduino 1.7.0, Huge APP): 1,861,987 bytes (59%). The bridge side has unit tests (`tests/test_watch_ok_cancel.py`). **Not yet run on the watch.** To check: the clock appears after Wi-Fi connects and survives a reboot with Wi-Fi off; the battery % matches `batt=` in the status line and turns cyan on USB; tap I'M OK while the watch is saying "Are you okay?" and while it's listening: it should go quiet at once, the bridge should print `I'M OK tapped on the watch → check-in stopped, no alert`, and no Telegram message should arrive; and `dropped` in the status line stays 0 while the clock changes minute.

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
| `fall_model.h`, `fall_model_trees.h` | **Generated** by `notebooks/fall/falling-DL/export_accel_fall_model.py`: the 30-tree forest and its threshold |
| `test_vectors.h` | **Generated** by the same script: 3 FallAllD windows + Python's answers, plus the still/moving vectors |
| `har_model.h` | Still / moving forest, unchanged |
| `sg_xgb.h`, `sg_xgb_model.h`, `sg_xgb_test_vectors.h` | Activity model, copied from `notebooks/adl/still-moving-DL/export/` (Stage 8) |
| `watch_setup.h` | Calibration (offset, gain per axis) and the activity model's axes for **this** watch. Placeholders for now |
| `silverguard_stream.h` | Cloud streaming (copy of `streaming/firmware/watch_streaming/silverguard_stream.h`; keep the copies identical) |
| `stream_config.example.h` | Copy to `stream_config.h` and put in the ingest URL + device key (git-ignored) |
| `voice_prompts.h` | **Generated** by `make_voice_prompts.py`: the spoken calibration instructions |

## Setup

Same as `espwatch_prototype`:
1. latest-ui: no `wifi_config.h`; set up Wi-Fi on the watch (Settings > Wi-Fi). For cloud streaming, copy `stream_config.example.h` to `stream_config.h` (see Cloud streaming above).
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
5. **Calibrate first** with the button (above). Then the **axes for the activity model:** 3+ hours of normal wear from 3–5 people, analysed with `notebooks/adl/still-moving-DL/stage7_axis_alignment.ipynb` section 6. Put the result in `watch_setup.h` and set `AXES_DONE = true`. Until then, treat the 30 s levels as a smoke test only.

Recording any of these with `RAW_STREAM 1` and `record.py` keeps the raw data (accel **and** gyro) for re-testing on the laptop.

## Not tested yet

Not flashed on the watch yet. What was checked on the laptop (2026-12-01):
- **Compiles** for the ESP32-S3 (esp32 core 3.3.13): 1,244,171 bytes of program, 127 kB of RAM for globals. The screen library was not installed, so the screen code wasn't compiled.
- **Fall forest, C vs Python**, on all 5,370 FallAllD windows that pass the trigger: features within 7.5e-7. Every fall/not-fall decision is the same. The vote fraction differs by one tree (0.033) on windows sitting exactly on a split.
- **The boot self-test, run on the laptop:** all PASS (fall, still/moving, activity).
- **The exported forest in the simulated watch on WEDA-FALL:** 326/350 falls, 110.2 false alarms/h (young) and 63.3 (older), against Stage 3's 325, 109.6 and 63.3. It was retrained with scikit-learn 1.9.1, so it's not bit-identical to the Stage 3 forests. Threshold 0.233, the same as Stage 3.
