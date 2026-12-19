# SilverGuard Progress Log

The running record of **what exists in the project, block by block**, and **every change** made to it.
**Update this file whenever any file changes:** add an entry to the Change log (Part C, newest first) and update the status of the block you touched in Part B.

- `context.md` = design and decisions (the *why*).
- `progress.md` = what has actually been built, file by file, and when it changed (the *what*).

Last full review: **2026-11-17** (last change: 2026-12-17)

---

## Part A. Overview by block

| # | Block | Owner | Status | Main location |
|---|---|---|---|---|
| 1 | Watch firmware: logger + on-device models (v0.4) | Obj 2 | Done, works on the prototype | `firmware/silverguard_logger/` |
| 2 | Watch firmware: early activity test sketches | Obj 2 | Done, superseded by block 1 | `firmware/tests/` |
| 3 | Watch hardware: speaker + vibration motor sketch | Obj 1 (groupmate) | Experimental | `Melv-Codes/` |
| 4 | Fall model: datasets, training, export to C | Obj 2 | Done (v0.4) | `notebooks/fall/fall model/` |
| 5 | Still/moving model: UCI-HAR, Capture-24, HAR70+ | Obj 2 | Done; simple threshold kept | `notebooks/adl/Model based of UCI DataSet/` |
| 6 | Still/moving model: stronger-feature experiments | Obj 2 | Done; failed the pre-set test | `notebooks/adl/Developing stronger movement classifier/` |
| 7 | Voice check-in pipeline (ears, brain, mouth) | Obj 3 (built for testing) | Done on a laptop | `basestation/voice/` |
| 8 | Watch ↔ laptop USB bridge (watch speaker + mic → Telegram) | Obj 2/3 | Done, main program; local test dashboard added 2026-12-02 | `basestation/voice/watch_bridge.py`, `basestation/bridge_dashboard/` |
| 9 | Cloud sync (Firestore / Firebase) | Obj 2 | Supabase no longer used; the Supabase code here is legacy, to port to Firestore | `basestation/sync/` |
| 10 | Telegram caregiver alerts | Obj 3 | Done, bot set up in `.env` | `basestation/alerts/` |
| 11 | Caregiver dashboard (web page from `dingleprototype2.html`; Streamlit kept for local use) | Obj 2 | **Live on Cloud Run since 2026-12-11 as `web.py` + `web/index.html`, reads Firestore, no password** | `basestation/dashboard/` |
| 12 | Configuration, secrets, environment | All | Done | `basestation/config.yaml`, `.env.example`, `.streamlit/`, `requirements.txt` |
| 13 | Tests | Obj 2/4 | 201 tests passing (as of 2026-12-15; run `pytest` from the project root with the `.venv` python) | `tests/` |
| 14 | Evaluation (Obj 4) | Obj 4 | **Recording tools built 2026-12-08** (block 26); **P01–P03 recorded 2026-12-14** (sessions A–C); analysis not started | `evaluation/` |
| 15 | Placeholders: detection, ingest, rules | n/a | Empty folders | `basestation/detection/`, `ingest/`, `rules/` |
| 16 | Data folders | n/a | Empty in git (data is git-ignored) | `data/` |
| 17 | Documentation | Obj 2 | Done | `context.md`, `docs/`, READMEs, `progress.md` |
| 18 | Live streaming: watch → Cloud Run → Firestore | Obj 2 | **Live on Google Cloud** (project `silverguard-3cde2`), tested end-to-end from a PC; **ported into the Waveshare watch firmware 2026-12-04 (0.9), not yet run on it** | `streaming/`, `firmware/Esp32Watch_NewModel/` |
| 21 | Watch firmware with the new models (Waveshare watch) | Obj 2 | **0.9 on the watch (2026-12-05): streams to Cloud Run → Firestore, confirmed** (200s in the ingest log, `devices/watch-01` live). Self-test all PASS, Wi-Fi OK, mic works | `firmware/Esp32Watch_NewModel/` |
| 19 | Activity model v2: Capture-24 forest / CNN / XGBoost + HMM, cross-validation, GOTOV + HAR70+ tests, axis alignment, C export | Obj 2 | **Done on datasets; exported to C; not yet on the watch** | `notebooks/adl/still-moving-DL/` |
| 20 | Fall detector v2: the watch's fall pipeline re-tested by person (Whats-Next 4a), then better models | Obj 2 | **Started 2026-11-27**: Stage 1 done (leave-one-person-out: 91.6% recall, 102 false alarms/h); Stage 2 done (accel only: +5% false alarms, same recall); Stage 3 done (whole pipeline: 88.7% falls, 38.7 false alarms/h; accel only without stage 4 as good); Stages 4–5: XGBoost, CNN, SVM don't beat the forest | `notebooks/fall/falling-DL/` |
| 22 | Gyro study: does the gyro help the fall model? | Obj 2 | **Done 2026-12-06.** Gyro alone worse (2.7× false alarms); accel + gyro ~10% fewer false alarms after stage 3, FallAllD only → **stay accel-only** | `notebooks/fall/testing for gyro/` |
| 23 | Fall physics features (descent, impact, stillness) | Obj 2 | **Done 2026-12-06.** Confirmation stage: −38% false alarms on the 7 test people but −2.2 points falls → **fails the pre-set rule, not on the watch**; test people used up | `notebooks/fall/fall physics features/` |
| 24 | Grid search of the stage 2 model (XGBoost, GPU) | Obj 2 | **Done 2026-12-06.** 96 settings; best −8% on windows, no gain in the pipeline → **no setting adopted** | `notebooks/fall/fall gridsearch/` |
| 25 | Watch firmware with the upgraded fall pipeline (V2: XGBoost + XGBoost) | Obj 2 | Built 2026-12-06 in shadow mode; carried into `latest-ui` (flashed). **2026-12-11: V2 raises the alarms in `latest-ui` (`FALL_ALARM_V2 1`), forest + 20° pipeline in shadow.** **2026-12-17: C3 (Neon Swarm two-tier, +5/+8 s) raises the alarms (`FALL_ALARM_C3 1`), V2 + forest in shadow; flashed, self-tests PASS.** Gyro sign measured at calibration | `firmware/esp32W-models-upgraded/`, `firmware/latest-ui/` |
| 26 | Recording tools: test firmware + laptop recorder for our own recordings | Obj 4 | **Built 2026-12-08; flashed to the watch 2026-12-14 (lite protocol).** Guided trials (sessions A–D from `protocol.json`), pre-flight checks, KEEP/REDO, daily-wear tags + "did you fall?"; laptop cuts trials, checks them on the spot, dashboard, Drive backup. Firmware compiles; 30 tests pass | `firmware/silverguard-recorder/`, `evaluation/recorder/` |

---

## Part B. Every block in detail

### Block 1. Watch firmware: logger + on-device models (v0.4)
**Folder:** `firmware/silverguard_logger/` · **Hardware:** ESP32-C3 + MPU-6050 at 50 Hz (SDA GPIO 3, SCL GPIO 4, address 0x68)

| File | What it does |
|---|---|
| `silverguard_logger.ino` (478 lines) | The main sketch. Reads the MPU-6050 at 50 Hz (±16 g = 2048 LSB/g, ±2000 dps = 16.4 LSB/dps). Every 0.5 s it runs the still/moving forest and the fall pipeline. |
| `fall_features.h` | Window features written in C to match the Python training code exactly: 14 fall features (accel/gyro magnitude mean, std, min, max, range, jerk, energy, tail std) and 5 HAR features. Uses population std, like numpy. |
| `fall_model.h` | Generated. Fall trigger 2.5 g, forest threshold 0.266667 (fraction of trees voting fall), 125-sample (2.5 s) window, 14 features. |
| `fall_model_trees.h` (11,897 lines) | Generated. The 30-tree fall random forest as C code. |
| `har_model.h` | Generated with emlearn. Still/moving forest on 5 magnitude features. |
| `test_vectors.h` | Generated. 3 real FallAllD windows ("fall", "daily activity", "still") plus the answers Python expects, for the boot self-test. |
| `record.py` | Laptop script. Records one labelled trial over USB (`python record.py COM5 fall_forward_01 --seconds 20`). Saves raw CSV and an `_events.csv` file, and prints sample count, real sample rate, gaps, peak \|a\|, peak \|gyro\| and the number of fall events. |
| `README.md` | Wiring, Arduino IDE settings, boot checks, how to read the output, how to record, limits for the report. |

**Sketch sections, in order:**
1. **Switches:** `RAW_STREAM` (0 = readable demo lines, 1 = raw CSV for `record.py`), `HALT_ON_FALL` (1 = stop and repeat the alert until `r` is typed), `SELF_TEST` (1 = check C maths against Python at boot).
2. **Settings:** pins, sample rate, confirmation thresholds.
3. **MPU-6050 registers:** written, then read back and checked (5 `# reg ... OK` lines at boot).
4. **I2C helpers:** `writeReg`, `checkReg`, `readSample`.
5. **`printHeader`:** `#` header lines that `record.py` saves at the top of each file.
6. **`calibrateGyro`:** keep still for about 2 s at boot; the reading is taken as gyro bias. Prints a WARNING if the watch moved.
7. **`selfTest`:** runs `test_vectors.h` through the C code and prints PASS/FAIL per window.
8. **`runModels`** (every 0.5 s): HAR forest on the last 2.56 s; fall check on the last 2.5 s.
9. **`angleDeg` + `confirmPending`:** stage 3 and 3b confirmation, 2.5 s after the spike.
10. **`setup` / `loop`:** 50 Hz sampling, `# status:` line every 10 s (shows `falls=` and `max_model_us=`).

**The 4-stage fall pipeline on the watch:**
1. **Spike:** peak \|a\| > 2.5 g in the last 2.5 s. Otherwise the forest does not run (`fall check: -`).
2. **Forest:** 30-tree random forest score ≥ 0.27.
3. **Wrist turned:** gravity direction 1.5–0.5 s before the spike vs 1.0–2.5 s after it must differ by more than `CONFIRM_MIN_TURN_DEG` = 20°. This rejects table hits and claps.
4. **Falling motion (3b):** the candidate is rejected if, in the 1 s before the spike, \|a\| stayed above 0.85 g **and** rotation stayed below 150 dps. This rejects putting the watch down.
- After a candidate, new candidates are ignored for 5 s. If the data stream breaks during confirmation, it alarms anyway.
- Output: `ALERT ... FALL DETECTEDDD!!!` (demo mode) or `# EVENT FALL,...` / `# EVENT REJECTED,...` (recording mode).

**Results:** works on the prototype; table hits and put-downs no longer trigger it. FallAllD held-out: 94% of fall windows, all 73 fall recordings, about 86 false alarms/h. Stage 3 on WEDA-FALL: table hits 54→28, older adults' false alarms 49→26, alarmed falls 342→338. Stage 3b loses 1 of 809 alarmed falls.
**Open:** put-down thresholds (0.85 g, 150 dps) are guesses and must be tuned on our own recordings.

---

### Block 2. Watch firmware: early activity test sketches
**Folder:** `firmware/tests/` · superseded by Block 1, kept for reference.

| File | What it does |
|---|---|
| `silverguard_activity.ino` (247 lines) | First on-device still/moving test. 128-sample (2.56 s) window, result every 25 samples (0.5 s), `mag_std` threshold of 0.05 (placeholder). Two columns: raw MOVING/still, plus a debounced WALKING/stationary (moving for 8 s → walking, still for 3 s → stationary). Calibrates accel offsets at startup (sensor flat and still). |
| `har_model.h` | emlearn export of the UCI still/moving forest. |
| `test_with_har_RF_model/test_with_har_RF_model.ino` (254 lines) | Same as above plus a third column: the random forest (`har_model.h`) next to the threshold. |
| `test_with_har_RF_model/har_model.h` | Copy of the forest header for this sketch. |

**Related recordings:** `tests/esp32_recordings/` (see Block 13).

---

### Block 3. Watch hardware: speaker + vibration motor sketch (groupmate, Obj 1)
**File:** `Melv-Codes/Speaker_Gyro_Vib_copy_20261113095344/Speaker_Gyro_Vib_copy_20261113095344.ino` (392 lines) · committed 2026-11-13 by Siblemmm

- **Board:** ESP32-WROOM-32 (not the C3). MPU-6050 on SDA 21 / SCL 22. Vibration motor on GPIO 15. I2S speaker amp on BCLK 26, LRC 25, DOUT 27.
- **Bluetooth A2DP sink:** the board shows up as "ESP32 Bluetooth Speaker", so a phone can stream audio to it.
- **Logic:** samples the MPU-6050 at 50 Hz and computes dynamic acceleration \|\|a\| − 1 g\|. When it rises above **1.0 g** (rising edge), it turns the motor on at full power and unmutes the speaker (volume 100) for **10 s**, then turns both off. It prints readings at 10 Hz.
- **Functions:** `motorOn`, `motorOff`, `speakerOn`, `speakerOff`, `writeReg`, `readSensor`, `setup`, `loop`.
- **Status:** a hardware test of speaker + motor + IMU together. Not yet connected to the fall model (uses a simple 1 g threshold). Different board and pins from Block 1, so it needs to be merged.

---

### Block 4. Fall model: datasets, training, export to C
**Folder:** `notebooks/fall/fall model/`

| File | What it does |
|---|---|
| `choosing dataset.ipynb` | Loads and audits WEDA-FALL, UMAFall and FallAllD (file counts, shape, missing values, relevance to a 50 Hz wrist sensor). Result: **FallAllD chosen** for training. WEDA-FALL: 969 recordings, wrist, about 50 Hz but irregular. UMAFall: 746 recordings, wrist only about 20 Hz, 86,233 missing values. FallAllD: 6,605 recordings, 238 Hz, no missing values. |
| `dataset explained.ipynb` | Plain-words description of the three datasets (devices, people, file layout, limits such as WEDA's 4 g clipping and no older-adult falls). |
| `will gyro reading help.ipynb` | Finds the FallAllD gyro unit by physics (LSM9DS1 chip; **0.070 deg/s per count** is the only scale that matches the accelerometer's turn). Explores the gyro and tests an "accel AND gyro" rule. |
| `modeltrainingFallAllD.ipynb` | Fall classifier on FallAllD wrist device D2: counts→g (÷4096), 238→50 Hz (`resample_poly`), 2.5 s windows, **split by person**, features, models (rules, logistic regression, random forest), scored by recall and false alarms/h. |
| `testing FallAllD model on WedaFall.ipynb` | Two-stage model (2.5 g trigger → forest), with vs without gyro (ablation), trained on FallAllD with accel clipped at 4 g, tested on WEDA-FALL. Result: gyro gives about 10–17% fewer false alarms; WEDA catches 322–340/350 falls but false alarms are 4–8× higher (domain shift). |
| `fallmodelbymyself.ipynb` | Small scratch notebook (4 cells). |
| `fad_utils.py` (167 lines) | Shared helpers so every fall notebook prepares data the same way: `read_dat`, `gyro_path`, `remove_gyro_bias`, `load_device`, `make_windows`, `clip_accel`, `load_weda`, `windows_from_list`, `make_features`, `feature_sets`. |
| `export_models_to_c.py` (173 lines) | Trains the 30-tree on-device fall forest, picks the threshold using the **tree-vote fraction** (what emlearn computes in C), and writes `fall_model.h`, `har_model.h` and `test_vectors.h` into `firmware/silverguard_logger/`. |
| `confirm_stage_eval.py` (114 lines) | Simulates the exact on-device pipeline on FallAllD and WEDA-FALL to justify stage 3 (20° wrist turn) and stage 3b (falling motion). |

**Fall model results** (held-out people, FallAllD wrist):

| Method | Recall | False alarms/h | Falls caught |
|---|---|---|---|
| Rule: spike > 2.5 g | 100% | ~313 | 73/73 |
| Rule: spike > 3 g | 93% | ~214 | 68/73 |
| Logistic regression | 99% | ~48 | 73/73 |
| Random forest | 97% | ~30 | 73/73 |
| Random forest, 30 trees (on watch) | 94% | ~86 | 73/73 |

**Summary notebook:** `notebooks/fall/update_since_wed_4nov.ipynb`, a no-code write-up of the fall work since 4 Nov (datasets → model → WEDA test → prototype tuning).

---

### Block 5. Still/moving model: UCI-HAR, Capture-24, HAR70+
**Folder:** `notebooks/adl/Model based of UCI DataSet/`

| File | What it does |
|---|---|
| `ClassicalML.ipynb` | UCI-HAR (30 people aged 19–48, phone at the waist, 50 Hz, 2.56 s windows). EDA, then logistic regression, random forest and SVM compared and tuned. Keeps only the first half of each 50%-overlap window to avoid leakage. |
| `features.py` (30 lines) | Shared feature code: `magnitude()`, `mag_features()` → 5 features (`mag_mean`, `mag_std`, `mag_min`, `mag_max`, `mag_range`). WIN = 128, HOP = 64. |
| `rf_mag_uci.joblib` | Random forest on the 5 magnitude features, trained on UCI (labels merged to still vs moving). Exported to `har_model.h`. |
| `test_har70plus.ipynb` | Runs the UCI model unchanged on HAR70+ (age 70+, back sensor). **93% accuracy** vs 86% for a one-rule `mag_std` baseline. Includes 6 leakage/sanity checks (baseline, per-subject spread, preprocessing match, label mapping, ...). |
| `capture24_windows.ipynb` | Capture-24 raw wrist files → per-participant feature parquet (100→50 Hz with a 20 Hz Butterworth low-pass first, 128-sample windows that never cross a gap, single-label windows only). Part 2 trains and compares models. |
| `capture24_test_participants.csv` | The fixed list of held-out Capture-24 participants. |
| `rf_mag_capture24.joblib` | Random forest trained on Capture-24. |
| `har_model.h` | emlearn export of the UCI forest. |
| `next_steps.ipynb` | Checklist written 6 Nov 2026: record own sessions, set the `mag_std` threshold from them, tune debounce, try richer features, test on GOTOV, on-device event logic. |

**Result:** on the wrist (Capture-24), the UCI model, the Capture-24 model and the one-rule baseline all score about **0.74 balanced accuracy**, a tie. Decision: the simple `mag_std` threshold for now.

**Update 2026-11-26:** superseded by Block 19. With 30 s windows, 16 features, XGBoost and an HMM, the new model beats this one in daily life (still vs moving kappa 0.739 vs 0.626 on 30 held-out Capture-24 people, run through the firmware's own `har_model.h`). The old model stays better when standing should count as still (see `notebooks/adl/still-moving-DL/OLD_VS_NEW_MODEL.md`).

---

### Block 6. Still/moving model: stronger-feature experiments
**Folder:** `notebooks/adl/Developing stronger movement classifier/`

| File | What it does |
|---|---|
| `dataset_eda_capture24_gotov_vs_uci.ipynb` | EDA of Capture-24 (151 people, about 2,560 labelled hours, daily life) and GOTOV (35 people, median age 64.6, about 24 h, scripted) vs UCI-HAR. Neither has a wrist gyroscope, so only 348 of UCI's 561 features can be recomputed. Standing on the wrist moves about 14× more than on UCI's waist. GOTOV's real rate is 85.7 Hz. |
| `eda_features.py` (270 lines) | Builds one window table from all three datasets with the same maths; caches per participant in `data/processed/eda`. Functions: `window_table`, `psd_rows`, `build_uci`, `build_capture24_participant`, `build_gotov`, ... |
| `feature_combinations.ipynb` | Tests whether any accel-only feature combination beats the `mag_std` threshold. Rule set in advance: gain ≥ 3 points on held-out Capture-24 **and** on GOTOV. |
| `feature_sets.py` (800 lines) | The experiment code: feature groups, window lengths, `run_cv` (GroupKFold on 140 training people), `lock_candidates` (saves the chosen set before any held-out data loads), `run_final`, `bootstrap_gain`, block-level false alerts, ESP32 cost estimate, `self_test`. |

**Result:** the locked candidate (20 trees, depth 8, 10 s windows, 16 features) gained **+6.0 points** on 11 held-out Capture-24 people (0.740 → 0.800) but **−1.0** on GOTOV (0.925 → 0.915). It **fails** the pre-set rule, so the threshold is kept. Estimated ESP32 cost: 1.8% CPU, 10.7 kB RAM, 116 kB flash.

**Note 2026-11-26:** Block 19 found GOTOV's wrist sensor is turned half a turn around its x axis compared with Capture-24's. With the axes lined up, still-vs-moving kappa on GOTOV rose from 0.895 to 0.990. The −1.0 on GOTOV here may be that axis problem rather than the features: worth re-checking.

---

### Block 7. Voice check-in pipeline (laptop test, to be reused on Railway)
**Folder:** `basestation/voice/`

| File | What it does |
|---|---|
| `settings.py` (33 lines) | Loads `config.yaml` (`voice_config()`, `dashboard_config()`) and `.env`. Paths: `AUDIO_CACHE_DIR`, `LOG_PATH` = `data/raw/voice_checkins.csv`. |
| `listen.py` (72 lines) | **Ears.** Records 7 s from the mic at 16 kHz (`record`), skips silence below RMS 0.005 (`is_silent`), transcribes with **faster-whisper** `small` on the CPU (`transcribe`), with an initial prompt mixing English and Chinese. Audio is never saved. |
| `understand.py` (122 lines) | **Brain.** Sends the transcript to **Claude Haiku 5.5** (`claude-haiku-5-5`, effort low, 8 s timeout) with structured output (`Reply` pydantic model), so the answer can only be `ok`, `help` or `none`. If unsure it picks `help`. Falls back to keywords on any failure. Returns a `Classification` (label, used_fallback, llm time). |
| `keywords.py` (81 lines) | **Offline backup brain.** Traditional→simplified Chinese, then checks help words **before** ok words (so "not okay" and "好痛" become help). Weak words ("no", "不是") count as help. Nothing recognised → `none`. |
| `speak.py` (118 lines) | **Mouth.** edge-tts voices `en-SG-LunaNeural` and `zh-CN-XiaoxiaoNeural`, MP3s cached by hash in `audio_cache/` so fixed lines play instantly and offline. Backup: pyttsx3 (Windows offline voice). Functions: `prepare`, `speak`, `say_line`, `prepare_all_lines`. |
| `checkin.py` (79 lines) | One check-in: ask → listen → understand. `run_check_in(reason, attempt, typed)` returns `{"reply", "transcript", "latency_s"}` (the §4 contract). Logs one CSV row per check-in (transcript only, never audio). |
| `demo.py` (117 lines) | Runs the whole flow from the keyboard. `handle_event()` writes the event to the cloud, runs up to 2 attempts (1 retry) inside a 45 s budget, then: `ok` → false alarm, no alert; `help`/`none` → Telegram alert, then spoken "contacting your caregiver". If the check-in itself crashes (e.g. watch mic error) it still alerts (`alert_checkin_failed`). `--typed` lets you type the reply instead of speaking. This retry/alert logic is a **stand-in** for the real rules engine (Obj 3). |
| `audio_cache/` | Generated MP3s (git-ignored). |

**Spoken lines** (in `config.yaml`, scripted, not LLM-made): question, ok, alert, in English and Mandarin.
**Results:** 41/41 test replies classified correctly (English, Mandarin, Singlish, mixed). About US$0.20 per 1,000 check-ins.
**Open:** cloud speech-to-text for the Railway server is not chosen yet.

---

### Block 8. Watch ↔ laptop USB bridge (main program: fall → watch speaker + mic → Telegram)
**Files:** `basestation/voice/watch_bridge.py` (152 lines), `basestation/voice/esp32_audio.py` (copy of `Melv-Codes/ESP32-SpeakerUSBVer/esp32_audio.py`)

- Run: `python -m basestation.voice.watch_bridge` (auto-finds the port) or `--port COM5`; `--manual` = press Enter to test a check-in without a fall; `--quiet` hides the watch lines. (`--laptop-audio` exists only for the old v0.4 firmware; the prototype uses the watch's own audio.)
- The check-in uses the **watch's own MAX98357A speaker and INMP441 mic** over USB serial (Melv's protocol: `P` play chunk → `K` ack, `L` record → `M` + PCM), by swapping `speak._play_file`, `speak._speak_offline` and `listen.record`.
- Startup prints Watch / Telegram alerts / Online dashboard ON/OFF.
- On `FALL DETECTED` or `# EVENT FALL` it calls `demo.handle_event("fall", detector="ESP32-SpeakerUSBVer v0.5 (USB)")` (help / no reply / failed check-in → Telegram alert), then clears the buffer and sends `r` so the watch resumes.
- **Safety:** if the watch is unplugged (`SerialException`), a Telegram message tells the caregiver that falls are not being detected.
- **Local test dashboard** (added 2026-12-02, `basestation/bridge_dashboard/`): opens `http://localhost:8765/` at startup with current activity, activity log, fall banner and every reply the LLM sorted. `--no-browser` / `--no-dashboard` / `--dashboard-port`. Try it without a watch: `python -m basestation.bridge_dashboard`.
- Firmware: `Melv-Codes/ESP32-SpeakerUSBVer/ESP32-SpeakerUSBVer.ino`. Arduino Serial Monitor must be closed.
- `Melv-Codes/` is the groupmate's folder and is **not edited** by us; his `usb_voice_bridge.py` stays as his reference version.

---

### Block 9. Cloud sync to Supabase
**Folder:** `basestation/sync/`

| File | What it does |
|---|---|
| `schema.sql` (64 lines) | Run once in the Supabase SQL editor; safe to re-run. 5 tables: **`events`** (id, t, type, confidence, detector, status open/acknowledged/resolved/false_alarm, duration_min, snippet jsonb, alerted_at, acknowledged_at, resolved_at), **`checkins`** (event_id, attempt, transcript, reply ok/help/none, used_fallback, latency_s, llm_s), **`event_steps`** (timeline lines), **`status`** (single row: base_station_seen_at, watch_last_data_at, battery_pct), **`activity_minutes`** (minute, label sleeping/resting/light/active, enmo_mg). 3 indexes. Row-level security on with no policies, so the public key can read nothing; only `service_role` has access. |
| `uploader.py` (171 lines) | `Cloud` class. Every change is first appended to a local **outbox** (`data/raw/cloud_outbox.jsonl`) so the check-in never waits for the internet. A background thread uploads lines in order and keeps them through restarts while offline. Heartbeat every 30 s. Methods: `insert`, `update`, `step`, `pending`, `flush`, `heartbeat`, `close`. With no keys in `.env` it runs locally only. |

**Status:** code and tests done. **Supabase project not created yet.**

---

### Block 10. Telegram caregiver alerts
**File:** `basestation/alerts/telegram.py` (87 lines)

- `send_alert(text)` via the Telegram Bot API (5 s timeout), `is_configured()`, `find_chat_ids()`.
- CLI: `python -m basestation.alerts.telegram --find-chat-id` / `--test`.
- Sent straight from the laptop/server, so alerts work even if the dashboard is asleep.
- Setup steps (BotFather → token → chat id → `.env`) are at the top of the file.

**Status:** code done. **Bot not created yet.**

---

### Block 11. Caregiver dashboard (Streamlit)
**Folder:** `basestation/dashboard/` · built from `Caregiver dashboard@1x.png`

| File | What it does |
|---|---|
| `app.py` (471 lines) | The page. Password gate, header, **connection banners** (red "Can't see" when the heartbeat or watch data is stale for more than 120 s), **event banner** with acknowledge/resolve buttons and an optional Call button, **summary cards**, **activity timeline** (Plotly), **event log**, **event detail** (impact snippet chart + what the voice check-in did, step by step), **system health**. Refreshes every 10 s. Sidebar: "Use sample data" toggle and demo switches for "base station offline" / "watch disconnected". |
| `metrics.py` (236 lines) | Plain Python (no Streamlit), so it is testable and reusable for Obj 4: time formatting, `connection_state`, `event_title`, `what_they_said`, `outcome`, `active_alert`, `week_counts`, `activity_runs`, `right_now`, `active_24h`, `sleep_last_night`, `health`. Labels: sleeping/resting/light/active. |
| `data.py` (180 lines) | Two interchangeable sources with the same shape: `SampleSource` (built-in data, can simulate offline states) and `FirestoreSource` (reads `devices/{id}`, its `transitions` and `events`; acknowledge/resolve update the event and add a step). `transitions_to_minutes` turns still/moving changes into per-minute activity (a reboot or the newest change is only drawn 5 min past the last sign of life); `event_from_doc` builds an event and its "Fall detected" step. |
| `sample_data.py` (164 lines) | Made-up data that mirrors the PNG: a full day plan, night wake-ups, ENMO levels per label, events, check-ins, steps and impact snippets, built around "now". Shown with a "Sample data" badge. |
| `style.css` (105 lines) | Custom styling to match the design. |
| `requirements.txt` | Cloud-only install list (streamlit, plotly, pandas, pyyaml, google-cloud-firestore). |
| `Dockerfile`, `deploy.ps1` | Cloud Run deploy: the script stores the password in Secret Manager (`silverguard-dashboard-password`), gives the service Firestore access, copies only the dashboard files to a temp folder and deploys `silverguard-dashboard`. |
| `README.md` | Steps to go online: run locally → create Supabase → Telegram bot → deploy to Streamlit Community Cloud (private). Table of where each secret lives. Privacy notes. |
| `Caregiver dashboard@1x.png` | The design the page was built from. |
| `mockup/` | HTML design mockups, not the live app: `final.html` (built from the engineer draft `v1_engineer.html` and `caregiver_review.md`, both no longer in the folder as of 2026-12-06) plus five alternative prototypes `p1_glance.html` … `p5_questions.html` to compare and test with caregivers. `dingleprototpe1.html` (typo in the name kept, unchanged) and **`dingleprototype2.html`, the latest design (2026-12-10)**: Everyone page first, then the person's Home / History / Settings, patient IDs, emergency info, "Right now" line. Same page as the shared Claude artifact (https://claude.ai/artifact/58JfzZ2Mk2Vz5VDRA2S28w). Sample data only. |

**Status:** live at https://silverguard-dashboard-ukbjbszfja-as.a.run.app (password-protected), reading Firestore. The sidebar can still switch to sample data. Check-ins, impact snippets and battery are not in Firestore yet, so those parts stay empty.

---

### Block 12. Configuration, secrets, environment

| File | What it holds |
|---|---|
| `basestation/config.yaml` | All starting values: sensor (50 Hz, g, deg/s), windows (2.5 s detector, 0.5 overlap, 30 s activity epoch), ENMO cut-points (45/100/400 mg), fall (2.5 g, 10 s stillness check), inactivity (N not decided), voice (45 s budget, 1 retry, 7 s recording, whisper `small`, Claude model/effort/timeout, TTS voices, spoken lines), dashboard (placeholder elder name "Mdm Lim", UTC+8, 120 s stale limits, 10 s refresh, url). |
| `.env.example` | Empty keys: `ANTHROPIC_API_KEY`, `SUPABASE_URL`, `SUPABASE_SECRET_KEY`, `TELEGRAM_BOT_TOKEN`, `TELEGRAM_CHAT_ID`. |
| `.streamlit/config.toml` | Theme colours from the PNG (primary #17695A), minimal toolbar, usage stats off. |
| `.streamlit/secrets.toml.example` | Supabase URL/key, `dashboard_password`, `elder_phone`. |
| `.gitignore` | Keeps out `data/raw/*`, `.env`, `.venv`, caches, audio cache, open datasets, `data/processed/`, `secrets.toml`. |
| `requirements.txt` | Python 3.11. Shared (pyyaml, python-dotenv, pydantic, numpy, pytest), voice (anthropic, faster-whisper, sounddevice, soundfile, edge-tts, pyttsx3), online (supabase, requests, **pyserial** (new), streamlit, plotly, pandas). |

---

### Block 13. Tests
**Folder:** `tests/` · run with `pytest tests` (plain `pytest` from the root also collects `Melv-Codes/.../mic_test.py` and crashes) · **116 tests passing** as of 2026-12-02, incl. 18 for the bridge dashboard (LLM 41/41)

| File | What it covers |
|---|---|
| `test_understand.py` | Keyword backup on every phrase, silence skips the LLM, LLM failure falls back to keywords, live LLM on every phrase. |
| `voice_phrases.csv` | 41 test replies (text, expected label, language, hard flag): English, Mandarin, Singlish, mixed. |
| `test_sync.py` | Outbox keeps rows while offline and uploads them in order, a damaged outbox line is skipped, no keys = local only, demo `help` reply alerts and uploads, demo `ok` reply = false alarm with no alert. |
| `test_dashboard.py` | Newest event is an open fall, outcome labels, week counts, health numbers, activity runs don't overlap, sleep card, a dead base station is never shown as OK, formatting, Supabase rows parse, page renders and the acknowledge button works, page shows the "Can't see" state. |
| `esp32_recordings/record_session.py` | Logs the early activity sketch (Block 2) over serial (COM5) and lets you type labels as you go. |
| `esp32_recordings/analyse.py` | Groups results into still/moving runs and lines them up with the typed labels. |
| `esp32_recordings/log.txt`, `labels.csv` | One short sample log (sensor still, std about 0.002 g); labels file is empty. |
| `HOW_TO_RECORD.md` | **New 2026-11-26.** Step-by-step guide for recording watch data to test the activity models: firmware switch (`RAW_STREAM 1`), how to wear the watch, file naming (the name is the label), the 6-position calibration, 3–5 min per activity, long normal wear for the axis setup, a log sheet, running `test_watch_recording.py`, troubleshooting, safety and privacy. |

---

### Block 14. Evaluation (Obj 4)
**Folder:** `evaluation/`. **Recording tools built 2026-12-08** (`evaluation/recorder/`, see block 26); no analysis yet.
To do: confusion matrix, fall recall and false alarms/h on our own recordings; fall → alert time; dialogue errors; usability (SUS); privacy check. Split by person/session only.

---

### Block 15. Placeholders
`basestation/detection/`, `basestation/ingest/`, `basestation/rules/`: only empty `__init__.py`. Detection runs on the watch (Block 1). The rules engine is currently the stand-in in `demo.py` (Block 7) and belongs to Obj 3.

---

### Block 16. Data
- `data/raw/`, `data/labels/`: empty in git (`.gitkeep`). Holds recordings, `voice_checkins.csv` and `cloud_outbox.jsonl` locally; git-ignored for privacy.
- `data/open datasets/`: FallAllD, WEDA-FALL, UMAFall, UCI-HAR, Capture-24, GOTOV, HAR70+ (local only, git-ignored).
- **Our own watch recordings: not started.** This is the top priority (roadmap phase A).

---

### Block 17. Documentation

| File | What it is |
|---|---|
| `context.md` | Source of truth: aim, team/ownership, architecture, interface contracts, detection, dashboard, voice, evaluation, roadmap A–F, conventions, status, session log. |
| `docs/SilverGuard_Progress_Update.docx` | Team-facing progress update (written 2026-11-11). **Uncommitted.** |
| `progress.md` | This file. |
| `firmware/silverguard_logger/README.md`, `basestation/dashboard/README.md` | How-to guides (see Blocks 1 and 11). |

### Block 18. Live streaming: watch → Cloud Run → Firestore
- **Status:** deployed and working (2026-11-21). Cloud Run service `silverguard-ingest`, region `asia-southeast1`, project `silverguard-3cde2`, Firestore `(default)` database. Test messages sent from a PC were stored in Firestore and shown by `tools/live_status.py`. Not yet run on an ESP32.
- **Find the URL / key:** `gcloud run services describe silverguard-ingest --region asia-southeast1 --format="value(status.url)"` and `gcloud secrets versions access latest --secret=silverguard-device-keys` (the part after `watch-01=`). Never commit the key.
- **Where:** `streaming/`. Everything streaming-related is in this folder. `streaming/README.md` explains the architecture and has a table of every file. Each file starts with a "what this file does" note.
- **What it does:** sends the still/moving state only when it changes (3 s debounce), confirmed falls straight away, and a heartbeat every 60 s, over HTTPS to a Cloud Run service (`server/main.py`), which writes to Firestore.
- **Ways to send:** `firmware/watch_streaming/` (full FinalPrototype firmware + Wi-Fi, 4 `STREAMING:` lines), `firmware/stream_demo/` (test sketch, no sensor), or `bridge/usb_to_cloud.py` (USB watch → PC → cloud, the stopgap).
- **Ways to read:** `dashboard/firestore_source.py` (shared read functions), `dashboard/live_page.py` (Streamlit), `tools/live_status.py` (terminal).
- **Next:**
  1. Make a new device key (`deploy.ps1 -NewKey`): the current one appeared in a screenshot.
  2. Test Wi-Fi with `stream_demo` (2.4 GHz network).
  3. Flash `watch_streaming` (Huge APP) and check sampling has no extra gaps.
  4. Telegram fall alert from Cloud Run.
  5. Port `basestation/dashboard/` to Firestore.
  6. Team agrees on the change history replacing `activity_days`.

---

### Block 19. Activity model v2 (still / moving and 4 activity levels)
**Folder:** `notebooks/adl/still-moving-DL/` (first committed as `notebooks/DEEPDEEPDEEP_learning/`) · **Status:** done on datasets, exported to C, not yet on the watch

Built to the spec "small 1D CNN vs random forest on Capture-24, fairly compared", then extended. Every notebook has a beginner's "How this works" section, and the later ones check their own written conclusions against the numbers.

| File | What it does |
|---|---|
| `deeplearn.ipynb` | Stage 0. Capture-24 (151 people) → 30 s windows at 50 Hz (20 Hz low-pass, then every 2nd sample), Walmsley 4 classes (sleep, sedentary, light, moderate-vigorous), windows kept only if one label covers 90%. 301,164 windows (2,510 h). |
| `common.py` | Shared code: the person split (30 fixed test people), the 5 cross-validation folds, the 16 features, the HMM (learned from labels, Viterbi), the scores, a paired bootstrap. |
| `stage1_rf_hmm.ipynb` | Random forest on 16 features + HMM. Test: 4-class kappa 0.701 → 0.814 with the HMM. |
| `stage2_cnn_hmm.ipynb` | 1D CNN (36,580 numbers) on the raw signal + the same HMM. 0.659 → 0.768. |
| `stage3_xgb_hmm.ipynb` | XGBoost (GPU) + the same HMM. 0.696 → 0.818. |
| `cv_trees.ipynb`, `cv_cnn.ipynb`, `cv_compare.ipynb` | 5-fold cross-validation on all 151 people (GPU only; Keras on PyTorch for the CNN). XGBoost + HMM 4-class 0.822, still vs moving 0.812; the HMM adds +0.11 to +0.12 for every model. |
| `stage4_summary.ipynb` | Summary and verdict: XGBoost + HMM recommended. |
| `stage5_gotov.ipynb` | GOTOV (35 people aged 60–81, different sensor, never trained on): the models carry over. |
| `stage6_har70_walking.ipynb` | HAR70+ (ages 70–95): cadence median 104 steps/min; 25% of walking in bouts under 30 s. Found that GOTOV's "walking called light" was mostly a turned sensor, not age. |
| `stage7_axis_alignment.ipynb`, `watch_alignment.py`, `explaination-orientation.md` | The 48 possible axis setups, what a wrong one costs (up to −0.20 kappa), a tool that finds the setup without labels, per-axis calibration (sphere fit), the watch procedure and firmware code. |
| `stage8_export_xgboost.ipynb`, `export/` | Smaller XGBoost for the watch (depth 3, 300 rounds, 163 kB), live HMM (uses only the past), final model trained on all 151 people, exported to C (`sg_xgb.h`, `sg_xgb_model.h`, `sg_xgb_test_vectors.h`). Compiled on the laptop: same answer as Python for 100% of 8,558 windows. |
| `stage9_old_vs_new.ipynb` | Old watch model (`har_model.h`, run through the firmware's own C code) vs the new one. Capture-24: kappa 0.626 vs 0.739. GOTOV: 0.862 vs 0.932 with standing = moving, 0.957 vs 0.876 with standing = still. |
| `test_watch_recording.py`, `rf_predict.py` | Tests both models on the watch's own recordings (`record.py` or Waveshare `capture_csv.py` files): calibration, axis setup, scores, firmware constants. `rf_predict.py` runs the Stage 1 forest in anaconda (older scikit-learn). |
| `OLD_VS_NEW_MODEL.md`, `Whats-Next.md` | The detailed old-vs-new explanation; the next steps (fall detector re-test and improvement, watch recordings, integration). |
| `results/` | Models (`xgb_watch_all151.json` + `hmm_all151.npz` are the exported final model), result tables. Large prediction files are git-ignored; the notebooks remake them. |

**Environment:** `.venv-tf` (local only; rebuild it from `requirements-dl.txt`): TensorFlow 2.21 + Keras 3.15, PyTorch 2.11 with CUDA, XGBoost 3.2 with CUDA, Zig C compiler. Training on the RTX 3060 only.

**Next:** see `Whats-Next.md`: record on the watch (`tests/HOW_TO_RECORD.md`), axis setup + calibration in the firmware, add the C model, decide what "moving" means, then the fall detector.

---

### Block 20. Fall detector v2 (Whats-Next.md section 4)
**Folder:** `notebooks/fall/falling-DL/` · **Status:** started 2026-11-27, Stages 1 to 5 done

It tests the fall pipeline the way Block 19 tested the activity model: by person, with 95% ranges from resampling people. The current watch pipeline is **imported** from `notebooks/fall/fall model/` (`fad_utils.py`, `export_models_to_c.py`), not copied.

| File | What it does |
|---|---|
| `common.py` | Loads FallAllD wrist (D2) as the watch's 2.5 s windows + 14 features, cached in `processed/`. Per-person counts, pooled recall / false alarms per hour, and a bootstrap over people. |
| `stage1_cv_by_person.ipynb` | Leave one person out (13 folds) for the 30-tree forest + 2.5 g trigger, threshold chosen on training people only. Also re-runs the old split (people 1, 11, 12) as a check. Run on the CPU with 2 threads (user approved, 23 s). Results in `results/stage1_cv_*.csv`. |
| `stage2_accel_only.ipynb` | The same leave-one-person-out test with the 8 accel-only features vs the watch's 14, on the same folds, with paired 95% ranges. CPU, 2 threads (user approved, 30 s). Results in `results/stage2_accel_only_*.csv`. |
| `pipeline.py` | The watch's fall pipeline simulated sample-for-sample from `firmware/FinalPrototype/ESP32-SpeakerUSBVer.ino`: every 0.5 s, 2.5 g trigger, forest, 5 s lockout, stage 3 (turn > 20°), stage 4 (dip AND rotation, or dip only without the gyro). Event scoring (fall caught = alarm within 2 s of the impact; false alarms per hour of daily-activity recording) and a count of falls lost to the lockout. Works without a gyro. |
| `stage3_on_device_pipeline.ipynb` | Each stage's contribution and the full pipeline on FallAllD (leave one person out) and WEDA-FALL, for the watch now vs accel only (dip check / no stage 4). Run on the CPU with 2 threads (user approved, 47 s). Results in `results/stage3_*`. |
| `models.py` | Stage 2 models other than the forest, **GPU only**: XGBoost (8 accel features, 200 trees depth 4) and a 1D CNN on 2.5 s of \|a\| (7,121 weights, Keras on PyTorch). Same threshold rule as the watch; `require_gpu()` stops if there is no GPU. |
| `stage4_xgb_cnn.ipynb` | XGBoost and the CNN vs the watch's forest, leave one person out + WEDA-FALL, windows and the full pipeline (accel only, no stage 4), with a keep rule written before the run. Runs in `../still-moving-DL/.venv-tf`. Run on the GPU 2026-12-01 (XGBoost 60 s, CNN 27 min). |
| `stage5_svm.ipynb` | RBF SVM baseline (`models.SVM`), same tests and rule; also the four-model table. CPU, 2 threads (user approved, 26 s). |
| `progress_page_data.py` | Builds the JSON data behind the progress page (every evaluation from Round 1 to Stage 5, stages, people, models, milestones) from `results/` and the Round 1 notebook outputs. Page: claude.ai artifact "SilverGuard fall detector: progress from the start" (private). |
| `.gitignore` | Keeps out `processed/` and `results/*.npz`. |

**Environment:** Stages 1–3 ran with anaconda's Python (scikit-learn 1.2.2 + emlearn 0.23.2, the versions the watch forest was made with). That install was replaced on 2026-11-29 by `anaconda4` (scikit-learn 1.9.1, no emlearn), so re-running Stages 1–3 may give slightly different forests, and re-exporting the forest to C needs emlearn installed again. Stage 4 on runs in `../still-moving-DL/.venv-tf` (GPU).

**Stage 1 result (stages 1 and 2 of the watch pipeline, window rates):** recall **91.6%** (95% range 87.8 to 95.0%), **102** false alarms/h (77 to 130), 497/523 falls caught. The old split's 94% / ~86 / 73/73 is reproduced exactly by the same code. Per person: recall 82 to 100%, false alarms 40 to 183/h. The threshold is 0.20 to 0.27 in every fold.

**Stage 2 result (drop the gyro?):** accel only (8 features) gets 91.3% recall (88.0 to 94.3%) and 107 false alarms/h (82 to 135), 500/523 falls. Paired difference vs the watch model: recall −0.3 points (−1.9 to +1.6), false alarms **+5 /h, +5%** (+1.0 to +9.6). The gyro helps the forest only a little. Stage 4's gyro check is not measured yet.

**Stage 3 result (whole pipeline, events):** watch now 464/523 falls (88.7%, 84.6 to 92.6%), 38.7 false alarms/h (29.3 to 47.6) on FallAllD; WEDA-FALL 325/350, 121 /h young, 80 /h older. The forest halves false alarms; the wrist-turn stage cuts a third more but costs 33 FallAllD falls; stage 4 does almost nothing on the datasets. **Accel only with no stage 4 equals the watch on FallAllD and has 12.5 fewer false alarms/h on WEDA**; a dip-only stage 4 loses 3.8 (FallAllD) and 7.7 (WEDA) points of falls. Lockout losses with the forest: 1–3 falls.

**Stages 4–5 result (other stage 2 models, accel only, full pipeline):** nobody replaces the forest under the rule written before the run (at least as many falls AND fewer false alarms, range below 0, on both datasets). FallAllD falls / false alarms per hour: forest 463 / 38.5, XGBoost 469 / 38.9, CNN 467 / 35.3, SVM 468 / 35.8. WEDA young falls: 325, 323, **301**, 327. XGBoost ties; the CNN loses 24 WEDA falls; the SVM passes on FallAllD only (and is worse for WEDA's older people). The stage 2 model is not the bottleneck.

**Found while testing the simulator (stage 1 only, no training):** in 30 FallAllD falls a smaller spike 2–5 s before the impact starts the 5 s lockout, so the real impact is ignored. The firmware starts the lockout even when stage 3/4 then reject that early spike: with stages 3+4 on the spike alone, 15 of those 30 falls get no alarm at all. To measure with the forest in Stage 3.

**Also found:**
- Only 9 of the 13 FallAllD people recorded falls. People 4, 10, 11 and 12 have daily activities only. So in the old test split (1, 11, 12), **all 73 falls are from person 1**.
- Spike > 2.5 g over all 13 people: 97.6% of fall windows (95% range 95.0 to 99.3%), 510/523 falls, 344 false alarms/h. **13 falls never pass the trigger**, so the forest can't catch them either.

---

### Block 22. Gyro study (does the gyro help the fall model?)
**Folder:** `notebooks/fall/testing for gyro/` · **Status:** done 2026-12-06 · README in the folder

| File | What it does |
|---|---|
| `01_match_merge_split.ipynb` | FallAllD (238 Hz) and WEDA-FALL (bursty) to 50 Hz, units checked, accel clipped to ±4 g, merged (3,484 recordings, 38 people, 873 falls), split by person: 7 test people (fold 0) + 4 folds of 31. The two datasets' axes don't line up, so only axis-free features are used. |
| `02_gyro_vs_accel.ipynb` | Gyro only vs accel only vs both (8 features per sensor, XGBoost on the GPU, CV by person). |
| `03_full_pipeline.ipynb` | Accel vs accel + gyro through stages 1–3 as events; overlap with stage 3; can the gyro rescue stage 3's lost falls. |
| `gyro_common.py` | Shared: loading the merged data, windows, magnitude features, GPU XGBoost training (`fit_xgb`, `train_for_fold`, optional settings), stages 1–3 simulator (`candidates`, `stage3_pass`, `event_counts`), `cv_events`, `require_gpu`. Used by blocks 23–24 too. |
| `person_split.csv`, `results/` | The fixed person split; summary tables. `processed/` (git-ignored) is made by 01. |

**Result:** gyro alone is worse than accel (2.7× the false alarms; 1.3× after the spike). Accel + gyro: about 10% fewer false alarms after stage 3 with no falls lost, but clear only on FallAllD. **Decision: stay accel-only.**

### Block 23. Fall physics features
**Folder:** `notebooks/fall/fall physics features/` · **Status:** done 2026-12-06 · README in the folder

| File | What it does |
|---|---|
| `physics_features.py` | 12 axis-free features per candidate: descent (dip, weightless speed, downward speed and drop with "up" fixed or tracked with the gyro), impact (momentum change), after (stillness), before (activity). Gyro tracking of "up" (du/dt = −ω × u). |
| `00_three_stages_explained.ipynb` | Plots of the watch's three stages on real recordings and what each stage removes. |
| `01_physics_features_eda.ipynb` | Physics checks (gyro tracking error 18–27° vs 69–80°; falls from walking 3.2 m/s, 0.8 m) and which features separate the false alarms left after stage 3. |
| `02_physics_in_pipeline.ipynb` | Confirmation model (XGBoost, GPU) after or instead of stage 3, CV by person, pre-set pass rule. |
| `03_confirmatory_test.ipynb` | One run on the 7 test people, fixed in advance. |

**Part 8 (2026-12-08, longer stillness check):** 5 s −10%, 8–10 s worse; the datasets' volunteers get up after ~5 s, so this needs own recordings where the person stays down (`08_longer_after_window.ipynb`).

**Part 7 (2026-12-08, Capture-24 as "not a fall"):** best version (3-class stage 2) cuts real-life false alarms only 216 → 196 per day at the same recall; not usable yet, the inputs are the limit (`07_capture24_hard_negatives.ipynb`).

**Part 4 (stacking, CV only):** giving the confirmation model the stage 2 score makes P4 + score (instead of stage 3) catch 646/690 falls vs today's 620 at about today's false-alarm rate (41.8 vs 43.5 /h); to confirm on own recordings.

**Result:** P2 (stillness, impact momentum, gyro-tracked descent) cuts false alarms by ~40% in CV and 38% on the test people, but loses 2.2 points of falls on the test people → **fails the ≤1-point rule; not put on the watch.** The test people are now used up. Also: the artifact "SilverGuard Fall Stages" (claude.ai, private) draws the three stages as a flowchart.

### Block 24. Grid search of the stage 2 model
**Folder:** `notebooks/fall/fall gridsearch/` · **Status:** done 2026-12-06 · README in the folder

`01_xgb_gridsearch.ipynb`: 96 XGBoost settings on the GPU (5 min), CV by person on the 31 training people; top 5 through stages 1–3. **Best 102 → 94 window false alarms/h, but 43.5 → 43.0 /h in the pipeline (range includes 0) → no setting adopted.** The limit is the information in the 8 accel features, not the model's settings.

**Next for blocks 22–24:** own watch recordings (Phase A) are now the only fair test; then real-life false alarms on Capture-24, training on merged/own data, monotonic constraints for the physics stage.

---

### Block 26. Recording tools: test firmware + laptop recorder
**Folders:** `firmware/silverguard-recorder/`, `evaluation/recorder/` · **Status:** built 2026-12-08, not yet on the watch · README: `firmware/silverguard-recorder/README.md`

| File | What it does |
|---|---|
| `evaluation/recorder/protocol.json` | The recording protocol: A sensor check (4), B staged falls (8 types: 7 × 2 + get-up-fast × 1), C hard non-falls (11 × 2), D daily wear (6 tags); 5 s hold-still before GO. Per trial: kind, hold-still seconds, seconds after GO, end cue, repeats, impact expected, hint. |
| `evaluation/recorder/make_firmware_files.py` | Writes `protocol.h` (C tables + `PROTOCOL_HASH`) and `trial_prompts.h` (5 spoken cues, edge-tts, 97 KB) for the firmware. |
| `firmware/silverguard-recorder/silverguard-recorder.ino` | Recorder 1.0. Same sensor setup, calibration, models and pipeline logic as `esp32W-models-upgraded` 1.2, always raw output, never alarms. Screens: setup (participant, wrist, 6 pre-flight checks, sessions), trial (START, < >, BACK), run (HOLD STILL countdown → 3-2-1 ticks → GO beep → end cue), review (KEEP / REDO + the laptop's check), daily (tags, WATCH OFF, STOP twice), "did you fall?" (when either pipeline fires during daily wear). Markers in the stream (`# TRIAL START/GO/STOP/KEEP/REDO/ABORT`, `# DAILY`, `# TAG`, `# LABEL`, `# STATE`). Output through a RAM ring (up to 96 KB, ~40 s) sent by a network task on core 0; cues from an audio task on core 0; screens drawn one piece per sample. mDNS `silverguard.local`, IP on the setup screen. `TOUCH_FLIP_X` in case touch x is mirrored. |
| `firmware/silverguard-recorder/*.h` | Copies of the product sketch's sensor and model headers (checked identical by the tests) + generated `protocol.h`, `trial_prompts.h`. |
| `evaluation/recorder/__main__.py` | `python -m evaluation.recorder [--host IP]`: link + session + dashboard (http://localhost:8766/) + Drive backup (auto-found) + keeps Windows awake. |
| `evaluation/recorder/link.py` | TCP client: `!hello`, reads lines, reconnects forever (8 s of silence = dead link). |
| `evaluation/recorder/parse.py` | Classifies lines (data, marker, event, status, header) and reads their fields. |
| `evaluation/recorder/session.py` | Raw log of every line; cuts trials by marker (exact sample windows), writes trial CSVs (record.py format) + events files, `log.csv` (check, both pipelines' verdicts, caught/missed/false alarm, KEEP/REDO, notes), late events still reach their trial; daily wear streamed to its own CSV + markers; sends `!qc` to the watch; progress per participant. |
| `evaluation/recorder/qc.py` | Per-trial checks: missing samples (>5 = bad), link lost (bad), rate off by >2%, 16 g clipping, moved during HOLD STILL (> 0.08 g), no impact on fall trials (< 2 g), not still in still trials. |
| `evaluation/recorder/server.py`, `index.html` | Dashboard: link, battery, dropped/lost, live \|a\| plot, running trial, progress grid, pipeline events, trial table with notes; buttons send `!start` etc. |
| `evaluation/recorder/split.py` | Rebuilds trials + log from a raw session log. |
| `evaluation/recorder/system.py` | Keep Windows awake; find Google Drive; background backup copier. |
| `tests/test_recorder.py` | 30 tests: shared headers identical, sensor constants equal, `protocol.h` up to date, parsing, checks, a fake watch through a whole trial (late events, REDO, abort, false alarm, daily wear, notes, re-split), the link with a reconnect, the dashboard. |

**Not checked on the watch yet:** touch x direction, the link buffer size at boot, `dropped` = 0 while screens change and cues play, cue volume.

## Part C. Change log (newest first)

### 2026-12-19: Watch alarmed while lying on a table: sensor watchdog in latest-ui (block 25)
- **Seen on the watch (COM8, up 16 h):** |a| read a steady ~24 g at rest (should be 1 g), `read_errors=143`, 330+ C3 candidates, `falls_5s=0 falls_8s=0 gaps=8 falls=5`. So no model called a fall: all 5 alarms came from the "data gap: alarm to be safe" rule, with false spikes keeping a candidate waiting almost all the time.
- **Cause:** the QMI8658's settings were only written and checked at boot, so corrupted settings stayed until a reboot. The ~0.22 g steps in |a| fit CTRL1's auto-increment bit being lost (the same byte read 12 times). That is inferred, not read from the register. What corrupts it is unknown.
- `firmware/latest-ui/latest-ui.ino`: settings read back every 1 s and rewritten if wrong (`checkImu`); reads with 12 identical bytes rejected; failed reads retried at once (`readSampleRetry`). Candidates whose spike is newer than the last good check are dropped (`# C3 DROPPED`); older ones keep the data-gap alarm. New lines: `# imu: ...` and `# status_imu`. Models and thresholds unchanged.
- **Trade-off:** a real fall in the same second as a settings corruption can be dropped.
- Build: 2,996,953 bytes flash (95%), 181,888 bytes static RAM. **Flashed to COM8** (hash verified), all self-tests PASS. First ~90 s on the table: |a| = 1.01 g, 0 spikes, 0 candidates, 0 alarms. `repairs=0`, so **the repair itself has not been triggered yet**; needs an overnight run. The recorder firmware sets up its sensor the same way and was not changed.

### 2026-12-17: C3 fall pipeline raises the alarms in latest-ui (block 25)
- Decision (user): go with Neon Swarm's **C3** ("Dual-Branch 6-DoF Learned 2-Tier, +5/+8 s"). C3 raises the alarms; V2 and the forest pipeline run in shadow. Settings frozen as Neon Swarm left them (`CFG_8S`, `THR_T2_8S = 0.64`), so P04–P06 is an honest first test.
- `neon swarm/export_c3.py` (**new**): trains the final C3 models on the GPU (`.venv-tf`) with notebook 03's recipe on all data. Data: FallAllD + WEDA-FALL (38 people); 30,679 Capture-24 candidates as non-falls; P01–P03 (all 3 people, where notebook 03 used 2 per fold). It writes the headers and compiles `fall_c3.h` on the laptop (zig cc). Result: stage 2 100 trees / 2,770 nodes (threshold 0.3152); A 542, B 700, C 722 nodes; tables match XGBoost to 1.2e-7.
- **C vs Python: 104 own-watch + 1,202 public candidates, no decision differs** (probability gaps up to 0.04 where a feature sits on a tree split). In-sample sanity check (optimistic, the models saw these people): own stay-down 40/42, hard non-falls 9/53, checks 0/12, Capture-24 2.78 FA/day.
- `firmware/latest-ui/fall_c3.h` (**new**, hand-written): the 31 causal features (twin of `ns_models.extract_rich_features`), the four tree models and the two tiers (twin of `apply_two_tier_fsm`).
- `firmware/latest-ui/fall_c3_model.h`, `fall_c3_test_vectors.h` (**new**, generated): the models, plus one stay-down fall and one hard non-fall from our watch for the boot self-test.
- `firmware/latest-ui/latest-ui.ino`:
  - `FALL_ALARM_C3 1`, with `V2_RAISES_ALARMS` / `FOREST_RAISES_ALARMS` replacing the old `FALL_ALARM_V2` checks.
  - `fc3Step` / `fc3Confirm`: two candidate slots, tier 1 at +5 s, tier 2 at +8 s. A data gap alarms to be safe unless tier 1 scored the candidate below 0.20. A recovered fall is printed and sent as app event `recovered_fall`; it is not on the dashboard yet.
  - New log lines: `[C3]`, `# C3 EVENT`, `# status_c3`. Boot self-test for C3.
  - `VEC_RING` 256 → 768 samples.
  - Gyro history and the C3 slice are moved to PSRAM (`allocBuffers`).
- Build (`CDCOnBoot=cdc,PartitionScheme=huge_app,PSRAM=opi`): **2,995,853 bytes flash (95%)**, 181,864 bytes static RAM. A copy with C3 off: 2,898,623 bytes (92%), 169,028 bytes.
- **Flashed to COM8** (2,996,000 bytes, hash verified). Boot log: **all self-tests PASS**, C3 worst feature error 6.0e-6, worst probability error 6.0e-8, 10.7 ms for its 2 vectors; `alarms_from=c3`; V2 in shadow; gyro sign +1. Wi-Fi was not in range. `dropped=11` showed in the 30 s status while Wi-Fi was being searched for; there were no C3 candidates then. The earlier status lines had `dropped=0`.
- `firmware/latest-ui/README.md`: new section "Fall alarms from C3".
- `.gitignore`: `neon swarm/cache/` (40 MB of feature caches the notebooks rebuild) kept out of git. The rest of `neon swarm/` (notebooks, docs, `ns_data.py`, `ns_models.py`, `export_c3.py`) is committed with C3.
- Not changed: the recorder firmware and `evaluation/recorder/` (they still log V2 and the forest; C3 can be scored offline from the raw recordings).

### 2026-12-17: Claude Code usage settings (this laptop only, not in git)
- `.claude/settings.local.json`: **new**. Claude cannot Read `*_model.h` or `*_test_vectors.h` (large generated files).
- `~/.claude.json` (outside the repo): MCP servers and connectors turned off for this project, except Google Drive (artifacts unaffected).
- Plugins `roblox-dev`, `design` and `engineering` disabled for this project, plus the six personal Roblox skills (`skillOverrides`).
- Outside the repo: `roblox-reviewer.md` agent set to `model: sonnet`; `Roblox_Studio` MCP turned off for the home and `.local/bin` folders.
- CodeGraph set up: index in `.codegraph/` and `codegraph.json` (excludes model headers), both kept out of git; MCP server added in `~/.claude.json` for this project only. `CLAUDE.local.md` (not in git) tells Claude to use it first for code-connection questions.

### 2026-12-15: LOPO experiment with own recordings P01–P03 + burst features (blocks 4, 23, 25)
- `notebooks/fall/fall model/lopo_own_recordings.ipynb` (**new**, executed on RTX 3060 GPU in `.venv-tf`, 3m55s) + `notebooks/fall/fall model/results/lopo_own_recordings_summary.csv` (**new**).
- Verified calibration parity against 25 logged watch `V2 EVENT` records (`max |Python - Watch| ≤ 0.0006` for accel/descent features, `≤ 0.049` dps for `gyro_after_dps`). Clean set: 110 kept trials across P01–P03 (45 falls, 53 hard non-falls, 12 Session A checks; `t0050` and `t0081` excluded; only post-`go_at` candidates scored).
- Added two axis-free repeated-impact features (zero extra latency, fits in the 3.0 s confirmation wait): `bursts_before` (`−3.0` to `−0.2 s`) and `bursts_after` (`+0.3` to `+3.0 s`), counting distinct `> 2.5 g` spikes ≥ 0.2 s apart.
- **Public 5-fold CV (38 FallAllD + WEDA people, no own data):** adding burst features cuts false alarms **44.1 → 36.5 /h (−17.2%)** at keep-99% (**92.8% recall unchanged**) and **19.6 → 15.9 /h (−19.2%)** at keep-95% (**89.1% recall unchanged**).
- **Strict LOPO on unseen own participants (P01, P02, P03; threshold picked strictly via inner OOF on the 2 training people at keep-95%):**
  - M0 Baseline V2 (`thr=0.0306`): 44/45 falls (97.8%), 37/53 hard non-fall FAs (69.8%), 0/12 Session A check FAs.
  - M1 Baseline V2 + own threshold: 43/45 (95.6%), 32/53 FAs (60.4%).
  - M2 Frozen Stage 2 + Mixed Confirmation (8 feat, `w_own=5`): 43/45 (95.6%), 27/53 FAs (50.9%).
  - **M4 Frozen Stage 2 + Mixed Confirmation + Bursts + Monotonic physics constraints (best):** **43/45 falls (95.6%)**, **25/53 hard non-fall FAs (47.2%, −32% vs baseline)**, 0/12 check FAs — improved on every unseen person (P01 14→9/18, P02 10→6/17, P03 13→10/18). Only extra missed fall vs M0 was `P01 t0020 fall_get_up` (got up immediately).
  - M5 Full Mixed (retraining Stage 2 too) was worse (29/53 FAs) — freezing Stage 2 + monotonic constraints prevents overfitting on 2 own training people.
- Remaining hard cases: `sit_hard`, `table_hit`, and end-of-burst `clap` (where participants froze still after the action in scripted trials). Needs real Session D daily wear + fresh P04–P06 test people before finalizing.

### 2026-12-15: Checks after the recording day (blocks 13, 14, 26)
- Full test suite with the `.venv` python: **201 passed** (the system Python has no pytest).
- `data/raw/own_recordings/2026-12-14/log.csv`: P02 t0050 now carries the note "EXCLUDE: wrong trial (removed by user, 2026-12-14)"; its status column still says `keep`, so analysis must filter on the note.
- Still pending: P02's 47 rows still say wrist **R** (should be L); P01 has 40 rows R and 1 L, P03 has 1 R row (the aborted t0089).
- Part A: header date, block 13 test count and block 14 status brought up to date. No other files changed.

### 2026-12-14: Watch back on latest-ui (V2 alarms + quiet-mic fix) after the recordings (blocks 21, 25)
- `firmware/latest-ui/` from the working copy (same source as the 2026-12-11 quiet-mic flash, no source changes) compiled with `CDCOnBoot=cdc,PartitionScheme=huge_app,PSRAM=opi` and **flashed** to COM8, replacing the recorder firmware: 2,904,000 bytes written, hash verified.
- Boot log: all self-tests PASS (V2 worst probability error 1.1e-3), saved calibration and gyro sign +1 loaded, `alarms_from=v2`, Wi-Fi up (−58 dBm), `dropped=0`, battery 100%.

### 2026-12-14: Participant P03 recorded (block 26)
- Sessions A, B, C complete, left wrist (`session_222908.log`, trials t0089–t0126). Watch: `dropped=2`, `max_ui_us` ≤ 12.3 ms. 0 missing samples in every kept trial; 1 abort (t0089, logged as wrist R before the wrist was changed).
- Falls: today's pipeline 11/15, V2 15/15. False alarms on non-falls: today's 10/18, V2 12/18.
- P01–P03 (P02 t0050 excluded): falls today's 38/45, V2 45/45; false alarms today's 35/54, V2 38/54.
- Correction: the "two recorders" seen earlier were one recorder: the `.venv` python.exe launcher and its child (base Python 3.11).
- Still pending (recorder running): P02 t0050 → REDO and P02 wrist R → L in `log.csv`.

### 2026-12-14: Participant P02 recorded with the fixed recorder (block 26)
- Sessions A, B, C complete (`data/raw/own_recordings/2026-12-14/session_164405.log`). Watch: `dropped=4` in 115,129 samples (~38 min), `max_ui_us` ≤ 12.2 ms. Missing samples in trials now come only from Wi-Fi losses (6 aborts, 1 "link lost").
- `stumble_recover` r1 (t0081) was KEPT although its check was REDO (8 samples missing): exclude it from analysis.
- Falls: today's pipeline 13/16, V2 15/16. Non-falls (false alarms): today's 10/18, V2 11/18. P01 + P02: falls 28/31 vs 30/31, false alarms 25/36 vs 26/36.

### 2026-12-14: Recorder protocol: sofa_drop and stairs_down removed (block 26)
- Decision (user): skip "Flop on sofa" and "Down the stairs" for every participant (skipped for P01 too).
- `evaluation/recorder/protocol.json`: the two session C trials removed; session C now has 9 non-falls × 2 repeats.
- `firmware/silverguard-recorder/protocol.h`: regenerated (`make_firmware_files --no-voice`), hash `80a3e124`. `tests/test_recorder.py`: 30 passed.

### 2026-12-14: Recorder: "Sampling gaps" loop fixed in code; participant 1 recorded (block 26)
- Problem on the watch: the setup checklist kept blinking "Sampling gaps". A screen update took 38–51 ms (measured, `max_ui_us`), longer than the 20 ms sample period, because Arduino_GFX draws text one pixel per QSPI transfer. Every dropped sample turned the check row red and redrew the 4 session buttons, which dropped more samples.
- `firmware/silverguard-recorder/README.md`: build commands and IDE settings now include PSRAM: OPI.
- `firmware/silverguard-recorder/silverguard-recorder.ino`:
  - Setup screen: the session buttons are redrawn one per sample instead of all four at once.
  - `# status:` line: new `max_ui_us` (longest screen update since the last status line).
  - All drawing goes into a PSRAM frame buffer (`TrackedCanvas`, subclass of `Arduino_Canvas` that tracks changed rows). `uiTick()` draws one piece into memory, then sends up to 40 changed rows to the screen (`flushStep()`). Calibration and boot screens are sent at once (`flushAll()`). `displayOn/Off` go to the real display (`lcd`).
  - **Now needs `PSRAM=opi`** in the FQBN (`esp32:esp32:esp32s3:CDCOnBoot=cdc,PartitionScheme=huge_app,PSRAM=opi`). Compiles: 2,187,737 bytes (69%), globals 140,344 bytes (42%). **Flashed** together with protocol `80a3e124`, hash verified. On the watch (setup screen, 50 s): `dropped=0`, `read_errors=0`, `max_ui_us` 0.4–12 ms (was 38–51 ms), self-test all PASS.
- An earlier upload was cut off when COM8 disconnected, leaving the watch in a boot loop ("No bootable app partitions"); re-flashed and it booted again.
- Participant P01 recorded with the old (not yet fixed) build: sessions A, B, C complete except `sofa_drop` and `stairs_down` (skipped). 15 missing samples in total (1 in most B trials, QC warning only). Falls: both pipelines alarmed in 15/15. Non-falls: both alarmed in 15/18 (session C had 0 missing samples, so these are real model verdicts). Data in `data/raw/own_recordings/2026-12-14/`, backed up to Google Drive.

### 2026-12-14: Recorder firmware flashed to the watch (block 26)
- `firmware/silverguard-recorder/`: compiled (arduino-cli from the Arduino IDE install, `CDCOnBoot=cdc,PartitionScheme=huge_app`): 2,177,075 bytes (69%), globals 139,852 bytes (42%). **Flashed** to COM8, hash verified. Boot: protocol `050cd4b5` (lite), self-test all PASS, saved calibration and gyro sign +1 loaded, battery 100%, `read_errors=0`, `dropped=7` right after boot. `tests/test_recorder.py`: 30 passed. No source files changed.

### 2026-12-11: Online dashboard is now the dingleprototype2 design with live data; password removed (block 11)
- Decision (user): the caregiver page on Cloud Run is the `dingleprototype2.html` design, not Streamlit. No password ("we don't care any more"): anyone with the link can see it and press its buttons.
- `basestation/dashboard/web.py` (**new**): small stdlib HTTP server. `GET /` the page, `GET /api/state` the data as JSON (3 s cache), `POST /api/events/<id>/<action>` with action `acknowledge | resolve | false_alarm | note` (note: JSON `{"text"}`, 1–1,000 characters; ids and actions checked), `GET /health`. Firestore when `FIRESTORE_PROJECT` is set, else sample data.
- `basestation/dashboard/api.py` (**new**): builds the page's JSON from the `data.py` / `metrics.py` shape, in local time: status (alert / handling / gone / never / fine), the status card's headline and steps, "Right now", today vs her own last 7 days (needs 3 days of data, else "Not enough days yet"), 24 h timeline, week bars, alerts with transcripts, notes and technical log, health numbers.
- `basestation/dashboard/web/index.html` (**new**): the prototype's stylesheet unchanged, body and script rewritten to draw from `/api/state` every 10 s. Removed the mockup-only parts: state switcher, the 4 made-up extra people, Kevin / Mr Ong escalation countdown. Server text is always escaped. Many falls on the 24 h bar keep their red line but only labels with room are shown. `mockup/dingleprototype2.html` itself is unchanged.
- `basestation/dashboard/data.py`: events also carry `peak_g` and `turn_deg`; both sources get `false_alarm()` and `add_note()` (Firestore: a `steps` entry "Caregiver note: ...").
- `basestation/config.yaml` (`dashboard:`): new `patient_id`, `elder_phone` (empty), `patient` (sample address, access, medicines, warning: same as the mockup) and `alert_people`. Battery shows "not reported yet": the watch doesn't send it.
- `basestation/dashboard/app.py` (Streamlit, now local only): password gate removed. `Dockerfile`: runs `python -m basestation.dashboard.web`. `requirements.txt`: pandas, pyyaml, google-cloud-firestore only. `deploy.ps1`: no password secret step, copies `web/`, `--clear-secrets`, 512 MiB, no session affinity. `README.md` updated. The Secret Manager secret `silverguard-dashboard-password` still exists but is unused.
- `tests/test_dashboard_web.py` (**new**, 9 tests). Full suite: 201 passed.
- Checked in headless Chrome on sample data (desktop and phone width) and locally against live Firestore (read only), then **deployed**: revision `silverguard-dashboard-00003-xsn`, same link https://silverguard-dashboard-ukbjbszfja-as.a.run.app, `/api/state` serves live data.
- Live data today shows "Needs you": many of today's test falls are still `open` in Firestore (100 events this week). Use Mark resolved / False alarm on the History page to close them.

### 2026-12-11: Fall alarms switched to V2 (XGBoost + XGBoost); forest pipeline now in shadow (blocks 21, 25)
- Decision (user): the watch's alarms come from V2 ("P4 + score", `fall_v2.h`: XGBoost stage 2 + XGBoost confirmation 3.0 s after the spike) instead of the 30-tree forest + 20° turn. Made before the planned check on our own recordings, so the recordings should compare the two.
- Checked first: until now V2 only printed `[V2 shadow]` lines; `raiseFallAlarm()` was called only by the forest path (`FALL_V2_SHADOW 1` since `aa1daad`).
- `firmware/latest-ui/latest-ui.ino`:
  - New switch `FALL_ALARM_V2 1` (needs `FALL_V2_SHADOW 1`, `#error` otherwise). 0 = the forest raises alarms again, exactly as before.
  - `fv2Confirm()`: a V2 FALL verdict calls `raiseFallAlarm()`; a data gap before the verdict also alarms (turn −1), the same "alarm to be safe" rule as the forest. Lines are tagged `[V2]` instead of `[V2 shadow]`.
  - `fv2Step()`: keeps the candidate's peak (`v2_peak`) and lowest |a| in the 1 s before the spike (`v2_min_g`) for the alarm line and the cloud fall message.
  - `confirmPending()` (forest): with `FALL_ALARM_V2 1` it prints `[forest shadow] FALL ...` and counts `n_forest_fall`, but raises no alarm. `# EVENT FALL` (RAW_STREAM) is now printed here, not in `raiseFallAlarm()`, so `# EVENT` lines stay the forest's verdict and `# V2 EVENT` lines V2's: `evaluation/recorder/parse.py` needs no change.
  - `raiseFallAlarm(score, peak, turn, min_g)`: takes the deciding pipeline's values instead of reading the forest's `pend_*`. `sendFall()` gets V2's stage 2 score and peak. The check-in's `/alert`, help and "still" messages use `last_fall_score` (this alarm's score) instead of `pend_score`.
  - `resumeFromAlarm()`: also clears the forest's `pending` (seq restarts, so a shadow candidate would be stale).
  - `# status_v2` line: `alarms_from=v2|forest` and `forest_falls=` replace "(today's pipeline: falls=)". Boot header says which pipeline raises the alarms.
- The trigger (`FALL_TRIGGER_G` = 2.5 g in `fall_model.h`) is shared by both pipelines.
- V2 needs the gyro sign from the 6-position calibration (hold BOOT 3 s); until then it runs without the two descent features.
- **Compiles** (arduino-cli, `esp32:esp32:esp32s3:CDCOnBoot=cdc,PartitionScheme=huge_app,PSRAM=opi`): 2,902,585 bytes (92%), globals 169,472 bytes (51%), no errors or warnings from the sketch.
- **Flashed** to the watch on COM8 (hash verified). Boot log: all self-tests PASS (V2: worst probability error 1.1e-3); "V2 pipeline: ON, RAISES THE ALARMS"; gyro sign +1 (already saved from an earlier calibration); `# status_v2 ... alarms_from=v2`. The older `# models:` / `# confirm:` header lines still described the forest pipeline (now the shadow one).
- Boot header fixed: with `FALL_ALARM_V2 1` it prints `# fall alarms: V2 = peak > 2.5 g -> XGBoost stage 2 -> XGBoost confirmation ...` and labels the forest lines `SHADOW, prints only, no alarms`; the still/moving forest gets its own `# activity (still/moving)` line. No parser reads these lines. Compiles (2,902,841 bytes, 92%). **Flashed** (COM8, hash verified): boot log shows the new lines, all self-tests PASS, `alarms_from=v2`. Committed and pushed (`1eb7c6a`, branch `stacking-test`).

### 2026-12-10: Recorder protocol "lite": 2 repeats (block 26)
- Decision (user): the lite version, 3+ people (as many as can be found), about 40 min each. Expected precision with 3 people (~45 falls): recall within about ±9 points (95% range), to be reported with the result.
- `evaluation/recorder/protocol.json`: every B and C trial 3 → 2 repeats (`fall_get_up` stays 1). Now 15 falls + 22 non-falls + 4 checks per person; 18.5 min of recording.
- `firmware/silverguard-recorder/protocol.h`: regenerated (`--no-voice`). `tests/test_recorder.py`: `test_session_progress_and_notes` reads the repeat count from the protocol instead of a fixed 3; 30 passed. Not recompiled, not flashed.

### 2026-12-10: Recorder protocol cut down (block 26)
- Decision (user): fewer trials per participant (was 75 trials + 4 checks, about 1.5 h with resets and 30 falls each).
- `evaluation/recorder/protocol.json`: removed `fall_hands_out` (same as falling forward), `fall_no_hands` (riskiest for volunteers), `door_knock` (same as `table_hit`), `strap_adjust` (same as `put_down`), `lie_down` (gentle version of `sofa_drop`), `pick_up` (too gentle; likely never passes the 2.5 g trigger). `fall_get_up` 3 → 1 repeat. Hold-still before GO 10 → 5 s on every B and C trial (the pipeline looks back 2 s, `FV2_PRE`). Now 55 trials + 4 checks (22 falls), about 1 h.
- `firmware/silverguard-recorder/protocol.h`: regenerated (`make_firmware_files --no-voice`, hash f482fdf2); `trial_prompts.h` unchanged (the cues don't depend on the trials). `tests/test_recorder.py`: 30 passed. Not recompiled (arduino-cli not on this PC's path). Still not flashed.

### 2026-12-10: End of day: dashboard mockup v2 finished, explained and shared
- All of today's work is committed and merged into `main` (last commit b9bdcda, merge cab6177). Each change has its own entry below.
- `basestation/dashboard/mockup/` row in Block 11 now lists `dingleprototpe1.html` and `dingleprototype2.html`.
- The Claude artifact of the dashboard can now be opened by anyone with the link: https://claude.ai/artifact/58JfzZ2Mk2Vz5VDRA2S28w. It matches `dingleprototype2.html`.
- A Google Doc explaining every part of the dashboard (pages, status card states, Right now line, timeline colours, patient IDs vs NRIC, layout, what is mockup-only, open items) was written in Syafiq's Google Drive: "SilverGuard caregiver dashboard: design and behaviour (prototype v2)". Not in the repo; ask Syafiq for the link.
- Open decision for the team, from that doc: build the real caregiver page as HTML + JavaScript reading Firestore, or cut the design down to what Streamlit can do.

### 2026-12-10: Dashboard mockup v2: "Right now" line on Mdm Lim's Home page
- `basestation/dashboard/mockup/dingleprototype2.html`: "Her watch" now starts with what she is doing right now, with a colour square that matches the timeline. Before, it only appeared inside the "All is well" sentence, and was missing in the other three states. The live Streamlit dashboard already has a "Right now" card (`app.py`).
  - All is well: "Right now: resting / sitting", since 1:50 pm (green striped square).
  - Fall alert and handling it: "Right now: not moving", since 2:31 pm, just after the fall (in red).
  - Watch not sending: "Right now: not known", last seen resting at 2:10 pm (grey striped square).
- The Claude artifact was updated to match (version 1796908876-e336).

### 2026-12-10: Dashboard mockup v2: pick a person first, then the tabs appear
- `basestation/dashboard/mockup/dingleprototype2.html`: the Everyone page is now the start page and has no tab bar. Choosing a person (only Mdm Lim works in the mockup) opens their pages, and the tab bar then reads "← Back", "Mdm Lim", "History", "Settings". Back returns to Everyone and the tabs disappear. The Claude artifact was updated to match (version 1796906476-2ab3).
- Same file: the tab bar now drops down from the header when a person is chosen, with the tabs fading in one after another, and folds back up on Back. On phones the bottom bar slides up and down instead. Each page also fades in when opened. There is no animation if the device asks for reduced motion. Artifact version 1796906613-ef60.
- Same file: fixed a white gap that opened between the header and the tab bar while the tabs were closing. The tab bar's height now shrinks and grows. On the Everyone page the header is taller, with bigger text (title 30px), so it takes up the tab bar's space. Both animate together on a computer, so the page below doesn't jump. Artifact version 1796906782-a0c0.
- Same file: the two attempts above are replaced by something simpler. The header is the same size on every page again, and the page fade is gone. Only the tab bar moves. On a computer the mint tab bar opens down from the header when a person is chosen and closes up on Back, with the page below moving with it. On phones the bottom bar slides up and down. There is no slide on a fresh page load or when the device asks for reduced motion, and the hidden tabs can't be reached with the keyboard. Checked in Chrome by measuring the bar's height frame by frame and with screenshots. Artifact version 1796907059-9df3. The version before any transition was 1796906476-2ab3.
- Same file: "Updated … ago" in the header now counts up every second (30 s, 31 s … 1 min). A round refresh button beside it sets it back to "just now", and its arrow spins once. When the watch has stopped sending, refresh shows "Checked again: still nothing from the watch since 2:10 pm." "· checks every 10 s" was removed. Tested in Chrome on a computer-sized and a phone-sized window, with no script errors. Artifact version 1796907217-3f48.
- Same file, phones only: the bottom tab bar now slides away when you scroll down and comes back when you scroll up, near the top of the page or at the very end. The bar used to cover the last lines of each page, because a later small-screen rule cut the space at the bottom from 96px to 40px. That space is now 120px (plus the phone's safe area). Tested in Chrome at phone size on Home, History and Settings, with no script errors. Artifact version 1796907662-d29a.
- Same file: the "Updated … ago" status and its refresh button are hidden on the Everyone page. They describe one person's watch, which was unclear on a page listing everyone; each row there already has "Last heard". They still show on a person's pages. Artifact version 1796908208-be0c.

### 2026-12-10: Dashboard mockup v2: one neighbour in the sample data
- `basestation/dashboard/mockup/dingleprototype2.html`: the third person in "Who gets alerts" was "Neighbour, #04-12", but the neighbour with the spare key in the emergency info is Mr Ong at #08-219. Both now say Mr Ong (neighbour, #08-219), "Phone call, after 10 min. Has the spare key". The Claude artifact was updated to match.

### 2026-12-10: Caregiver dashboard mockup v2 (`dingleprototype2.html`)
- `basestation/dashboard/mockup/dingleprototype2.html`: **new**, built from `dingleprototpe1.html` (left unchanged) and edited as a Claude artifact (version 1796904976-93a9). It is still a static mockup with sample data. The Streamlit dashboard (`app.py`) is unchanged.
  - **Pages:** Everyone (all the people the caregiver looks after, whoever needs help first, with search by patient ID or name), then Mdm Lim (Home), History and Settings. The tab bar is at the top on desktop and at the bottom on phones. Each page has its own link (`#everyone`, `#home`, `#history`, `#care`).
  - **Patient IDs:** a made-up ID such as `SG-P0142`, not the NRIC (because of the PDPC's NRIC guidelines). It is shown in the header with a Copy button, in the Everyone list and in Settings.
  - **Emergency info:** during an alert, the alert card shows the address, how to get in, the nearest help and the blood-thinner warning. It also has Call 995 and Copy-for-paramedics buttons. Settings has the full patient details.
  - **Look:** mint theme `#D4F4DC`, with a dark-green pill for the current tab. Open sections with dark rules instead of boxes, and bigger headings. The page uses the full width, with 15% side margins on wide screens.
  - **Timeline:** one bar, with an Expand button that shows every hour. Up and moving is pastel orange with a pink edge, resting is green stripes and asleep is purple with a light-blue edge. Alerts are red, and the hour marks sit at the real times (they used to be evenly spaced).
  - **Weekly chart:** the same colours as the timeline. The alert list shows the 2 latest alerts plus a "More alerts" drop-down.

### 2026-12-11: Quiet watch mic: silence check by the loudest 0.5 s, level-up before Whisper, both mics, +3 dB (flashed, deployed)
- **Flashed:** hash verified, 2,903,849 bytes (92%); boots cleanly, ES7210 OK, self-tests all PASS. **Deployed:** Cloud Run revision `silverguard-voice-00017-l4g`, serving 100%.
- **Found** (server log of today's check-ins): speech reached the server at a 7 s average rms of 0.004–0.008, about the same as an empty room (0.004).
  - Two replies with peaks of 0.29 and 0.32 (clearly spoken) were dropped as silence before Whisper ran, because the old check was whole-file rms < 0.005.
  - Shouting close hit full scale (rms 0.147, peak 1.0), so the hardware gain can only go up a little.
- `basestation/voice/listen.py`:
  - New `speech_levels()` returns the loudest 0.5 s rms and the background noise (10th percentile 0.1 s frame).
  - `is_silent()` now means: loudest 0.5 s < `silence_rms`, or < `speech_over_floor` × background. A steady noisy room still counts as silence.
  - New `normalize()` scales the loudest 0.5 s to rms 0.1, at most ×20 and clipped to ±1.
- `basestation/config.yaml`: `silence_rms` changed from 0.005 to 0.006 (now applied to the loudest 0.5 s); new `speech_over_floor: 2.5`.
- `Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py`: Whisper gets the normalized audio. The `[checkin]` log line adds `loud=` and `floor=`.
- `tests/test_speech_levels.py` (new, 7 tests). The full suite gives 192 passed.
- `firmware/latest-ui/latest-ui.ino`:
  - `ES7210_MIC_GAIN` changed from 10 to 11 (30 dB to 33 dB).
  - Both mics are averaged. If one carries < 1/100 of the other's energy in the first 0.1 s, only the other is used (`micPick`, `micSample`). Used for the check-in task, the fallback upload and the USB `L` record.
  - After each check-in it logs `# voice: mic level rms …, peak …, <which mics>; background L/R rms …`.

### 2026-12-11: PSRAM on: the voice check-in had run out of memory (flashed)
- **Flashed:** hash verified, 2,902,245 bytes (92%). Boots cleanly, self-tests all PASS. The full rebuild with the new option took about 40 min. Waiting for a fall test (the check-in log line now shows free PSRAM).
- Live log of a fall test (user still saw the timer stop). The signal was fine (−58 to −77 dBm):
  - Before the check-in: free heap 75,748, largest block 31,732.
  - After the TLS connection: largest block **9,204**.
  - So the recording buffer could not be allocated (it fell back to recording and sending in step), and the upload then failed: `# voice: upload failed (connection dropped)`.
  - TLS needs memory for every record it sends: with almost none left, writes stall and then fail.
- Fix: build with the board's 8 MB octal PSRAM (ESP32-S3R8). FQBN is now `esp32:esp32:esp32s3:CDCOnBoot=cdc,PartitionScheme=huge_app,PSRAM=opi`. Large allocations, including mbedTLS buffers, then come from PSRAM.
- `firmware/latest-ui/latest-ui.ino`:
  - The recording buffer is the whole 7 s (224 KB) in PSRAM (`ps_malloc`). Normal RAM, then the old way, are fallbacks.
  - The check-in log line also prints free PSRAM.

### 2026-12-11: Voice check-in: the mic records in its own task, so slow Wi-Fi no longer stops it (flashed)
- Problem (user): the recording timer paused at 2 s.
  - `cvUploadMic` read 8 ms of mic and then sent it, in one loop. When the network was slow, `c.write` waited, so the timer stopped and the mic audio of that wait was lost (the I2S buffer overflows).
  - Slow or weak Wi-Fi set it off, but the coupling was the bug.
- `firmware/latest-ui/latest-ui.ino`:
  - `cvRecTask`, on core 0 (free during a check-in: the cloud stream is held), records into a ring buffer in real time.
  - The upload sends from the buffer in writes of up to 2 KB. Taps and dots are checked every 0.1 s, and the timer follows the recording, not the upload.
  - The buffer is as big as memory allows: up to the whole 7 s, leaving 48 KB for Wi-Fi and TLS. It needs at least 0.5 s; with less, it falls back to the old way (`cvUploadMicInline`) and says so in the log.
  - When the buffer is full, the recorder waits rather than overwrite unsent audio, and counts it.
  - New log line after each upload: `# voice: sent 7.0 s of audio in X s; the upload fell up to Y s behind (buffer Z s, full N times)`.
- PSRAM is off in this build (FQBN `PSRAM=disabled`), so the buffer is in normal RAM.
- Flashed: hash verified, self-tests PASS. Not yet tried on a real check-in.

### 2026-12-11: Wi-Fi radio: full transmit power, 20 MHz channel, signal strength in the log (flashed)
- `firmware/latest-ui/latest-ui.ino`: new `wifiRadioTune()`, called after every `WiFi.mode()` (boot, Wi-Fi setup start and stop).
  - It sets 19.5 dBm transmit power and a 20 MHz channel (`esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20)`): narrower is harder to disturb and holds on a weaker signal.
  - Modem sleep was already off.
- The `# cloud:` status line now prints `rssi=… dBm ch=… tx=… dBm` while connected, so the signal can be measured.
- Why: the watch showed weak Wi-Fi 1–2 m from a phone hotspot (Maximize Compatibility on).
- **Flashed.** Measured on the phone hotspot at 1–2 m: rssi −64 to −70 dBm (channel 6, tx 20.0 dBm), a good signal for an ESP32, which holds a link to about −85.
  - The yellow "weak" icon was too strict, so `WIFI_WEAK_RSSI` is now −80 (was −70).
  - Flashed again: hash verified.

### 2026-12-10: Choose Wi-Fi: "Searching..." no longer covers the list; each network shows its band (flashed)
- `firmware/latest-ui/latest-ui.ino`:
  - **Bug:** "Searching..." kept animating after the list appeared, and drew over the network names. `uiWifiScanList` now stops that animation (`uiAnimDropAt(236)`) before drawing.
  - **Band:** each row now shows the band before the strength, e.g. "HomeNet (2.4) Strong". It comes from the network's channel (1–14 = 2.4 GHz, 36+ = 5 GHz; `WsNet.ch`).
  - The ESP32-S3 radio is 2.4 GHz only, so in practice every listed network is (2.4). A 5 GHz-only network never appears in the list.

### 2026-12-10: Language setting works: screens and the voice check-in follow it (flashed; server deployed)
- **Flashed** to the watch (COM8, hash verified, 2,893,811 bytes = 91% of flash). The boot self-tests all PASS. The log showed `# ui: language set to Malay` while the watch was being tried.
- Canvas (Claude artifact, version 1796836904-3c2e): three new rows of sample artboards, one each for 中文, Bahasa Melayu and தமிழ்.
  - Each row has Home, Quick Help, Fall detected (asking) and Help requested.
  - The words come from `ui_strings.py`. Font sizes follow the watch's own fallbacks, computed from its font widths (e.g. the Malay and Tamil "Call for help" drop to 25 px). Tamil is shown in Noto Sans Tamil at width 80, as on the watch.
  - Links stay within each language's row.
  - A note says the translations need a native speaker's check.
- Canvas (Claude artifact, version 1796835834-1c52): the Language artboard lists English / 中文 / Bahasa Melayu / தமிழ், as the watch does. The user's newer canvas edits were left as they were.
- **Deployed** the voice server as revision `silverguard-voice-00016-vg4` (CPU, memory, env vars and access unchanged). The Malay and Tamil clips were made beforehand and shipped in the image.
  - `/health` ok.
  - `/prompt/question?lang=en|ms|ta` returns one language, about 4.8–5.1 s.
  - Without `lang` it returns English + Mandarin, about 9 s, so each question is about 4 s shorter.
- **Watch (`firmware/latest-ui/`):**
  - `ui_strings.py` (new): every word on the screens in English, Mandarin Chinese, Malay and Tamil (120 strings).
    - The Chinese, Malay and Tamil were written by Claude (an AI). A native speaker should check them, especially the fall screens.
    - In Tamil, "caregiver" is the shorter காப்பாளர், so the words fit the screen.
  - `make_fonts.py`: now also writes `ui_lang.h` (the word table, `uiTr`).
    - Each font gets only the Chinese characters and Tamil letters its words use.
    - Tamil is shaped with HarfBuzz (uharfbuzz + freetype-py). Each written unit (a consonant with its vowel sign) is one glyph, with a private code (U+E000+, 94 units).
    - Tamil is drawn a little narrower (Noto's width axis at 80).
    - The tool warns about any translation too wide for its space. None are left.
    - Glyph data is now 611 KB (was 242 KB).
  - Noto Sans SC and Noto Sans Tamil (OFL) are downloaded into `fonts/` on the first run. They are git-ignored (17 MB).
  - `ui_text.h`:
    - Text is UTF-8.
    - `UiFont` has a sorted table of extra glyphs (binary search).
    - Every string drawn goes through `uiTr`, so English call sites stay as they are.
    - A line with tall Tamil letters gets a taller box, so nothing is cut off.
  - `latest-ui.ino`:
    - `#include "ui_lang.h"`.
    - `uiFit` drops to a smaller font when a translation is too long (big buttons, the status pill, Fall detected, Checking..., You're OK, Help requested, Send help alert).
    - The date is in the chosen language (Chinese: 12月3日 周日).
    - Formatted lines (countdowns, battery charging, Wi-Fi list, hotspot hint) use translated formats.
    - Bigger buffers for 3-byte letters.
    - The Language list shows each language in its own script (English, 中文, Bahasa Melayu, தமிழ்).
    - `/prompt/<name>?lang=` and `/checkin?...&lang=` send the setting.
- **Voice server:**
  - `wifi_server.py`: `?lang=en|zh|ms|ta`.
    - The question and the reply are spoken in that language only. Before, English then Mandarin.
    - Whisper is told the language (`language=`, so no detection step) and uses that language's hint (`stt_initial_prompts`).
    - With no `lang` (older watches), it behaves as before.
    - The warm-up makes every prompt in every language.
  - `basestation/config.yaml`: Malay and Tamil lines (Claude-written, need checking). Voices `ms-MY-YasminNeural` and `ta-SG-VenbaNeural`.
  - `speak.py`: a voice per language code.
  - `understand.py`: the prompt knows the question may be in Malay or Tamil, with examples.
  - `keywords.py`: Malay and Tamil backup words.
- `tests/test_languages.py` (new):
  - Malay and Tamil keywords.
  - Every line exists in every language.
  - `?lang=` parsing.
  - A prompt in one language is spoken in that language only.
- Full suite: 185 passed.

### 2026-12-10: Easier for older users: a way back on every page, nothing tiny, plain words (flashed; canvas matches)
- Flashed to the watch on COM8 (upload hash verified).
- Canvas (Claude artifact, version 1796833464-87de): the same changes were applied to the artboards (layout, sizes and wording), so the canvas and the watch match again. 19 artboards were updated. WifiPortal and the Piece artboards are unchanged.
- `firmware/latest-ui/latest-ui.ino` (+ `make_fonts.py` → `ui_fonts.h`: `F_HUGE` also has the letters of "Checking"):
  - **A visible way back on every page.**
    - Settings has its Return home button again, with its six rows a little tighter (47 px).
    - The page dots are bigger (18 px, was 14), and each has its own tap area.
    - The home swipe hint is now "< Quick Help" and "Settings >" on either side of the dots, so each direction is labelled.
  - **No text under 23 px where it must be read.**
    - All button labels are Bold 25 (were 22).
    - Home: the pill text and the battery percentage are 23 px.
    - Fall-screen instructions are 25 px white (were 20 px grey).
    - Language, Wi-Fi, Contacts and About: labels 25 px, values 27 px.
    - The Brightness / Sound notes are 25 px. The listening timer is 27 px.
  - **Plain words:**

    | Before | Now |
    |---|---|
    | Processing... / Understanding your response | Checking... / Checking your answer. Please wait. |
    | Stop & submit | I'm done talking |
    | Display | Brightness |
    | Sound & vibration | Sound |
    | About device | About this watch |
    | Software / Device / Calibrated | Version / Watch name / Movement sensor set up |
    | Network | Wi-Fi name |
    | "Connected, 192.168..." | Connected |
    | Forget this network | Remove this Wi-Fi |
    | Your caregiver (Telegram) | Your caregiver |
    | Waiting for Wi-Fi time | Time not set yet |
    | Delivery pending | Sending now |
    | Not sent - retrying | Not sent yet. Trying again |
    | Not sent - check Wi-Fi and try again | Not sent. Check the Wi-Fi. |
    | Sent to the base station | Sent to your caregiver |

    "The screen stays on" (no longer true) is now "Screen turns off after 30 s".
  - The Wi-Fi setup screens (network list, QR code) are unchanged: a caregiver uses them, with a phone.

### 2026-12-10: Bigger clock; Send help alert edge fixed
- `firmware/latest-ui/make_fonts.py` → `ui_fonts.h`: `F_CLOCK` grows from 96 to 135 px (user's canvas edit).
- `firmware/latest-ui/latest-ui.ino`:
  - **Clock:** baseline 218 (222 without Wi-Fi), in a wider box. The date is redrawn straight after the clock, because the big clock's box reaches into the date line.
  - **Battery:** the icon and percentage moved 12 px left, as on the canvas.
- `firmware/latest-ui/ui_text.h`: new `uiShapeEdged`, a rounded box with its edge drawn in one pass.
  - Quick Help's button now uses it with the exact 3 px white edge.
  - Before, it was two shapes on top of each other, and the inner one's square corners left white specks outside the rounded corners.
- **Design canvas:** the "Home: no Wi-Fi" artboard got the same bigger clock and moved battery.

### 2026-12-09: Battery: screen sleeps when idle, slower Wi-Fi search; latest canvas edits
- `firmware/latest-ui/latest-ui.ino`, battery recommendations 1 and 3:
  - **Screen sleep (`screenTick`, `screenWake`):**
    - Left alone, the screen dims to a quarter brightness after 15 s, then switches off after 30 s (`displayOff`: panel asleep).
    - A touch or the side (BOOT) button wakes it. The touch that wakes an off screen does nothing else. Holding BOOT for 3 s still calibrates.
    - A fall alert wakes it and keeps it on. Wi-Fi setup (scan list, QR code) keeps it on.
    - Nothing is drawn while it is off. On waking, the home screen is redrawn with the current time.
  - **Wi-Fi search backoff:** when not connected, the watch looks for a saved network after 30 s, then twice as long each time it finds none, up to every 2 min (`ws_retry_ms`). It goes back to 30 s once connected.
- **Canvas edits ported:**
  - **Home:** two layouts. Without Wi-Fi, the clock is lower, the pill higher, and "PLEASE CONNECT TO WI-FI" is in bright red `#FF3232`. A change of Wi-Fi redraws the screen in the other layout.
  - **Quick Help:** the title and subtitle are lower (baselines 134 / 184). The Send help alert button has a white edge (4 px on the watch, 3 px on the canvas, because the screen needs even sizes).
  - **Display / Sound:** the Brightness / Volume labels are 25 px.
  - **Emergency contacts:** rows spaced 75 px apart, with values 33 px under their labels.

### 2026-12-09: Canvas matches the watch; Quick Help title and subtitle spaced out
- **Design canvas** (published, built on the user's latest version):
  - **Home:** a Wi-Fi icon replaces the dot, and the label is bigger.
  - **New "Home: no Wi-Fi" artboard:** red icon, "No Wi-Fi", and a blinking red "PLEASE CONNECT TO WI-FI".
  - **Settings:** the roomy rows, without Return home.
- `firmware/latest-ui/latest-ui.ino`, following the user's canvas edits:
  - The Quick Help title moved up (baseline 105), so it no longer crowds "Get help anytime".
  - The home "Swipe for Quick Help or Settings" hint moved down, just above the page dots (baseline 446).

### 2026-12-09: Quick Help follows the canvas; Settings spread out
- `firmware/latest-ui/latest-ui.ino`:
  - **Quick Help:** set exactly as on the canvas. The subtitle is higher (baseline 157), and the Send help alert button is 264×128 at (72, 214).
  - **Settings:** six roomy rows, 56 px tall from y 100 to 436, with Bold 25 text and the chevron at the right.
    - The Return home button is gone from this page, to give the rows its space.
    - Home is still one tap on the middle page dot, a swipe, or leaving the watch alone (30 s back to the clock, unchanged).

### 2026-12-09: Wi-Fi icon, blinking no-Wi-Fi warning, moving dots, no freeze while reaching the server (flashed, boots cleanly)
- `firmware/latest-ui/latest-ui.ino`:
  - **Home: Wi-Fi icon.** A drawn Wi-Fi fan icon (`uiWifiIcon`, smooth edges) replaces the dot, and the label is bigger (23 px). The colour follows the signal (`wifiLevel`, checked every 2 s):
    - green: signal good;
    - yellow: weak, below -70 dBm (`WIFI_WEAK_RSSI`);
    - red: no Wi-Fi.
  - **No-Wi-Fi warning.** "PLEASE CONNECT TO WI-FI" blinks in red under the "Fall detection active" pill (`uiHomeNoWifiTick`).
  - **Battery bar.** It already filled to the AXP2101 fuel-gauge percentage (register 0xA4), so this is unchanged.
  - **Moving dots.** Any text ending in "..." (Processing, Listening, Connecting, Notifying caregiver, Sending alert, Searching, page opening) now shows 1, 2, 3 dots in turn, with the words held still (`uiTextDots`, `uiAnimTick`). Once the alert is sent or fails, the dots stop.
  - **No freeze while reaching the server.**
    - The voice server's HTTPS connect (DNS, TCP, TLS handshake) used to run on the main loop. The screen froze and taps were ignored for seconds at a time.
    - It now runs on a helper task (`cvConnWorker`, static 12 KB stack, so it takes nothing from the heap the TLS handshake needs). The loop keeps the dots moving and watches I'm OK / Call for help meanwhile.
    - Limits: 10 s for the connect, 12 s for the handshake.
    - The retry pause and the wait for the cloud stream to pause also keep the screen alive.
    - A tap during the connect is acted on once that connect ends: the connect itself can't be cut short.

### 2026-12-09: Bigger, bolder text for older users (second round of canvas edits, flashed)
- `firmware/latest-ui/make_fonts.py` → `ui_fonts.h`:
  - **New fonts:** Bold 30/35/50/25/22, Medium 30/27/25, and a 76 px warning sign. `F_HUGE` also covers "Processing...".
  - **Removed:** the unused `F_ICON_MID` and `F_ICON_ALERT`.
  - **Weight:** the canvas uses weight 900. The watch uses Roboto Bold, because Roboto Black is not in `fonts/`.
- `firmware/latest-ui/latest-ui.ino`:
  - **Fall screens:**
    - A large warning sign (76 px) centred at the top, with "Fall detected" centred under it in bright red `#FF3232` (`C_ALERT`).
    - The heading is "Are you okay?", or "Answer out loud" while listening.
    - Buttons use Bold 30.
    - The countdown is red bold 25 under the buttons: "No answer. / Alerting caregiver in N s" (`uiFallCountdown`).
    - Status lines ("Connecting...", "Sorry, I didn't catch that") go under the buttons. "Sorry, please say it again" replaces the heading while listening. "Asking you now" is gone.
  - **Quick Help:** subtitle at 30 px. The Send help alert button is bigger (318×136, rounder corners, Bold 35).
  - **Processing:** "Processing..." at 60 px. "Understanding your response" is white at 30 px, and the buttons use Bold 30.
  - **Help requested, You're OK:**
    - The titles are 50 px bold. "Notifying caregiver..." is 27 px, and the status lines are 25 px, or 19 px if a line would not fit.
    - Everything moved up.
  - **Wi-Fi Connected:** title 40 px, network name 27 px, moved up.
  - **Settings:** title 40 px, and the rows are bold, 45 px tall.
  - **Home:**
    - The Wi-Fi dot and text moved left.
    - The battery is now an icon (white outline, filled green up to the level, red when low), with the percentage to its left.
    - The date is at 30 px.
  - `uiButtonF`: buttons with their own font and corner size.

### 2026-12-09: Watch screens follow the hand edits on the design canvas (flashed)
- `firmware/latest-ui/make_fonts.py` → `ui_fonts.h`: new fonts `F_ALERT` (Roboto Bold 40), `F_H1` (Medium 32), `F_HUGE` (Bold 60, only the letters of "Quick Help") and `F_ICON_ALERT` (warning sign, 38).
- `firmware/latest-ui/latest-ui.ino`:
  - **Fall screens:** a bigger warning sign and "Fall detected" (40 px), and "Are you okay?" at 32 px. The status line, the buttons and the lower text sit lower.
  - **Quick Help:** the title is 60 px, with the content lower.
  - **Help requested, You're OK, Wi-Fi connected:** the icon and text sit lower.
  - **Display and Sound:** the label sits lower.
  - **Colour:** "Call for help", "Send help alert" and "Need help" now use a stronger red `#F07B7B` (`C_RED`) instead of the soft red.

### 2026-12-09: Wi-Fi QR screen: "Can't scan?" button
- `firmware/latest-ui/latest-ui.ino`: the hotspot name and password are no longer printed under the QR code. A **Can't scan?** button (`B_WIFI_MANUAL`) shows them when tapped, for phones that can't read the QR code. Status lines ("Phone connected: page opening...", "Could not connect") replace the button in the same spot. The canvas QR artboard was changed to match.

### 2026-12-09: Wi-Fi setup: phones join the hotspot first time and the page pops up sooner
- `firmware/latest-ui/latest-ui.ino`: removed DHCP option 114 (`enableDhcpCaptivePortal`). Phones expect an HTTPS JSON address there, which the watch can't serve, and the iPhone showed "Unable to join" on the first try.
- The hotspot's address and DNS settings are now applied before it starts (`softAPConfig` before `softAP`), so it starts once instead of being reconfigured and restarting DHCP while the phone joins.
- The sign-in page server now handles up to 4 requests per loop instead of 1, so a phone's burst of checks on joining is answered quickly. DNS already ran in the background (AsyncUDP).
- Once a phone joins, the watch says "Phone connected: page opening...".

### 2026-12-09: New Wi-Fi portal page (white, mint, show-password eye)
- `firmware/latest-ui/latest-ui.ino` (`wsPage`, `wsHandleRoot`): the phone's sign-in page now has a white background, black text, and a mint `#D4F4DC` header reading "SilverGuard - Wi-Fi portal".
  - **Username:** a read-only box showing the network chosen on the watch.
  - **Password:** a hidden box with an eye button that shows or hides the password, built from drawn icons with no outside files. The button has a label and an "on/off" state for screen readers.
  - **Connect:** a mint button. The other portal pages (connecting, password too short) use the same style.
- Canvas: the phone sign-in page artboard ("Wi-Fi portal on the phone") was updated to match, and its eye button works in Play.
- The portal also shows a read-only **Device:** box with the watch's device ID (`STREAM_DEVICE_ID`) and its hotspot name, so you can tell which watch you're setting up. The device key is never shown: it's the watch's secret for the cloud server. The portal stays on the watch rather than a cloud server, because during setup the phone is on the watch's hotspot, which has no internet.

### 2026-12-09: Wi-Fi works like a phone: saved networks, no wifi_config.h
- `firmware/latest-ui/latest-ui.ino`: `wifi_config.h` is no longer used, and `wifi_config.example.h` is deleted.
  - **Saved networks:** the watch keeps up to 5 networks it has joined, in flash (`sgwifi`: `n`, `s0..s4`, `p0..p4`), most recent first. A network saved by the earlier one-network build is moved into this list.
  - **Joining:** at boot (`wifiBootConnect`), and every 20 s while not connected (`wifiAutoTick`, a background scan), the watch joins the strongest saved network in range. With nothing saved, it doesn't use Wi-Fi.
  - **Choose Wi-Fi list:** networks are marked Connected or Saved. A saved one is joined straight away with its saved password, and if that fails the QR setup opens for a new password. Open networks are joined straight away. Any other network uses the QR code and sign-in page as before.
  - **Wi-Fi page:** shows the network and its status (with the IP address), a **Choose Wi-Fi** button and **Forget this network**.
- `firmware/latest-ui/README.md`: the Wi-Fi section is updated.

### 2026-12-09: Wi-Fi setup: the sign-in page now opens on the phone
- `firmware/latest-ui/latest-ui.ino`: the setup hotspot now hands out the watch (192.168.4.1) as the phone's DNS server, using `softAPConfig`. Before this, phones could get a DNS server they couldn't reach, so their sign-in page check never reached the watch.
- The hotspot also turns on DHCP option 114 (`WiFi.AP.enableDhcpCaptivePortal()`), which newer Android and iPhone models use to open the page.
- Once a phone joins, the watch shows "No page? Open 192.168.4.1 in the browser" as a fallback.

### 2026-12-09: Wi-Fi setup on the watch: choose a network, scan a QR code, type the password on the phone (latest-ui 2.1, flashed)
- `firmware/latest-ui/latest-ui.ino`: Settings > Wi-Fi now shows the network, its status and its address, plus a **Change Wi-Fi** button.
  - **Choose Wi-Fi:** a background scan lists the 5 strongest networks, each name once, with hidden ones left out. Each row says Strong, Good or Weak, and "Open" if it has no password.
  - **QR code:** tapping a network starts a hotspot on the watch named `SilverGuard-XXXX`, with a random 8-letter password. The watch shows it as a Wi-Fi QR code, using the ESP-IDF `qrcode` component, with the name and password written underneath.
  - **Sign-in page:** a phone that joins is sent to a sign-in page (DNSServer + WebServer), which asks for the chosen network's password.
  - **Connecting:** the watch tries that network for up to 15 s. It saves the network in flash (`sgwifi` namespace) only if the connection works. If it fails, the watch says so and you can retype the password. Open networks are joined straight away, with no QR code.
  - **Hotspot shutdown:** the hotspot stops when setup is done or cancelled, when you swipe back, when another screen or a fall alarm takes over, or after 5 minutes. Fall detection keeps running throughout.
  - **At boot:** the watch uses the saved network first, and falls back to `wifi_config.h`.
- New screens: `SCR_WIFI_SCAN`, `SCR_WIFI_QR`, `SCR_WIFI_DONE`. Added to the canvas: Choose Wi-Fi, the QR screen, the phone's sign-in page and Wi-Fi connected.

### 2026-12-09: Clean buttons and circles on the watch (latest-ui 2.1, flashed)
- `firmware/latest-ui/ui_text.h`: added `uiShape` and `uiDisc`, which draw rounded boxes and circles with smooth edges, in even-sized strips like the text. They replace the library's `fillRoundRect` / `fillCircle`, which draw many thin, odd-sized lines that this screen showed as stray lines and jagged edges.
- `firmware/latest-ui/latest-ui.ino`: buttons, the home pill, the page dots, the Wi-Fi dot, the icon circles, the language highlight and the level bar now use these. The divider lines under the Settings rows are removed, to keep it simple. The canvas's Settings artboard was changed to match.

### 2026-12-09: Slanted ("italic") text on the watch fixed (latest-ui 2.1, flashed)
- `firmware/latest-ui/ui_text.h`: every text box now starts on an even pixel and has an even width and height. The CO5300 screen needs this: with an odd width, each row was drawn one pixel off from the row before, so text leaned like italics.
- `firmware/latest-ui/make_fonts.py` → `ui_fonts.h`: body and small text now use Roboto Medium instead of Regular, and the small size went from 19 to 20 px, so thin strokes are easier to read.

### 2026-12-09: Watch UI back to black, mint kept; Call caregiver removed (latest-ui 2.1, flashed to the watch)
- `firmware/latest-ui/latest-ui.ino`: the background is black again, with white text. Mint `#D4F4DC` stays for the main buttons, the "Fall detection active" pill, the selected language and the current page dot, all with black text on the mint. Help buttons are soft red with black text, and grey buttons have white text. Removed Call caregiver: the button, the Calling screen and `uiCallCaregiver`. Quick Help now has one large Send help alert button.
- `Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py`: the `call_request` alert reason was undone. It was never deployed and nothing uses it now.
- Design canvas updated to match (Calling artboard removed), renamed "SilverGuard watch UI: black and mint".

### 2026-12-09: Watch UI light theme, Roboto font, page dots (latest-ui 2.1, compiled, not flashed)
- `firmware/latest-ui/latest-ui.ino`: all screens moved to a light theme: white background, black text, mint `#D4F4DC` for safe and main actions, soft red for help actions. Coloured text was darkened so it reads on white. On the home screen, the "Quick Help / Settings" box is replaced by three page dots (blue `#1E8BF5` = current, grey `#D9D9D9` = others; the grey ones can be tapped). The dots also appear on Quick Help and Settings. Round icons are now used on Calling, You're OK and Help requested, plus a warning sign on Fall detected. Display and Sound have a level bar. `FW_VERSION` is 2.1.
- `firmware/latest-ui/make_fonts.py` → `ui_fonts.h`: text now uses Roboto (Regular / Medium / Bold). DejaVu Sans is kept only for the icons (✓ ☎ ⚠ ›). Added `F_SMALL_M` and `F_ICON_MID`.
- `firmware/latest-ui/fonts/Roboto-{Regular,Medium,Bold}.ttf`: **new** (Apache 2.0).
- Design canvas with every screen: https://claude.ai/artifact/MVrkEBQ6zgyJ8tUGjqxL4A
- Earlier the same day, `firmware/latest-ui/` **new** (2.0): the Figma storyboard screens (home, Quick Help, Settings pages, fall check-in) on top of esp32W-models-upgraded 1.2, plus `ui_text.h` (anti-aliased 4-bit fonts) and the `call_request` reason in `Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py` (not deployed). 2.0 was flashed; 2.1 is not.

### 2026-12-09: Telegram alert shows Singapore time, not UTC
- The alert said "possible fall at 05:22" for a message sent at 13:22: `datetime.now()` gives the server's clock zone, which is UTC on Cloud Run.
- `basestation/voice/settings.py`: new `local_now()`, the time now at `dashboard.utc_offset_hours` in `config.yaml` (+8).
- `Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py` and `basestation/voice/demo.py`: the alert text uses `local_now()`.
- **Deployed** as revision `silverguard-voice-00015-vn2` (same staging-folder method as 00010). 4 vCPU / 4 GiB, env var names and public access unchanged; log shows "Warm-up took 12.8s"; `/health` returns ok. No real alert sent yet to confirm the time on Telegram.

### 2026-12-08: Plain `pytest` from the project root works
- `pytest.ini` (**new**): `testpaths = tests`. A bare `pytest` also collected `mic_test.py` (in `Melv-Codes/ESP32-SpeakerUSBVer/` and `firmware/FinalPrototype/`; pytest takes `*_test.py` as tests), which parses the command line on import and stopped the run. Now `pytest` = `pytest tests`: 168 passed.

### 2026-12-08: Recording tools: test firmware + laptop recorder (block 26)
- Decision (user): a separate test firmware for recordings, with buttons on the watch to run and redo trials, instead of switching the product sketch into recording mode.
- `firmware/silverguard-recorder/` (**new**): `silverguard-recorder.ino` 1.0 + copies of `esp32W-models-upgraded`'s 13 sensor/model headers + generated `protocol.h`, `trial_prompts.h` + `wifi_config.example.h`, `README.md`. Compiles (arduino-cli, ESP32S3 Dev Module, CDC on boot, Huge APP): 2,177,731 bytes (69%), globals 139,868 bytes (42%), no warnings. Not flashed.
- `evaluation/recorder/` (**new**): `protocol.json`, `make_firmware_files.py`, `__main__.py`, `link.py`, `parse.py`, `session.py`, `qc.py`, `server.py`, `index.html`, `split.py`, `system.py`, `__init__.py`. Standard library only.
- `tests/test_recorder.py` (**new**): 30 tests, all pass; whole suite 168 passed. Also run against a fake watch over TCP with the real program (hello, trial cut, check ok, both verdicts FALL, KEEP). Dashboard JavaScript syntax-checked with node.

### 2026-12-08: Longer stillness check after the spike
- `notebooks/fall/fall physics features/08_longer_after_window.ipynb`: **new**. Part 7's D with the confirmation's stillness measured over +1.5 s to +5 / 8 / 10 s (trained, GPU) and a 15–30 s rule-only what-if on Capture-24; same candidates in every comparison. **5 s: −10% Capture-24 false alarms (186 → 168 /day), recall same (passes); 8 s: +15%; 10 s: +28%; 15–30 s what-if ~200 /day.** Why: the fall datasets' volunteers get up (9% moving 1.5–3 s after the impact, 30% at 5–8 s), so keeping 99% of falls lets real arm movement through; the idea needs falls where the person stays down (own recordings). Also: the 99% confirmation rule costs a lot (out-of-fold picture ~69 /day at 90% recall vs 187); 1 /day not reached at any recall. `README.md` part 8, `results/08_*.csv`.

### 2026-12-08: Fall model trained with Capture-24 as "not a fall"
- `notebooks/fall/fall physics features/capture24.py`: **new**. Loads Capture-24, describes every 0.5 s window past 2.5 g once (8 stage 2 features, spike, turn, stillness after, activity level; cached in the git-ignored `processed/`), and replays the watch's 5 s lockout for any stage 2 model. Checked: identical to the part 6 simulator on 10 people, and the same 39,123 candidates over all 151. `.gitignore`: `processed/`.
- `notebooks/fall/fall physics features/07_capture24_hard_negatives.ipynb`: **new**. Capture-24 people split into the 5 folds; fall data filtered at 20 Hz like Capture-24; accel-only confirmation (P3 + score). Pre-set rule: fewer false alarms per day (95% range below 0) and recall at most 2 points lower. **A (fall data only) 215.6 /day, recall 92.1%; B (+ Capture-24 in stage 2) 203.1; C (+ in the confirmation too) 213.0, not clear; D (3-class stage 2: fall / active / other) 195.5 /day (−20.1, −27.2 to −13.1), recall 93.6% → D wins, but only −9%: ~196 false alarms a day is still not usable.** The inputs (2.5 s window + 3 s after) don't separate real-life arm spikes from falls at 90 % / 99 % recall. Datasets still distinguishable (AUC 0.83). Next: stillness 10–30 s after the spike, the 30 s activity level as context, a false-alarm target first. `README.md` part 7, `results/07_*.csv`. GPU only, 3.7 min run.


### 2026-12-07: Voice check-in results written to the fall's Firestore document
- `basestation/sync/firestore_events.py` (**new**): `FallLog` adds to `events/{boot-seq}` (the document the ingest service created for the fall): `checkins[]` (t, attempt, transcript, reply, used_fallback, latency_s, llm_s: the shape `metrics.py` expects), `steps[]` timeline lines ("Voice check-in 1: heard “…” → ok", "Asking again", "Caregiver alerted on Telegram (…)", "Telegram alert NOT sent …"), `alerted_at`, and `status: false_alarm` + `resolved_at` when the reply is ok. Only `update()`, never creates the document (the ingest service's duplicate check relies on `create()`); if the fall isn't there yet it retries every 5 s for 60 s. Writes run in a background thread (the watch's reply isn't delayed). Step timestamps are taken at call time, 1 ms apart, so the timeline keeps its order. Off with `FIRESTORE_LOG=0` or without the package/credentials. The event id must match `^[A-Za-z0-9]{1,16}-\d{1,10}$`.
- `Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py`: reads `event_id` on `/checkin` and `/alert`; writes each check-in (before the alert, so the timeline reads in order) and each Telegram attempt. Boot line "Firestore log: ON/OFF". The legacy Supabase logging is left as it was (off).
- `requirements.txt`: `google-cloud-firestore>=2.16` (the voice server's image installs this file). Same service account as the ingest service, which already has `roles/datastore.user`.
- `basestation/dashboard/data.py`: `event_from_doc` also returns the document's `checkins`; `FirestoreSource.load()` passes them on (was a hard-coded empty list), so "what they said" and the check-in rows can show.
- Firmware `esp32W-models-upgraded` (1.2): `sgstream::sendFall()` writes the fall's id (`boot_id-seq`) into `cv_event_id`; `/checkin` and `/alert` send it as `event_id`. Compiles (2,175,779 bytes), no warnings.
- `tests/test_firestore_events.py` (**new**, fake Firestore): ok → false_alarm, retry → alert keeps it open, alert not sent, waits for a late fall, gives up without creating, bad ids write nothing, dashboard reads the check-ins back. 7 pass; all 177 tests pass.
- **Deployed:** voice server `silverguard-voice-00014-bt5` (boot log "Firestore log: ON", warm-up 12.3 s); dashboard `silverguard-dashboard-00002-4qx` via `basestation/dashboard/deploy.ps1`. **Flashed** the watch (COM8, hash verified). Waiting for a fall test.

### 2026-12-07: Watch runs the voice check-in with the Cloud Run voice server (watch 1.2 + /alert)
- Decisions (user): the watch **always** uses the cloud voice server (the laptop bridge only watches); NEED HELP / countdown / failed check-in alert through a new `/alert` endpoint.
- `firmware/esp32W-models-upgraded/esp32W-models-upgraded.ino` 1.2, lines marked `CLOUD VOICE:`: after a fall, `loop()` runs `cloudCheckIn()`: `GET /prompt/question` → speaker, `POST /checkin` streaming 7 s of ES7210 mic → play the reply, retry once if `X-Next: retry`. Taps checked throughout (I'M OK cuts the upload off; NEED HELP escalates). ok → resume; help / no reply → "ALERT SENT!" (the server alerted). Server unreachable → old 30 s countdown. `escalateHelp()` now calls `POST /alert` (`help_button` / `no_answer` / `checkin_failed`); on failure retries every 15 s. First request waits up to 45 s (cold start). Prints free heap before each check-in. During an alarm the watch refuses the laptop's `P`/`L`. `# voice: cloud` line in the header and before every fall line. Enum types replaced by `int` (Arduino's generated prototypes sit above the enums). Compiles: 2,175,111 bytes (69%), no warnings.
- `stream_config.h` (local, git-ignored) and `stream_config.example.h`: `VOICE_HOST`. README: new "Voice check-in on the cloud" section.
- `Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py`: `POST /alert?device_id=&reason=&score=` → Telegram, header `X-Alert: sent | cooldown | not_sent`; 30 s cooldown per device, started only by an alert that really went out (also by a check-in alert). `/checkin` cut off by the watch (fewer bytes than Content-Length, or a reset) is dropped with no alert. Handler `timeout = 60` s. `send_caregiver_alert` returns whether it sent. Tested locally with Telegram and Claude off: bad reason 400, alert, cooldown, other device, cut-off upload dropped; cooldown re-tested with a fake Telegram (failed alert can be retried).
- `basestation/voice/watch_bridge.py`: on a `# voice: cloud` line it stops running its own check-in on fall lines (prints a note at most once a minute). 30 related tests pass.
- **Deployed** the voice server (`silverguard-voice-00013-56p`, 4 vCPU / 4 GiB kept; `/alert` with a bad reason → 400) and **flashed** 1.2 (self-tests PASS, `# voice: cloud check-in on ...` at boot). Note: Cloud Run's front end answers 411 to a POST without `Content-Length`; the watch always sends one.
- **Fall test 1 (16:10, USB unplugged):** fall detected and streamed, but no request reached the voice server; the alarm ended before the log could be read (probably the touchscreen pressed by the bed = I'M OK).
- **Fall test 2 (16:15, USB in):** fall detected (0.93) and streamed; check-in **failed to connect**: `free heap 55792, largest block 31732`, one second after the fall was queued for the ingest stream (its TLS handshake was using the memory). Countdown took over; at 16:15:54 `/alert checkin_failed -> sent`, server log `Telegram: SENT`. So the fallback works; the watch has room for one TLS handshake at a time.
- **Fix (flashed):** `silverguard_stream.h` gets `idle()` and `hold(bool)` (the network task closes its TLS and stops sending while held; messages keep queueing). The sketch's `cloudCheckIn()` and `cvSendAlert()` wait for the stream to finish sending (the fall reaches the dashboard first, max 6 s), hold it, do their HTTPS, release it. `cvConnect()` tries 3 times, 1 s apart, printing the heap. Boot line now says "30 s activity level changes". Compiles: 2,175,683 bytes.
- **Fall test 3 (16:22, USB in): works end to end.** Fall 16:22:56 → check-in started with `free heap 105696, largest block 40948` (stream paused) → question played 10.0 s → listening 7 s → server heard "I am okay, i'm fine." (en) → `reply=ok next=done` (server 7.5 s) → "ok" played → resumed monitoring. Whole check-in 32.1 s from the fall. No alert. Held messages went out after release (`posted` 3 → 5, `failed=0`).
- **Found: the mic is quiet.** Server saw `rms=0.0054 peak=0.076` for clear speech, just above the server's silence threshold (`silence_rms: 0.005`), so softer speech could be treated as no reply. Next: raise `ES7210_MIC_GAIN` on the watch (or lower `silence_rms`).
- Noted, not fixed: the Telegram message's time comes from `datetime.now()` on Cloud Run, which is UTC, not Singapore time.

### 2026-12-07: Stream sends the 30 s activity level instead of still/moving (watch 1.1 + ingest server)
- Decision (user): the dashboard stream drops still/moving and uses the 30 s XGBoost + HMM levels. Still/moving stays on the watch screen only. The stream sends the level **as the screen shows it** (sleep folded into sedentary while `SHOW_SLEEP` is 0), plus a `trusted` flag (`activityTrusted()`: calibrated and `AXES_DONE`).
- `firmware/esp32W-models-upgraded/silverguard_stream.h`: `onHar()` replaced by `onLevel(level, trusted)`, queued only when the level or flag changes (no debounce: 30 s windows, HMM-smoothed). States `sleep` / `sedentary` / `light` / `mvpa`; activity and heartbeat messages carry `"trusted"`. This copy now differs from the ones in `streaming/firmware/` and `Esp32Watch_NewModel/` (still still/moving).
- `esp32W-models-upgraded.ino`: 1.1. `onHar` call removed from `runModels`; `onLevel` called in `reportActivity` after the sleep folding; `STREAM_DETECTOR` = `sg_xgb_hmm_30s_esp32watch_v1.1`. `stream_config.example.h`: dropped `STREAM_CONFIRM_WINDOWS`. README streaming section updated.
- `streaming/server/main.py`: accepts the four levels and an optional `trusted` (stored on the transition and as `state_trusted` on the device). Still/moving **still accepted**: older firmware attaches it to falls and heartbeats, so refusing it would make the server drop their fall events. `streaming/tests/test_ingest.py`: 7 new tests; 39 pass.
- Dashboard: no change needed, `basestation/dashboard/data.py` already maps sleep / sedentary / light / mvpa.
- Firmware **compiles** (arduino-cli, ESP32S3 Dev Module, USB CDC on boot, Huge APP): 2,154,735 bytes (68%), globals 42%, no errors or warnings from the changed code. **Flashed** to the watch on COM8 with arduino-cli (hash verified). First 75 s on serial: `# stream: activity level -> sedentary (not trusted yet)` after the first 30 s window, `posted` 0 → 2, `failed=0`. Firestore `devices/watch-01`: `state` sedentary, `state_trusted` false, `heartbeat_state` sedentary, new `boot_id`.
- Ingest server **deployed** as `silverguard-ingest-00002-xdp` (DEVICE_KEYS, 1 vCPU / 512 MiB unchanged). Checked live with a wrong key, so nothing was written: `sedentary`, `mvpa`, `still` pass validation (401 on the key), `running` is refused (422). `/health` ok.

### 2026-12-07: Voice server moved to 4 vCPU
- Cloud Run setting only (no code change): `silverguard-voice` from 2 to 4 vCPU, memory still 4 GiB, revision `silverguard-voice-00012-nkh`. faster-whisper uses 4 CPU threads by default, which now matches.
- Same fake-watch test ("Yes, I'm okay. I'm fine.", 3 runs): server time **8.3 s, 6.0 s, 5.9 s** (was 11.7 s, 10.0 s on 2 vCPU). All heard correctly, `ok`, no alert. Warm-up at startup unchanged (12.8 s). Costs about twice as much CPU per second of use.

### 2026-12-07: Voice server loads Whisper before opening its port; fake-watch test on Cloud Run
- `Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py`: `main()` now runs `_warmup()` (make the 3 spoken clips, load Whisper) *before* opening the port, and prints how long it took. Before, it opened the port first and warmed up in a background thread: on Cloud Run that thread stalled for lack of CPU between requests, and a check-in arriving mid-warm-up could crash on a half-made clip (3 crashes in the logs). Cloud Run now sends no check-in until Whisper is loaded.
- Checked locally (warm-up 3.8 s, then port opens, `/health` ok) and **deployed** as revision `silverguard-voice-00011-24b`: log shows "Warm-up took 12.4s" before "listening"; whole cold start (instance start → ready) about 30 s, down from the 126 s check-in on 4 Dec.
- Fake-watch test (`test_wifi_server.py` with an edge-tts WAV, "Yes, I'm okay. I'm fine.", 4.3 s): heard correctly, `X-Reply=ok`, `X-Next=done`, no alert. Server time **11.7 s** (first check-in), **10.0 s** (second). The audio was sent in one go, so recording time is not in these numbers.
- Same clip timed step by step on the laptop: Whisper (`small`, CPU, beam 1) 6.5–7.4 s, Claude 1.3–1.5 s. So Whisper is most of the 10 s; options: 4 vCPU, a faster model, or a cloud STT.

### 2026-12-07: Whisper model built into the voice server's Docker image
- `Melv-Codes/ESP32-SpeakerWiFiVer/Dockerfile`: at build time it reads `stt_model` from `basestation/config.yaml` and downloads that Whisper model into the image (`HF_HOME=/app/hf_cache`). `HF_HUB_OFFLINE=1` at run time, so the server loads the model from disk and never contacts Hugging Face. Why: Cloud Run logs showed a 126 s check-in after the server had been idle (cold start), mostly from downloading the model on startup. Only `config.yaml` is copied before the download, so code changes reuse the cached layer; changing `stt_model` rebuilds it. The image grows by ~480 MB for `small`.
- Checked locally: the build command runs, and `small` loads with `HF_HUB_OFFLINE=1` in 4.8 s.
- **Deployed** as revision `silverguard-voice-00010-vc7`, from a staging folder holding only the Dockerfile (at its root), `requirements.txt`, `basestation/` and `wifi_server.py`. The whole repo is too large for `--source .`, and the Dockerfile is not at the repo root. Cloud Build log shows `Downloading Whisper model: small -> /app/hf_cache/...`. CPU, memory, env var names (ANTHROPIC_API_KEY, TELEGRAM_*) and public access unchanged; `/health` returns ok. The local `basestation/voice/audio_cache/` went into the image too, so the three spoken clips were ready in 0.1 s at startup.
- Seen after deploy: the log stops at "loading Whisper STT model..." with no error. Cloud Run gives almost no CPU between requests, so the background load stalls until a check-in arrives. Not fixed: load Whisper before opening the port, or deploy with `--no-cpu-throttling`.
- Found while checking (not fixed): `silverguard-voice` *is* deployed (2 vCPU, 4 GiB, public `allUsers`), unlike what `context.md` says; it crashed 3 times serving `/prompt/question` during startup (clip not yet made); the watch reboots without alerting if the check-in fails; check-ins are not saved (`Online dashboard: OFF`).

### 2026-12-06: Prototype 5 replaced: day dial → questions
- `basestation/dashboard/mockup/p5_day_dial.html`: **deleted**. The 24 h clock ring was too hard to read: you had to work out times from angles.
- `basestation/dashboard/mockup/p5_questions.html`: **new**. No charts. The page is the questions a caregiver asks, each answered with a big Yes / No / Not sure and one sentence: is she okay right now (with the alert buttons), has anyone else been told (Kevin's countdown), is the watch working, did she sleep, is she moving as usual, any alerts this week (list folded). The Call button stays at the bottom of the screen and turns red during an alert. Checked with `node --check` and a headless Chrome screenshot.
- Noted: `v1_engineer.html` and `caregiver_review.md` are no longer in `mockup/` and not in git (the folder is untracked). Not removed in this session.

### 2026-12-06: Five dashboard prototypes to compare with final.html
Five different layouts for the caregiver dashboard, made to put side by side with `final.html` and test with caregivers. No research yet. Each is one self-contained HTML file using the same sample data (Mdm Lim, the 2:31 pm fall, Kevin as the next contact). Each has the same mockup-only bar to switch between the four states: needs you / handling / all well / watch not sending.
- `basestation/dashboard/mockup/p1_glance.html`: **new**. Phone only. The whole screen is the status: the page colour, one sentence and the main button change with her state. Three small tiles (moving today, last night, watch). Alerts, 24 h bar and who gets alerts are folded below.
- `basestation/dashboard/mockup/p2_story.html`: **new**. Her day as a journal, newest first, in plain sentences ("Out for a walk, about 1 h 10 min"). An open alert is pinned to the top with its steps and buttons. Serif reading type.
- `basestation/dashboard/mockup/p3_app_tabs.html`: **new**. A phone app with four tabs along the bottom: Home, Day, Alerts, Watch. A fall alert or a silent watch takes over the full screen like an incoming call. It can be dismissed to a banner. It also has a "Send a message" button that doesn't exist in the system (a voice message to the watch), there as an idea to test.
- `basestation/dashboard/mockup/p4_care_circle.html`: **new**. For a family that shares the caring. During an alert it shows live, for each person, whether they've seen it, taken it or are still waiting. It also has a weekly on-call rota and one shared family notes thread where alert outcomes are posted automatically. Two columns on a laptop.
- `basestation/dashboard/mockup/p5_day_dial.html`: **new**. Dark, for night-time alerts. The last 24 h drawn as a clock ring (midnight at the top) with asleep / resting / moving arcs, alert pins, a "now" hand and the status in the middle. Her week is shown as seven small dials.
- Checked: each script passes `node --check`, and each page was rendered in headless Chrome and looked at. Fixed doubled quote marks on `<q>` (`quotes:none`).

### 2026-12-06: Caregiver dashboard mockup (engineer draft → caregiver review → final)
- `basestation/dashboard/mockup/v1_engineer.html`: **new**. First draft written as a BME engineer: device header (fw, boot_id, RSSI, V<sub>bat</sub>), fall event with model score / peak g / wrist turn, ENMO / sedentary / MVPA / sleep tiles, 4-level activity chart, SMV trace with stage checks, event log, system-performance table. Kept for comparison.
- `basestation/dashboard/mockup/caregiver_review.md`: **new**. Review of v1 from the point of view of the daughter, on her phone, at three moments (lunchtime check, fall alert, doctor visit): 15 findings, 7 high (no "is she okay?" answer, jargon, no Call button, nobody knows who else was told, unreadable on a phone), plus what to keep and a change table.
- `basestation/dashboard/mockup/final.html`: **new**. Rebuilt from the review: plain-language status at the top with freshness, alert told as a story with Call / "I'm handling it" / "false alarm" buttons and an escalation countdown, watch card (on wrist, battery hours, Wi-Fi), "today vs her usual" ranges, 3-level 24 h timeline, alerts with translated Mandarin replies and notes, 7-day chart for doctor visits, "who gets alerts", an honest limits note; scores, g and logs moved under "Technical details". Phone-first (one column, 16 px+ text, 50 px buttons). A mockup-only bar switches between the four states (needs you / handling / all well / watch not sending). Sample data only. Items not built yet in the real system and shown as the target: battery reporting, inactivity alert, escalation to a second contact, personal "usual" ranges, notes, doctor summary.

### 2026-12-06: False alarms in real life (Capture-24)
- `notebooks/fall/fall physics features/06_capture24_false_alarms.ipynb`: **new**. Final models trained on the 38 fall-dataset people (GPU), run on Capture-24 (151 people, 2,510 h of normal wear, no falls) with a fast copy of the watch simulator (identical to the original on 300 recordings). **Today's design: 236 false alarms per 24 h of wear (9.8 /h); P3 + score (accel only): 233 /day; P4 + score: 50 /day but not trustworthy (no gyro in Capture-24, its gyro inputs missing).** Every person gets some. ~30 /h in light and vigorous activity, 6 /h sitting, <1 /h asleep. Real wrists pass 2.5 g ~26 times an hour (cache low-passed at 20 Hz, so not an artifact). **The pipeline is not usable in real life as tuned on the fall datasets.** Next: hard-negative training with Capture-24, longer after-fall stillness check, a false-alarm target. `README.md` part 6, `results/06_*.csv`.

### 2026-12-06: Recall of the latest fall pipeline (P4 + score)
- `notebooks/fall/fall physics features/05_recall_check.ipynb`: **new**. The exported recipe, nested 5-fold CV by person on all 38 people (GPU). **P4 + score: 809/873 falls, recall 92.7% (89.1–95.6%)** vs today's design 785/873 (89.9%); paired +2.7 points (+1.2 to +4.1), real; FallAllD +4.4, WEDA +0.3. False alarms 46.2 vs 44.8 /h (change not clear). The 64 missed falls: 19 impact under 2.5 g, 20 stage 2, 16 lockout (12 on WEDA), 9 confirmation. Hardest: FallAllD A130 / A135 / A127, WEDA F08 (sideways from sitting, 84%). `README.md` part 5, `results/05_*.csv`.

### 2026-12-06: notebooks/ split into fall/ and adl/
- Moved (folder names unchanged): `notebooks/fall/` = `fall model`, `falling-DL`, `testing for gyro`, `fall physics features`, `fall gridsearch`, `update_since_wed_4nov.ipynb`; `notebooks/adl/` = `Model based of UCI DataSet`, `Developing stronger movement classifier`, `still-moving-DL` (with its git-ignored `.venv-tf`, checked working after the move).
- Paths fixed for the extra level: `../../data` → `../../../data` and `../../firmware` → `../../../firmware` in code and notebooks; `HERE.parents[1]` → `[2]` (`eda_features.py`, `feature_sets.py`), `test_watch_recording.py`; fall → ADL links (`export_models_to_c.py`'s HAR forest, the `.venv-tf` mentions). Every `notebooks/<folder>` mention in `context.md`, `progress.md`, `firmware/`, `streaming/`, `tests/` updated (line endings kept). `Melv-Codes/` and `espwatch/` (groupmates' folders, comments only) left as they were.
- Checked from the new places: FallAllD, WEDA-FALL, the HAR forest, the merged gyro-study data, firmware folders and the UCI test list all resolve; the study modules import.
- `notebooks/README.md`: **new**, what's where and how to run it. `context.md`: repo layout shows `fall/` and `adl/`.

### 2026-12-06: Upgraded fall pipeline on the watch, shadow mode (`firmware/esp32W-models-upgraded/`)
- `firmware/esp32W-models-upgraded/`: **new** sketch = copy of `Esp32Watch_NewModel` 0.9 (`.ino` renamed `esp32W-models-upgraded.ino`, version 1.0) + the "P4 + score" pipeline from part 4 in **shadow mode** (`FALL_V2_SHADOW 1`): today's pipeline still raises every alarm; V2 (XGBoost stage 2 on axes clipped to ±4 g → XGBoost confirmation at +3.0 s on the stage 2 score, wrist turn, stillness after, impact momentum, gyro-tracked downward speed / drop, rotation after) prints its verdict next to today's. Today's alarm waits up to 0.5 s for V2 when both see the same spike (sampling stops at the check-in); its decision never changes. Gyro history ring added; `# status_v2` line every minute; `# V2 EVENT` lines in RAW_STREAM mode.
- Gyro sign measured during the calibration: the watch follows "up" with both signs through the turns between positions (also while the voice prompts and beeps play) and keeps the sign that lands on the next position; a **7th step (face up again)** adds a third 90-degree turn (3 of the 5 original turns are 180-degree flips, which can't tell). Needs 2 agreeing turns; saved as `gsign` with the calibration.
- `fall_v2.h`: **new**, hand-written plain C (tree walker with XGBoost's missing branch, physics features, gyro tracking, sign vote). `fall_v2_model.h`, `fall_v2_test_vectors.h`: **new**, generated; boot self-test `fv2_self_test()`. `README.md`: new top section.
- `notebooks/fall/fall physics features/export_upgraded_models.py`: **new**. Trains both models on all 38 people on the GPU (stage 2: 200 trees depth 4, 5,486 nodes, threshold 0.2016; confirmation: 100 trees depth 3, 1,274 nodes, keep-99% threshold 0.0306; scores out-of-fold), writes the C headers, compiles `fall_v2.h` on the laptop with zig cc (no warnings) and compares with Python: stage 2 probability gap 1.2e-7 on 7,635 windows; on 1,641 candidates worst feature error 1.7e-3, **no decision differs**. CV sanity on all 38 people: today 785/873 falls at 44.8 /h, P4 + score 810/873 at 43.5 /h. Found and fixed a float precision bug in the stillness feature (one-pass std → two-pass). `.gitignore`: `export/` (laptop test build).
- **Compiles** for the ESP32-S3 (arduino-cli, ESP32 core 3.3.13, Huge APP): 2,154,591 bytes (68% of flash), 139,580 bytes of RAM (42%). Only warnings are the old `volatile ++` ones from the original sketch; none from the new code. Not yet flashed or run on the watch.

### 2026-12-06: Fall physics features, part 4: stacking (CV only)
- `notebooks/fall/fall physics features/04_stacking_cv.ipynb`: **new**. The confirmation model also gets the out-of-fold stage 2 score (GPU, same setup as part 2). After stage 3, P2 + score: 615/690 falls, 28.1 false alarms/h (−35%), passes the rule in CV by 0.3 points. **Instead of stage 3, P4 + score: 646/690 falls (+3.8 points) at 41.8 /h (−4%, today 43.5)**, the most promising design. CV only; to confirm on own recordings with a recall-first rule. `README.md` part 4, `results/04_*.csv`.

### 2026-12-06: progress.md overview updated
- `progress.md`: Part A rows 22–24 and Part B blocks 22–24 (gyro study, physics features, grid search); last-change date.

### 2026-12-06: Grid search of the stage 2 model (XGBoost, GPU)
- `notebooks/fall/fall gridsearch/01_xgb_gridsearch.ipynb`: **new**. 96 XGBoost settings (trees, depth, learning rate, min_child_weight), 4-fold CV by person on the 31 training people, then the top 5 through the whole pipeline. Best on windows: 100 trees, depth 6, lr 0.05 (102 → 94 false alarms/h, −8%), but **no gain in the pipeline** (43.5 → 43.0 /h, range −2.0 to +1.2) → **no setting adopted**. Only models under ~1,000 nodes are clearly worse. `README.md`, `.gitignore`, `results/01_*.csv`: **new**.
- `notebooks/fall/testing for gyro/gyro_common.py`: `fit_xgb`, `train_for_fold` and `cv_events` take an optional `params` (XGBoost settings).

### 2026-12-06: Fall physics features, part 3: confirmatory test on the 7 test people
- `notebooks/fall/fall physics features/03_confirmatory_test.ipynb`: **new**. Pipeline, threshold (keep 99.5%) and pass rule fixed before the run; models trained on the 31 training people only (GPU). **P2 (accel + gyro physics) fails:** false alarms 37.7 → 23.5 /h (−38%, 95% range −52% to −21%) but falls caught 154 → 150 of 183 (−2.2 points; ≤1 allowed). P1 (accel only, secondary): −22% false alarms, −0.5 points. The test people are now used. No physics stage goes on the watch yet; next decider is our own recordings.
- `notebooks/fall/fall physics features/README.md`: part 3 results; `results/03_*.csv`: **new**.

### 2026-12-06: Fall physics features, part 2: as a confirmation model in the pipeline
- `notebooks/fall/fall physics features/02_physics_in_pipeline.ipynb`: **new**. XGBoost confirmation model (GPU) on the physics features, 4-fold CV by person, threshold keeps 99% of falls reaching it, pass rule set before the run. After stage 3: **P1 accel physics −33% false alarms (43.5 → 29.1 /h), P2 with gyro −40% (→ 26.3 /h)**, on both datasets, but falls caught −1.2 / −1.01 points, so **both fail the ≤1-point rule (P2 by one fall)**. Instead of stage 3 (P3/P4): 29–30 of 31 quiet falls won back (+3.6–3.9 points) but +12–19% false alarms. `moving_frac` carries most of each decision. Next: stricter keep level fixed in advance, one run on the 7 test people.
- `notebooks/fall/fall physics features/README.md`: part 2 results; `results/02_*.csv`: **new**.
- Artifact "SilverGuard Fall Stages" (claude.ai, private): flowchart of the watch's three stages.

### 2026-12-06: Fall physics features, part 1 (look, no training on them)
- `notebooks/fall/fall physics features/00_three_stages_explained.ipynb`: **new**. Plots the watch's three stages on four real candidates (fall caught, quiet fall lost at stage 3, daily activity stopped at stage 3, older person clapping that gets through), and a stage-by-stage chart of falls caught and false alarms per hour (spike alone 93.9% / 125 per h → + model 94.3% / 67 → + wrist turned 89.9% / 44). Nothing trained.
- `notebooks/fall/fall physics features/`: **new** folder. `physics_features.py`: 12 axis-free features per candidate (descent: dip, weightless speed, downward speed and drop height with "up" fixed or gyro-tracked; impact: momentum change; after: stillness; before: activity). `README.md`, `.gitignore`.
- `notebooks/fall/fall physics features/01_physics_features_eda.ipynb`: **new**. The gyro tracks "up" through a fall (error 18–27° vs 69–80° untracked; gyro sign FallAllD −1, WEDA +1). WEDA falls from walking reach 3.2 m/s and 0.8 m (physics predicted 3–4 m/s). Against the false alarms that get through all three stages: stillness after, momentum change at impact and gyro-tracked downward speed each reach AUC 0.7–0.85; the accel-only descent features are weak; `before_std_g` dropped (flips between datasets). Quiet falls lost to stage 3: 8/31 at best.
- `notebooks/fall/testing for gyro/gyro_common.py`: added `require_gpu()` and `cv_events()` (the CV candidate events, shared).
- `notebooks/fall/fall physics features/results/`: candidate features and separation table.

### 2026-12-06: Gyro study, part 3 and conclusion: stay accelerometer-only
- `notebooks/fall/testing for gyro/gyro_common.py`: added the GPU training helpers (`fit_xgb`, `train_for_fold`) and a stages 1–3 watch simulator that also passes gyro windows to the model (`candidates`, `stage3_pass`, `event_counts`; same rules as `falling-DL/pipeline.py`).
- `notebooks/fall/testing for gyro/03_full_pipeline.ipynb`: **new**. Accel vs accel + gyro through stages 1–3, counted as events. After stage 3, accel + gyro has **~10% fewer false alarms** (−4.3 /h, 95% range −6.3 to −2.2) with no falls lost, but clearly only on FallAllD (−14%), not on WEDA-FALL (ranges cross 0). Gyro and stage 3 remove mostly different false alarms (38% overlap). The gyro can't rescue the 31 falls stage 3 loses (they rotate less than the false alarms).
- `notebooks/fall/testing for gyro/README.md`: **new**, the study's conclusion: keep the watch accel-only; re-test accel + gyro on own recordings.
- `notebooks/fall/testing for gyro/results/03_*.csv`: **new**.
- `context.md`: §5 gyro conclusion added; session log line for 2026-12-06.

### 2026-12-05: Gyro study, part 2: gyro only vs accel only vs both
- `notebooks/fall/testing for gyro/gyro_common.py`: **new**. Loads the merged data, cuts 2.5 s windows, makes 8 accel + 8 gyro magnitude features (adds `gm_energy`, `gm_tail_std`), threshold helper.
- `notebooks/fall/testing for gyro/02_gyro_vs_accel.ipynb`: **new**. XGBoost on the GPU (stage 4 settings), 4-fold CV by person on the 31 training people, the watch's 90%-recall threshold rule from inner CV. **Gyro only is worse:** about the same falls caught, but 2.7× the false alarms alone and 1.3× after the 2.5 g spike. **Accel + gyro vs accel only:** about 20% fewer false alarms after the spike (−23 /h per window, 95% range −32 to −16) with no falls lost. Test people not used. Next: check whether the gain survives stage 3 (wrist turned).
- `notebooks/fall/testing for gyro/results/02_*.csv`: **new**, summary, paired differences and per-person counts.

### 2026-12-05: Gyro study, part 1: FallAllD + WEDA-FALL matched, merged and split by person
- `notebooks/fall/testing for gyro/`: **new** folder for testing whether the gyro (and later physics features) helps the fall model.
- `notebooks/fall/testing for gyro/01_match_merge_split.ipynb`: **new**. Both datasets at 50 Hz (FallAllD 238 Hz → 50 Hz; WEDA-FALL bursty rows → even grid), units checked (still wrist 1.0 g, still gyro ≈ 0), accel clipped to ±4 g in both (WEDA's range), same 44 feature columns. Found the **axes don't match** (gravity mostly on x in FallAllD, z in WEDA), so only axis-free features are used from here. Merged: 3,484 recordings, 38 people, 873 falls, 13.3 h of daily activity. Split by person: 7 test people put aside, 31 in 4 folds. Nothing trained.
- `notebooks/fall/testing for gyro/person_split.csv`: **new**, the fixed person → fold table.
- `notebooks/fall/testing for gyro/.gitignore`: **new**, keeps the `processed/` cache out of git.

### 2026-12-05: 0.9 flashed, watch streaming to the cloud confirmed
- User flashed 0.9. Watch log: `# cloud: posted=3 → 5, failed=1, waiting=0, wifi=up` over ~75 s (the one failure was most likely the first connection after boot, then retried). Ingest log: `/ingest` 200, 0.04–0.08 s. Firestore `devices/watch-01`: `last_seen` 6 s before the check, state `still`, new `boot_id` `cafc2543` (the 25 Nov C3 record replaced).
- Battery was 4–5%; the new boot id with seq 0 suggests a reboot (low battery or the replug). Recheck once charged.
- Still to do: rotate the device key (`deploy.ps1 -NewKey`), send the 30 s activity levels (needs a team-agreed server change).

### 2026-12-05: Why the dashboard showed no live watch data; 0.9 built
- **Found:** the dashboard wasn't showing the watch because **the watch was still running 0.8**, which has no cloud code, so nothing was ever sent. Its USB log (2026-12-04): `# firmware: Esp32Watch NewModel 0.8`, no `# cloud:` line; Wi-Fi `Syafiq` connected (172.20.10.13), self-test all PASS, `dropped` 0–1. Likely cause: the Arduino IDE had the sketch open from before the 0.9 edits and uploaded its old copy. **Close the sketch's tab in the IDE (or reopen it) before uploading**, so the IDE doesn't upload or auto-save the old version.
- **Checked, all fine:** the ingest service answers (`/health` 200) at the URL in `stream_config.h`; the watch's device key matches Secret Manager (compared without printing); no `/ingest` request from the watch in the server logs (the last ones were the ESP32-C3 test, 2026-11-25), which is also why Firestore's `devices/watch-01` and the dashboard still show 25 Nov.
- **0.9 built** with arduino-cli (esp32 core 3.3.13, ESP32S3 Dev Module, USB CDC on boot, Huge APP): 2,036,619 bytes (64%), globals 130,412 bytes (39%). Upload to COM8 failed: the watch had been unplugged. **Next:** plug in, upload 0.9, check `# firmware: ... 0.9`, `# cloud: streaming to ...` and `# cloud: posted=..` rising, then `devices/watch-01` `last_seen` on the dashboard.
- Tests: `pytest tests` 131 passed, `pytest streaming/tests` 32 passed.
- Commit: everything uncommitted from 2026-12-04 (dashboard on Firestore + Cloud Run, watch 0.8 home screen + I'M OK cancel, cloud streaming 0.9) committed and pushed together.

### 2026-12-04: Cloud streaming in the watch firmware (Esp32Watch_NewModel 0.9)
- `firmware/Esp32Watch_NewModel/Esp32Watch_NewModel.ino` → 0.9: the watch POSTs still/moving changes (held 3 s), confirmed falls and a 60 s heartbeat to the Cloud Run ingest service whenever Wi-Fi is up, with or without the laptop bridge. New switch `CLOUD_STREAM` (1); on only when `stream_config.h` exists (`HAS_CLOUD`). Hooks marked `CLOUD:`: `sgstream::begin()` after the sketch's Wi-Fi start, `onHar(har)` in `runModels`, `sendFall(...)` on a confirmed fall, and a `# cloud: posted=.. failed=.. dropped=.. waiting=.. wifi=..` line with the 10 s status. Detector names `har_rf_esp32watch_v0.9`, `fall_rf30_accel_esp32watch_v0.9`.
- `firmware/Esp32Watch_NewModel/silverguard_stream.h`: **new**, copy of the streaming header. `stream_config.example.h`: **new** (URL + device key only; Wi-Fi comes from `wifi_config.h`). `stream_config.h` created locally from `streaming/firmware/watch_streaming/stream_config.h` (git-ignored).
- `streaming/firmware/{watch_streaming,stream_demo}/silverguard_stream.h`: two opt-in switches, still identical in all three folders: `STREAM_SKETCH_WIFI` (share the sketch's Wi-Fi, skip `WiFi.begin` and the C3 TX-power fix) and `STREAM_TASK_CORE` (pin the network task; the watch uses core 0, away from the 50 Hz loop). Without them, behaviour on the ESP32-C3 is unchanged.
- `.gitignore`: `**/stream_config.h` (it was only ignored under `streaming/`).
- `firmware/Esp32Watch_NewModel/README.md`: "Cloud streaming" section, files table, setup step.
- Not sent yet: the 30 s activity levels (the ingest server only accepts still/moving; needs a team-agreed format change), check-ins, battery. Device key still the one seen in a screenshot: rotate with `deploy.ps1 -NewKey`.

### 2026-12-04: Watch home screen (time, battery) and I'M OK stops the voice check-in
- `firmware/Esp32Watch_NewModel/Esp32Watch_NewModel.ino` → 0.8: new home screen (clock + date, battery icon and %, link dot, Still / Moving card with the 30 s level), redrawn piece by piece so sampling isn't held up. Time from Wi-Fi (NTP, `TIME_ZONE` SGT-8), saved in the PCF85063 clock chip. I'M OK (screen or BOOT) during the laptop's check-in: the watch answers play / record with 0x18 and `Q` with 0x18 / 0x06; taps are also caught mid-play and mid-recording; `r` clears it. Compiles (1.86 MB, 59%); not yet run on the watch.
- `basestation/voice/esp32_audio.py`: `CANCELLED`, `STILL_ON`, `CheckInCancelled`, `user_said_ok_on_watch()`; play / record raise `CheckInCancelled` on 0x18.
- `basestation/voice/speak.py`: lets `CheckInCancelled` through (no offline-voice fallback).
- `basestation/voice/demo.py`: `handle_event(..., user_said_ok=)`; a cancel at any point → `no_alert_watch_ok`, event marked false alarm, step "They tapped I'M OK on the watch". Asks the watch before every alert. A tap during the alert line keeps the alert.
- `basestation/voice/watch_bridge.py`: passes `esp32_audio.user_said_ok_on_watch`.
- `tests/test_watch_ok_cancel.py`: 9 tests. 131 passing.
- Screen fix: the sketch's `__has_include` guard meant the Arduino tools never added GFX Library for Arduino, so the screen was always compiled out (black screen). Now a plain `#include`. Installed GFX Library for Arduino 1.7.0 in the IDE's libraries folder. Flashed (1.93 MB): the boot log no longer has the "install GFX" note.
- `firmware/Esp32Watch_NewModel/README.md`: new section "Home screen and I'M OK".


### 2026-12-04: Dashboard reads Firestore and is deployed on Cloud Run
- `basestation/dashboard/data.py`: `SupabaseSource` replaced by `FirestoreSource` (devices, transitions, events; the buttons write status, timestamps and a step back to the event).
- `basestation/dashboard/app.py`: settings also come from environment variables (`FIRESTORE_PROJECT`, `DASHBOARD_PASSWORD`, `DEVICE_ID`); live mode when `FIRESTORE_PROJECT` is set. Open events older than 5 min with no check-in say "still open" instead of "checking in now"; older events show their date.
- `basestation/dashboard/metrics.py`: `fmt_event_time` shows "24 Nov 12:29" for events a week or more old.
- `basestation/dashboard/requirements.txt`: supabase → google-cloud-firestore. New `Dockerfile` and `deploy.ps1`.
- `basestation/config.yaml`: `dashboard.device_id: watch-01`; `dashboard.url` set to the Cloud Run link.
- `tests/test_dashboard.py`: Supabase test removed. New `tests/test_dashboard_firestore.py` (7 tests). 122 passing.
- Deployed: Cloud Run service `silverguard-dashboard` (asia-southeast1, max 1 instance, session affinity), password in Secret Manager.


### 2026-12-02: context.md brought up to date with the current watch
- `context.md`: it still described the ESP32-C3 + MPU-6050 watch, a 4-stage gyro fall pipeline and "speaker + mic: Not started". Now:
  - §1, §2: the watch is the Waveshare ESP32-S3-Touch-AMOLED-2.06 (QMI8658, ES8311 speaker, ES7210 mic).
  - §3: diagram updated; new bullets on how it runs today (laptop bridge over Wi-Fi) and which cloud parts exist (ingest live, voice server not deployed, dashboard on sample data).
  - §5: the current accel-only 3-stage pipeline (stage 4 behind `FALL_STAGE4`, off), the older 4-stage prototype, calibration, and activity model v2 running on the watch.
  - §10: current firmware folder; repo layout adds `streaming/` and `bridge_dashboard/`.
  - §12: status table and next steps rewritten; §13: session log line.
- No code changed.

### 2026-12-02: Sleeping hidden for now
- `firmware/Esp32Watch_NewModel/Esp32Watch_NewModel.ino`: new switch `SHOW_SLEEP` (default 0). The activity model's sleep answer is shown as **Resting** (sleep probability added to resting) on the screen, the 30 s summary (timeline, "Right now", "Resting, since boot" instead of "Sleep, since boot", the Model line with sleeping 0.00) and so on the bridge dashboard. Reason: sleep isn't reliable until the activity axes are set (a watch lying still looks asleep). The model itself is unchanged; `RAW_STREAM` `# EVENT ACTIVITY` lines keep its real 4-class answer. Compiles (58%). Not yet tested on the watch.
- `basestation/bridge_dashboard/index.html`: leaves out the Sleeping bar and legend entry when the watch reports no sleep. `__main__.py`: demo data no longer produces Sleeping.

### 2026-12-02: `firmware/Esp32Watch_NewModel/`: spoken calibration instructions
- `make_voice_prompts.py`: **new**. Makes 10 phrases with edge-tts (`en-SG-LunaNeural`, the check-in voice), trims them, resamples to 8 kHz (numpy FFT, no scipy) and writes `voice_prompts.h` (**new, generated**: ~37 s, 574 KB in flash).
- `Esp32Watch_NewModel.ino`: new switch `CAL_VOICE` (default 1) and `playPrompt()` (8 → 16 kHz by midpoints, BOOT stops it). `runCalibration()` says what to do at the start and before each of the 6 positions (before measuring, since the speaker shakes the watch), "same position as before, please turn the watch", "calibration saved"; `calibrationFailed()` says it failed. Beep after each position kept ("keep it still until it beeps"). Compiles: 1,843,307 bytes (58% of Huge APP), RAM unchanged. **Not yet tested on the watch.**
- `README.md`: calibration section and file table.

### 2026-12-02: Mic works on the Waveshare watch; faster recording over Wi-Fi
- ES7210 fix (entry below) **tested on the watch: the mic works.**
- `basestation/voice/esp32_audio.py`: `RECORD_CHUNK_SAMPLES` 4000 → 32000. The recording was very slow over Wi-Fi: 7 s was fetched as 28 requests of 0.25 s, each waiting a round trip, and the watch doesn't read the mic between requests (gaps in the audio). Now 4 requests of up to 2 s. Not yet re-tested on the watch.

### 2026-12-02: `firmware/Esp32Watch_NewModel/`: mic fix (ES7210)
- The watch's `m` mic test said **ALL ZEROS** (32000 frames, every sample 0 on both channels). Cause: on the ESP32-S3-Touch-AMOLED-2.06 the two mics go through an **ES7210** ADC (Waveshare docs), not the ES8311, and the sketch never set the ES7210 up, so nothing drove GPIO42.
- `Esp32Watch_NewModel.ino`: new `initES7210()` (finds it at 0x40–0x43; register sequence ported from Espressif's `esp_codec_dev` `es7210.c`: slave, 16 kHz, 16-bit standard I2S, MIC1 + MIC2, 30 dB), called from `initAudio()` after the ES8311; boot `# audio:` line reports it; `m` prints its registers; new `ES7210_MIC_GAIN` (default 10 = 30 dB). Compiles (1,254,899 bytes, 39% with Huge APP). **Not yet flashed/tested on the watch.**
- `README.md`: mic section explains the ES7210.

### 2026-12-02: Local test dashboard for watch_bridge
- `basestation/bridge_dashboard/`: **new**. A web page served by the bridge itself at `http://localhost:8765/` (this computer only; Python standard library, Server-Sent Events, nothing new to install). Shows: a **banner** when a fall is detected that follows the check-in step by step (asked → heard "…" → sorted as ok / needs help / no clear reply → Telegram → finished) and stays until dismissed; **Right now** (30 s activity level with the model's 4 probabilities, still/moving + peak g every 0.5 s, a 30-minute tape with fall marks); **What the LLM heard** (every reply, whatever it was sorted as, with Claude vs keyword backup and timings); **Activity log** (levels, still/moving changes, spikes, falls, rejected bumps, taps on the watch, filterable); **This session** counters (falls, rejects, check-ins, replies, alerts, battery, dropped samples); and the raw **watch console**.
  - `parse.py`: reads the lines all three watch sketches print (readable and `RAW_STREAM`).
  - `server.py`: `Hub` (event history for newly opened tabs, fan-out, session log to `data/raw/bridge_sessions/<time>.jsonl`, git-ignored because transcripts are personal) + the HTTP server.
  - `index.html`: the page. `__main__.py`: `python -m basestation.bridge_dashboard` plays made-up data to try it without a watch.
- `basestation/voice/watch_bridge.py`: starts the dashboard and feeds it every watch line, the check-in steps, the outcome and a lost watch. New flags `--dashboard-port`, `--no-browser`, `--no-dashboard`. If the port is taken the bridge still runs, without the dashboard.
- `basestation/voice/demo.py`: `handle_event` / `alert` take an optional `report(kind, **data)` callback (checkin_start, attempt, llm, checkin_error, telegram). Default does nothing, so `demo.py` behaves as before.
- `tests/test_bridge_dashboard.py`: **new**, 18 tests (parser on the firmware's exact lines, hub, HTTP stream, the report hook). `pytest tests`: 116 passed.

### 2026-12-02: context.md: Supabase dropped, Firestore + Cloud Run
- `context.md`: Supabase is no longer used; data is Firestore (Firebase), the server is Google Cloud Run (first version `Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py` + `Dockerfile`). Removed the "migration in progress" wording, marked leftover Supabase code as legacy, updated the status table (Cloud Run: Started, Firestore: In use), next steps and session log.
- `progress.md`: Block 9 status updated to match.

### 2026-11-30: UMAFall EDA notebook
- `notebooks/fall/falling-DL/eda_umafall.ipynb`: **new**, run (with `../still-moving-DL/.venv-tf`, reading the corrected zip directly, about 15 s; windows and the 14 features via `../fall model/fad_utils.py`). EDA of UMAFall wrist: 19 people from the file headers (falls only from 13 people aged 14–28; the two aged 60+ did ADLs only; subject 18 = 25% of recordings); mixed-sensor file layout, wrist about 20 Hz (phone 200 Hz); gyro stops at ±256 in 593/746 recordings; 208 falls (3 kinds) / 538 ADLs (12 kinds); trigger table (99.5% of falls, 34% of ADLs over 2.5 g); worst ADLs (clapping, hopping, jogging, downstairs, lying on a bed); wrist turn; **20 Hz test on FallAllD: peaks drop to 81%, falls over 2.5 g 97.5% → 88.9%**; features vs FallAllD; takeaways. Nothing trained.
- `notebooks/adl/still-moving-DL/Whats-Next.md` 4a: UMAFall item ticked with the result.

### 2026-11-30: WEDA-FALL EDA notebook
- `notebooks/fall/falling-DL/eda_weda.ipynb`: **new**, run (with `../still-moving-DL/.venv-tf`, from `processed/weda_recordings.npz` + all raw accel files; windows and the 14 features via `../fall model/fad_utils.py`). EDA of WEDA-FALL: 25 people from the README tables (14 young did the falls, 11 aged 77–95 did ADLs only); raw timing (bursts every ~120 ms, 39–51 Hz, 0.01 g steps); 4 g ceiling (71% of falls, 22%/12% of young/older ADLs touch it, raw files); 350 falls / 619 ADLs with names; aligned fall shapes; 2.5 g trigger by group (98.6% of falls, 56% young / 36% older ADL recordings); worst ADLs (jogging, clapping, hitting a table, jumping, stumbling); wrist turn; windows and features; WEDA vs FallAllD (harder ADLs, flattened impacts, higher jerk, less stillness after a fall within 2.5 s; calibration 1.000 g); takeaways. Nothing trained.

### 2026-11-30: FallAllD EDA notebook
- `notebooks/fall/falling-DL/eda_fallalld.ipynb`: **new**, run (with `../still-moving-DL/.venv-tf`, from the `processed/` caches + one raw file). EDA of FallAllD wrist (device 2): 13 people, 9 with falls; 523 falls / 1,992 ADLs; raw units (4,096 counts/g, 238 Hz), rest 0.994 g; impact at 8–12 s in 96% of falls; fall vs ADL shapes lined up on the impact (wrist goes still after a fall); peak |a| vs the 2.5 g trigger (97.5% of falls pass, 35.5% of ADL recordings; table for 2.0–4.0 g); ADL codes most likely to trigger; wrist turn (92% of falls > 20°, 49% of triggered ADLs); window balance (1 in 36 fall windows, 1 in 5 after the trigger); 14 features by class; correlations; takeaways. Nothing trained.

### 2026-11-30: HAR70+ EDA notebook
- `notebooks/adl/still-moving-DL/eda_har70.ipynb`: **new**, run. EDA of HAR70+ (18 people aged 70–95, lower back + thigh, no wrist): recordings (29–51 min, 12.6 h, all labelled), one raw file, time per activity (still 30% / moving 70%) and what 30 s windows would keep (7.6 of 12.6 h), bout lengths (median 3 s; standing median 2.4 s; 25% of walking in bouts under 30 s), session timelines, example back/thigh signals, simple 10 s features by activity (shuffling barely moves; sitting vs standing only visible as thigh angle), comparison with Capture-24 and GOTOV (body position changes the numbers), calibration at rest (back 1.000 g, thigh 1.08 g), takeaways. Nothing trained.

### 2026-11-30: GOTOV EDA notebook
- `notebooks/adl/still-moving-DL/eda_gotov.ipynb`: **new**, run. The same simple EDA for GOTOV (35 older adults, lab routine): people, one raw file, labelled time per activity vs windows kept (stairs and jumping give no windows), class balance (no sleep; still 37% / moving 63%), the routine's order, example windows, features by activity, GOTOV vs Capture-24 per class (movement features match; wrist angle turned; lab sitting much stiller; standing looks still; cycling looks light), rest calibration (1.012 g), feature correlations, takeaways. Nothing trained.

### 2026-11-30: Capture-24 EDA notebook
- `notebooks/adl/still-moving-DL/eda_capture24.ipynb`: **new**, run. Simple EDA of Capture-24: people (age/sex), one raw file (100 Hz, g), labelled hours and class balance (sleep 37.6%, sedentary 39.6%, light 18.0%, moderate-vigorous 4.8%), class mix per person and by age, time of day, example windows, 6 features by class, feature correlations, and what each finding means for the models. Nothing trained.
- `notebooks/adl/still-moving-DL/.venv-tf`: `matplotlib` installed and added to `requirements-dl.txt`.

### 2026-12-01: `firmware/Esp32Watch_NewModel/`: softer speaker, mic diagnostics
- Speaker: default volume 85 → 70. The ES8311 DAC register went from 216 (+12.5 dB digital boost) to 178 (−6.5 dB). Tone amplitude 10000 → 8000. `+` / `-` change the volume by 5, saved in flash (`sgaudio`).
- Mic (user: not working): `m` now runs a 2 s test with an I2C scan, the ES8311 chip id and ADC register read-back, per-channel peak / RMS / zero share, and a verdict (no I2S data / all zeros on DIN / analog path / working). I2C scan at boot and with `i`. No library missing: `ESP_I2S` is in the core.
- Compiles (1.25 MB, Huge APP). Not yet flashed.

### 2026-12-01: `firmware/Esp32Watch_NewModel/`: sensor filter fix, calibration button, fall-stage counters
- User report: on the watch the fall model was "too stringent". Likely cause: the QMI8658 setup copied from `espwatch_prototype` (`CTRL5 = 0x11`) turns the low-pass filter on in its narrowest mode (2.66% of the 62.5 Hz rate, ~1.7 Hz), which smooths impact spikes below the 2.5 g trigger. Now ODR ~125 Hz (`CTRL2 = 0x36`, `CTRL3 = 0x76`) with the widest filter mode (`CTRL5 = 0x77`, ~16 Hz), close to the training data (~25 Hz) and the MPU-6050 prototype (~21 Hz). **Note: `espwatch_prototype` still has the old setting.**
- Calibration button: hold BOOT 3 s (or send `c`), 6 still positions, per-axis offset + gain saved in flash (`Preferences`, namespace `sgcal`) and loaded at boot. `x` clears it. Range checks; prints the worst |a| error after calibrating.
- `watch_setup.h`: `WATCH_SETUP_DONE` split into the button calibration (runtime, flash) and `AXES_DONE` (activity model axes, still from Stage 7). `to_model_frame()` takes the calibration in use.
- Dashboard summary: new "Fall stages" line (spikes, forest no, wrist-turn rejects, alarms) to see which stage is strict on the watch.
- Compiles (1.25 MB, Huge APP). Not yet flashed.

### 2026-12-01: `firmware/Esp32Watch_NewModel/`: dashboard-style output
- Folder and sketch renamed by the user to `Esp32Watch_NewModel` (the Arduino IDE's rename).
- `Esp32Watch_NewModel.ino`: every 30 s prints a summary laid out like the caregiver dashboard (battery, up time, right now + since, active / light / sleep / resting minutes since boot, falls and rejected bumps, a 30 min timeline, the model's probabilities), with the dashboard's level names. New switches `DASHBOARD_PRINT` (1) and `HALF_SECOND_LINES` (0: the 0.5 s line only on a change or a trigger). Screen names now Sleeping / Resting / Light / Active. Compiles (1.25 MB, Huge APP).
- `README.md`: output section and switches updated.

### 2026-12-01: `firmware/Esp32Watch_NewModel/`: the new models on the Waveshare watch
- **New folder**, based on `firmware/espwatch_prototype/` (same Wi-Fi bridge, screen, touch check-in, audio):
  - `Esp32Watch_NewModel.ino`: accel-only fall pipeline (2.5 g → 30-tree forest on 8 accel features → wrist turned > 20°; stage 4 off, switch `FALL_STAGE4`), the 30 s activity model (XGBoost + live HMM) on core 0, still/moving forest unchanged, every sample through `to_model_frame()`. Self-test of all three models. New switch `LOCKOUT_CONFIRMED_ONLY` (off, untested). `# EVENT ACTIVITY` lines for `record.py`; event lines lost `max_dps_before`.
  - `fall_features.h` (8 accel features), `watch_setup.h` (calibration + axes, **placeholders**), `README.md`.
  - Generated by `notebooks/fall/falling-DL/export_accel_fall_model.py`: `fall_model.h` (threshold 0.233333), `fall_model_trees.h` (30 trees, 5,884 nodes), `test_vectors.h`.
  - Copied: `har_model.h`, `sg_xgb.h`, `sg_xgb_model.h`, `sg_xgb_test_vectors.h`, `wifi_config.example.h`.
- `notebooks/fall/falling-DL/export_accel_fall_model.py`: **new**. Trains (CPU, 2 threads, user approved) and exports the forest, checks C vs Python on 5,370 windows (0 decisions differ) and WEDA-FALL in the simulated watch (326/350, 110.2 and 63.3 false alarms/h).
- Checked on the laptop: compiles for the ESP32-S3 (1.24 MB; needs the "Huge APP" partition once the screen library is in); boot self-test all PASS.
- `notebooks/adl/still-moving-DL/.venv-tf`: emlearn 0.23.2 installed; `requirements-dl.txt` updated.

### 2026-12-01: Fall detector progress page
- `notebooks/fall/falling-DL/progress_page_data.py`: **new**. Builds the data for a private claude.ai page (https://claude.ai/artifact/HcSEccsMzAfnCcaMXbhPsC) showing every fall-detector evaluation from the start, the milestones, people, stages and the four-model comparison.

### 2026-12-01: `notebooks/fall/falling-DL/` Stages 4 and 5 run: XGBoost, CNN, SVM
- `stage4_xgb_cnn.ipynb`: run on the GPU (XGBoost 60 s, CNN 27 min), conclusions written. `results/stage4_*` **new** (incl. `stage4_xgb_all13.json`, `stage4_cnn_all13.keras`).
- `models.py`: `SVM` added. `stage5_svm.ipynb`: **new**, run on the CPU with 2 threads (user approved, 26 s). `results/stage5_*` **new**.
- Result: none of the three replaces the forest (see Block 20).
- `Whats-Next.md` 4c and `context.md` section 5 updated.
- Note: in `.venv-tf`, `python -m jupyter ...` now exits silently with code 1; `python -m nbconvert ...` works.

### 2026-12-01: `notebooks/fall/falling-DL/` Stage 4 written (XGBoost + CNN), not yet run
- `notebooks/fall/falling-DL/models.py`, `stage4_xgb_cnn.ipynb`: **new**. Not run: PyTorch can't see the GPU and `nvidia-smi` reports "insufficient permissions", even outside the sandbox. By the GPU-only rule, no CPU fallback.
- `notebooks/fall/falling-DL/pipeline.py`: takes any model with a `score` function (not only the forest).
- `notebooks/fall/falling-DL/common.py`: imports without emlearn (for `.venv-tf`); docstring notes the anaconda change.
- Found: `anaconda3` (scikit-learn 1.2.2 + emlearn) was replaced by `anaconda4` (scikit-learn 1.9.1, no emlearn) on 2026-11-29.

### 2026-11-27: `notebooks/fall/falling-DL/` Stage 3 run
- `stage3_on_device_pipeline.ipynb`: run on the CPU with 2 threads (user approved, 47 s), conclusions written. `results/stage3_*.csv`, `stage3_candidates.csv.gz`: **new**.
- `notebooks/adl/still-moving-DL/Whats-Next.md`: 4a items 2 and 3 ticked (UMAFall and a firmware lockout fix split out as new items).
- `context.md` section 5: the whole-pipeline result added.

### 2026-11-27: `notebooks/fall/falling-DL/` Stage 3 written (full on-device pipeline), not yet run
- `notebooks/fall/falling-DL/pipeline.py`: **new**. Simulator of the watch's fall pipeline (copies the firmware, including: an unmeasurable turn alarms; the lockout starts even for rejected candidates).
- `notebooks/fall/falling-DL/stage3_on_device_pipeline.ipynb`: **new**, not yet run (needs CPU forest training, waiting for the user's OK).
- `notebooks/fall/falling-DL/common.py`: `load_fallalld_recordings`, `load_weda_recordings` (cached in `processed/`), `train_watch_forest`; `pooled` works for event tables too.
- Found: the 5 s lockout can lose a fall when an earlier spike is rejected (see Block 20).

### 2026-11-27: `notebooks/fall/falling-DL/` Stage 2: accel-only fall forest
- `notebooks/fall/falling-DL/common.py`: the leave-one-person-out loop (`leave_one_person_out`, `pick_threshold` with a thread limit) and `paired_bootstrap_people` moved in here, so every stage uses one code path.
- `notebooks/fall/falling-DL/stage2_accel_only.ipynb`, `results/stage2_accel_only_per_person.csv`, `stage2_accel_only_summary.csv`: **new**. Dropping the gyro: recall −0.3 points (−1.9 to +1.6), false alarms +5% (+1.0 to +9.6 /h). Run on the CPU with 2 threads (user approved, 30 s).

### 2026-11-27: `notebooks/fall/falling-DL/` started (Block 20, Whats-Next 4a)
- `notebooks/fall/falling-DL/common.py`, `stage1_cv_by_person.ipynb`, `.gitignore`: **new**. Leave-one-person-out test of the current watch fall pipeline. Run on the CPU with 2 threads (approved by the user: scikit-learn forests have no GPU version, 23 s): 91.6% recall (87.8 to 95.0%), 102 false alarms/h (77 to 130), 497/523 falls.
- `notebooks/fall/falling-DL/results/stage1_cv_per_person.csv`, `stage1_cv_summary.csv`: **new** (`stage1_cv_votes.npz` is git-ignored).
- `notebooks/adl/still-moving-DL/Whats-Next.md`: 4a item 1 ticked, with the result.
- `context.md` section 5: the cross-validated row added to the fall model table.
- Found while loading the data: only 9 of the 13 FallAllD people have falls, and all 73 falls in the old test split are from person 1. 13 of 523 falls never pass the 2.5 g trigger.

### 2026-11-26: Activity folder renamed to `notebooks/adl/still-moving-DL/`, merged into `main`
- `notebooks/DEEPDEEPDEEP_learning/` → `notebooks/adl/still-moving-DL/` (committed as a rename). References updated in `tests/HOW_TO_RECORD.md`, `export/sg_xgb.h`, `Whats-Next.md` and this file.
- `notebooks/adl/still-moving-DL/requirements-dl.txt`: **new**. The Python packages and versions for the folder's environment (plus PyTorch with CUDA), so teammates can rebuild it.
- Branch `activity-model-v2` merged into `main`.

### 2026-11-26: Activity model v2 (Block 19) + recording guide
- `notebooks/DEEPDEEPDEEP_learning/`: **new folder** (built 2026-11-25 to 26). Stages 0–9, cross-validation, `common.py`, `watch_alignment.py`, `test_watch_recording.py`, `rf_predict.py`, `export/` (C model), `results/`, and the docs `explaination-orientation.md`, `OLD_VS_NEW_MODEL.md`, `Whats-Next.md`. See Block 19.
- `notebooks/DEEPDEEPDEEP_learning/.gitignore`: keeps out `processed/` (the 5.4 GB of windows), `.venv-tf/`, the 136 MB forest, large prediction files, compiled test programs.
- `tests/HOW_TO_RECORD.md`: **new**. How to record watch data for testing the activity models.
- Blocks 5 and 6: notes added (superseded by Block 19; Block 6's GOTOV loss may be the turned-sensor problem).
- Not changed: firmware. The new model's firmware code is in `export/` and Stage 7/8 notebooks, ready to add.

### 2026-11-24: `firmware/espwatch_prototype/`: the FinalPrototype on the Waveshare watch, over Wi-Fi
- `firmware/espwatch_prototype/espwatch_prototype.ino`: new sketch, built from `Melv-Codes/esp_watch` (QMI8658, models, AMOLED screen, touch, BOOT button).
  - Adds the FinalPrototype's voice protocol (`P` play → `K`, `L` record → `M` + PCM, `r` resume, `b` speaker test, `m` mic test), running on the watch's ES8311 codec. That codec setup follows Espressif's es8311 sequence, with pins from Waveshare's `08_ES8311` example.
  - The link is a TCP server on port 3333 (`espwatch.local`). Every text line goes to both USB and the laptop.
  - The Railway HTTP sender has been removed, because the laptop sends the alerts. Messages that contained `K`/`M` during a check-in were reworded so they can't be mistaken for audio replies.
  - Not yet flashed or tested on hardware.
  - Compile fix: `Serial.setTxTimeoutMs(0)` now only builds when USB CDC On Boot is Enabled. With it Disabled, `Serial` is a plain hardware serial port that doesn't have this function.
- `firmware/espwatch_prototype/{fall_features,fall_model,fall_model_trees,har_model,test_vectors}.h`: copied unchanged (identical to FinalPrototype).
- `firmware/espwatch_prototype/wifi_config.example.h` and `README.md`: new files.
- `basestation/voice/esp32_audio.py`: new `WifiLink` (a TCP socket with the pyserial calls it needs). `get_serial("tcp:<host>")` now connects over Wi-Fi. USB behaviour is unchanged.
- `basestation/voice/watch_bridge.py`: new `--host` option for the Wi-Fi watch, with Wi-Fi-specific messages and a Wi-Fi detector name.
- Tested against a simulated watch (lines, play 16000 samples, record 1 s, resume, disconnect). All 98 tests still pass.
- `.gitignore`: added `firmware/espwatch_prototype/wifi_config.h`.

### 2026-11-24: `espwatch/` now records over Wi-Fi; windows cut on the laptop
- `espwatch/espwatch.ino`: rewritten. A FreeRTOS task samples at 50 Hz into a 60 s buffer. `loop()` sends one CSV row per sample over TCP (port 3333, `espwatch.local`) when `wifi_config.h` exists, and over USB otherwise. If the laptop reconnects within 60 s, nothing is lost. Windowing has moved off the watch.
- `espwatch/capture_csv.py`: rewritten. Connects with `--host` (Wi-Fi, reconnects by itself) or `--port` (USB). Writes `<out>_raw.csv` plus `<out>_windows.csv`, using `--mode har` (128/64) or `--mode fall` (125/62). Window starts were checked to match the training `np.arange(0, n-win+1, hop)`, and a window is never built across a gap. Also tested against a fake watch with a gap and a disconnect.
- `espwatch/wifi_config.example.h`: new file, a template for the hotspot SSID and password.
- `.gitignore`: added `espwatch/wifi_config.h`.

### 2026-11-24: `espwatch/` IMU window recorder (CSV) for the Waveshare watch
- `espwatch/espwatch.ino`: new sketch. Reads the QMI8658 at 50 Hz with the same settings as the watch firmware (±16 g, ±2048 dps, ODR ~62.5 Hz, LPF on, gyro bias removed at boot). Prints overlapping windows as CSV, cut the same way as training: HAR mode 128 samples with a hop of 64 (default), fall mode 125 samples with a hop of 62. A gap restarts the window. Serial commands: `0`–`9` sets the label, `p` pauses, `h` reprints the header.
- `espwatch/capture_csv.py`: new script. Saves the serial CSV to a file (pyserial) and skips the `#` lines.
- `espwatch/README.md`: new file. Explains how to run it and what the columns mean.

### 2026-11-24: First real ESP32 → Wi-Fi → Cloud Run → Firestore message
- `stream_demo` flashed to the ESP32-C3 (COM7). It connected (signal −56 dBm) and its first "still" change (`01ae3595-0`) plus heartbeats reached Firestore.
- **Problem found:** the first Wi-Fi was a phone hotspot on **5 GHz + WPA3 only**, which the ESP32-C3 cannot use (2.4 GHz only). The board kept retrying with nothing sent. Fixed by switching the hotspot to 2.4 GHz.
- `streaming/firmware/*/silverguard_stream.h` (both copies):
  - while Wi-Fi is down, prints the reason every 10 s (network not found / wrong password / still trying);
  - "Wi-Fi up" line shows the signal strength;
  - transmit power set to 8.5 dBm (`STREAM_WIFI_TX_POWER`), the usual fix for ESP32-C3 SuperMini antennas.
- `watch_streaming/stream_config.h` created from the working demo config (git-ignored).
- Next: try `m` / `s` / `f` in the demo, then flash `watch_streaming`.

### 2026-11-21: Streaming deployed to Google Cloud and tested end-to-end
- Ran `streaming/server/deploy.ps1 -Project silverguard-3cde2`. Cloud Run service `silverguard-ingest` (asia-southeast1), Firestore database, device key in Secret Manager (`silverguard-device-keys`).
- Test: `tools/send_test_event.py` → Cloud Run returned `200` → both messages found in Firestore (`devices/watch-01`, 2 docs in `transitions/`) → shown by `tools/live_status.py` (OFFLINE after 2.5 min with no heartbeat, as designed).
- `streaming/README.md`: status updated to deployed.
- Note: leaving `live_status.py` running every 5 s all day costs about 52k reads, over the 50k/day free tier. Stop it with Ctrl+C, or use `--every 30`.

### 2026-11-21: Small firmware fixes committed
- `firmware/ESP32(Gyro+model)/silverguard_logger.ino`: pin comments corrected to GPIO 1 / GPIO 0 (the values were already right).
- `firmware/FinalPrototype/README` → `README.md`: renamed so GitHub shows it formatted.

### 2026-11-21: `streaming/server/deploy.ps1` fixed: stopped on a success message
- gcloud writes progress messages to the error stream. In Windows PowerShell 5.1, with `$ErrorActionPreference = "Stop"` and the `gcloud.ps1` wrapper, "Updated IAM policy for secret" (a success) stopped the script at step 4, before the deploy.
- The script now calls `gcloud.cmd` directly, doesn't stop on messages, and checks each call's exit code (`Step`). Also enables the Artifact Registry API (needed by `--source` deploys) and prints the URL plus how to read the key at the end.

### 2026-11-21: `streaming/` folder rebuilt and completed (Block 18)
- The first version (created 2026-11-20, never committed) was lost: two `git reset` runs after it was made left only `__pycache__` files. Rebuilt from the session, then extended.
- Every file now starts with a "what this file does" explanation (the copied model headers got a one-line note).
- **Rebuilt:** `README.md`, `.gitignore`, `firestore.rules`, `server/main.py`, `server/requirements.txt`, `server/Dockerfile`, `server/.dockerignore`, `firmware/stream_demo/` (`silverguard_stream.h`, `stream_config.example.h`, `stream_demo.ino`), `tools/send_test_event.py`, `tools/live_status.py`, `tests/test_ingest.py`.
- **New:**
  - `requirements.txt` (PC side).
  - `server/.env.example`, `server/deploy.ps1` (one-command Google Cloud setup + deploy).
  - `firmware/watch_streaming/` (copy of `firmware/FinalPrototype/` + 4 `STREAMING:` lines + model headers).
  - `bridge/usb_to_cloud.py` (USB stopgap with the same debounce and a retry queue).
  - `dashboard/firestore_source.py`, `dashboard/live_page.py`.
  - `tools/ingest_client.py` (shared Python sender).
  - `tests/test_bridge.py`, `tests/test_firestore_source.py`.
- 32 tests pass. Local server smoke test passes (200 stored, 401 wrong key, 0 server unreachable). `firmware/FinalPrototype/` itself is not changed. Both sketches compile for ESP32-C3 (Huge APP partition): `stream_demo` 1.15 MB, `watch_streaming` 1.30 MB (99% of the default partition, so Huge APP is required).

### 2026-11-21: Firmware folders renamed + FinalPrototype README
- `firmware/silverguard_logger/` → `firmware/ESP32(Gyro+model)/`: renamed (gyro + on-device models, no speaker). `silverguard_logger.ino`: I2C pins changed to SDA GPIO 1, SCL GPIO 0 (was 3 / 4).
- `firmware/FinalPrototype/`: **new**. Copy of `Melv-Codes/ESP32-SpeakerUSBVer/` (sketch, models, bridge scripts, wiring), the version to flash for the demo.
- `firmware/FinalPrototype/README`: **new**. How to run it: flash `ESP32-SpeakerUSBVer.ino`, check the pin connections, run `python -m basestation.voice.watch_bridge`, and set up `.venv` if libraries are missing.

### 2026-11-20: Speaker watch: calibration retries + saved in flash
- `Melv-Codes/ESP32-SpeakerUSBVer/ESP32-SpeakerUSBVer.ino`: after a replug, the watch was moved during its 2 s boot calibration. The calibration was rejected and it fell back to no correction (1.23 g at rest → "Moving"). Calibration now retries up to 5 times. A good result (accel scale + gyro bias) is saved with `Preferences` (namespace `sg_calib`). If every try fails, the saved one is used.

### 2026-11-20: Speaker watch: accel calibration + I2C read retry
- `Melv-Codes/ESP32-SpeakerUSBVer/ESP32-SpeakerUSBVer.ino`: this MPU-6050 reads ~1.23 g lying still. The still/moving model was trained on 1.00 g (its splits sit at 0.99–1.02 g average, 1.24–1.29 g peak), so it flipped to "Moving" untouched. At boot, the gyro calibration now also measures resting |a| and rescales the accelerometer so rest reads 1.00 g (`acc_scale`, printed as `# accel_rest_g`). A failed I2C read is now retried up to 2 times before the 2.56 s window is wiped, which cuts the random pauses.

### 2026-11-20: Decision: Railway + Supabase → Google Cloud Run + Firestore
- `context.md`: team agreed to replace Railway with **Google Cloud Run** (server) and Supabase with **Firestore / Firebase** (data). Updated architecture, §4 data contract (planned Firestore layout: subcollections, one activity document per day to stay under read quota), dashboard, secrets, roadmap, status, open decisions and session log. Marked as *migration in progress*: no code changed yet.
- `progress.md`: Block 9 status updated.

### 2026-11-20: Main program moved out of Melv-Codes
- `Melv-Codes/ESP32-SpeakerUSBVer/usb_voice_bridge.py`: put back exactly as the groupmate wrote it (commit `d5b8f19`). `Melv-Codes/` is his folder and is not edited by us.
- `basestation/voice/watch_bridge.py`: rewritten (96 → 152 lines) as the **main program**: watch's own speaker + mic, `--manual`, Telegram ON/OFF at startup, Telegram message if the watch disconnects.
- `basestation/voice/esp32_audio.py`: **new**, copy of Melv's USB audio protocol so our code doesn't import from his folder.

### 2026-11-18: Telegram alerts on Melv's watch speaker + mic bridge (main program)
- `Melv-Codes/ESP32-SpeakerUSBVer/usb_voice_bridge.py`: prints Telegram alerts ON/OFF at startup; if the watch is unplugged (`SerialException`) it sends the caregiver a Telegram message that falls are not being detected, instead of crashing silently.
- `basestation/voice/demo.py`: `handle_event()` catches a crashed check-in (e.g. watch mic error over USB) and still alerts (outcome `alert_checkin_failed`). `alert()` now sends Telegram **before** speaking the alert line.
- `tests/test_sync.py`: added `test_demo_still_alerts_when_watch_audio_fails`. 98 tests pass.
- `Melv-code/Speaker_Gyro_Vib_copy_20261113095344.ino`: deleted by the user (old file, superseded by `Melv-Codes/`).

### 2026-11-17: Full project review written into progress.md
- `progress.md`: rewritten with an overview table (Part A), a detailed section for each of the 17 blocks (Part B) and this change log (Part C).

### 2026-11-17: progress.md created
- `progress.md`: created as the running changelog.

### Uncommitted work found on 2026-11-17 (date of the change not recorded)
- `basestation/voice/watch_bridge.py`: **new**. Real watch over USB → laptop voice check-in (Block 8).
- `basestation/voice/demo.py`: `handle_event()` now takes `detector` and `source` arguments (default `"typed demo"` / `"typed in the demo"`), so the watch bridge can label events as coming from the watch. Pressing Enter at the `event [fall]>` prompt now simulates a fall.
- `requirements.txt`: added `pyserial` (used by `record.py` and `watch_bridge.py`).
- `docs/SilverGuard_Progress_Update.docx`: **new**. Team progress update (file dated 2026-11-10/11).

### 2026-11-13: Speaker + gyro + vibration sketch (commit `5d03301`, Siblemmm)
- `Melv-Codes/Speaker_Gyro_Vib_copy_20261113095344/Speaker_Gyro_Vib_copy_20261113095344.ino`: **new**, 392 lines (Block 3).

### 2026-11-11: context.md rewrite (commit `ea0bf93`)
- `context.md`: rewritten (+151 / −125 lines). The watch has its own speaker and mic, the server is Railway, detection runs on the watch (firmware v0.4), roadmap phases A–F.

### 2026-11-10: First full commit (commit `06cee31`, 82 files, +40,541 lines)
- Voice check-in pipeline: `basestation/voice/` (Block 7).
- Supabase schema and uploader with offline outbox: `basestation/sync/` (Block 9).
- Telegram alerts: `basestation/alerts/telegram.py` (Block 10).
- Caregiver dashboard: `basestation/dashboard/` (Block 11).
- Config and secrets templates: `config.yaml`, `.env.example`, `.streamlit/`, `.gitignore`, `requirements.txt` (Block 12).
- Tests: 97 passing (Block 13).
- Firmware v0.4 with fall + HAR models and self-test: `firmware/silverguard_logger/` (Block 1); early sketches: `firmware/tests/` (Block 2).
- All notebooks and helper modules for the fall and still/moving models (Blocks 4–6).
- Placeholders: `evaluation/`, `basestation/detection|ingest|rules/` (Blocks 14–15).

### Before the first commit (from `context.md` session log)
- **2026-11-06:** Dataset EDA of Capture-24 and GOTOV vs UCI-HAR. Neither has a gyroscope; GOTOV's real rate is 85.7 Hz.
- **2026-11-04 onward:** Fall work: dataset audit → FallAllD model → WEDA-FALL test → prototype tuning (stages 3 and 3b). See `notebooks/fall/update_since_wed_4nov.ipynb`.
- **2026-10-24:** `context.md`, repo skeleton, `basestation/config.yaml`, `.gitignore` created.
