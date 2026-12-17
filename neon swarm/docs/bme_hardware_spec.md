# SilverGuard BME Hardware, Sensor Physics & Validation Specification

> **Document Owner:** `bme-lead` (Biomedical Engineer, Neon Swarm)  
> **Target Device:** Waveshare ESP32-S3-Touch-AMOLED-2.06 wrist-worn safety prototype  
> **Project Framing:** Temasek Polytechnic Biomedical Engineering Major Project — prototype **Personal Monitoring Technology (PMT)** for older adults in Singapore (**explicitly NOT a certified or HSA-registered medical device**).  
> **Primary Consumers:** `ml-engineer`, `data-scientist`, `verifier`, `orchestrator`  
> **Firmware Ground Truth Audited:** `firmware/latest-ui/` (`latest-ui.ino`, `fall_v2.h`, `fall_v2_model.h`, `fall_features.h`, `sg_xgb.h`, `sg_xgb_model.h`, `watch_setup.h`, `ui_fonts.h`, `voice_prompts.h`) and `progress.md` (Dec 2026 builds).

---

## Executive Summary: Hard Caps & Top Physics Hypotheses

### Hard Engineering Caps for `ml-engineer` (Non-Negotiable)

| Resource | Current `latest-ui` Usage | Hardware / Partition Limit | **Hard Cap for New Fall Pipeline** | Target (Preferred) |
|---|---|---|---|---|
| **Flash (Model Tables + Code)** | 2,902,841 B / 3,145,728 B (**92.3%**); current V2 tables = **73.2 KiB** (74,960 B) | 3,145,728 B (`huge_app`, 3.00 MiB); **236.1 KiB** free | **≤ 180 KB total** (net delta ≤ +107 KB; keeps ≥ 130 KB firmware safety margin) | **≤ 100–120 KB total** |
| **Internal SRAM (Static + Scratch)** | 169,472 B / 327,680 B (**51.7%**); current fall buffers = **13.7 KiB** | 327,680 B DRAM (must keep ≥ 135 KB heap for Wi-Fi + dual mbedTLS sockets) | **≤ 20 KB net additional SRAM** (total fall RAM ≤ 34 KB; eliminate duplicate `A/Gy` scratch copy) | **≤ 15 KB total SRAM** (use ring directly) |
| **8 MB OPI PSRAM** | ~224 KB peak (7 s voice buffer during alert only) | 8,388,608 B (`PSRAM=opi`, > 7.5 MB free) | **≤ 256 KB** (only if > 12 s ring history or tiny neural net activations needed) | **0–64 KB** |
| **Core 1 Inference Latency** | `< 0.5 ms` (`fv2Step` + `fv2Confirm`) | **20.0 ms** hard 50 Hz tick (`max_ui_us` reaches **12.3 ms**!) | **≤ 5.0 ms worst-case** on any single 20 ms tick (Stage 2 + HAR, or Confirmation) | **≤ 2.5–3.0 ms** per 0.5 s tick |
| **Confirmation Latency (`T_post`)** | 3.0 s fixed (`FV2_POST = 150`) | Safety + wearer UX (`sg-elderly` / `sg-caregiver`) | **≤ 10.0 s max** (two-tier: 3–4 s obvious stay-down; 6–10 s borderline wait) | **3–8 s** adaptive |
| **Arithmetic & Causality** | `float32` + two-pass variance; 100% causal | ESP32-S3 native `float32` FPU (`double` is slow SW emulation) | **`float32` / `int16` / `int8` only**; strictly causal; **100% axis-free (SO(3)-invariant)** | Bit-exact C/Python parity (`≤ 1e-3`) |

### Top 5 Biomechanical & Sensor-Physics Hypotheses for Phase 2

1. **Unclipped `±16 g` Impact Morphology (Sharpness / Width) vs `±4 g` Clipping Trap:** Clipping QMI8658 axes to `±4 g` flattens sharp 20–40 ms distal-hand slaps (`table_hit`, `clap`) into looking like broader 100–250 ms mattress falls. Pulse width (FWHM / time `> 1.8 g`) and **scale-safe crest/sharpness ratios** separate brief hand impulses from whole-body deceleration — *provided* `ml-engineer` enforces monotonicity so high real-world HDB tile impacts (`8–16 g`) never reduce fall probability.
2. **Multi-Horizon Post-Impact Stillness & Gait-Resumption (`+1.5–3 s`, `+3–6 s`, `+6–10 s`):** Single-window `+1.5–3.0 s` fails on real wear (~196 FA/day in Capture-24) because hands briefly pause after slaps/sits; checking post-impact orientation drift (`Δθ` between early and late post-impact gravity) and **0.5–3.0 Hz gait/activity resumption** cancels false alarms silently on borderline spikes while preserving stay-down recall.
3. **Repetitive-Burst & Angular-Velocity Envelope Rejection:** Clapping, chopping, waving, jogging, and jumping produce multi-peak burst trains (`bursts_before`/`bursts_after`, inter-peak regularity) and sustained high-`gyro` oscillatory energy (`gyro_energy / impact_dv`). Real falls show a single primary impact (or ≤ 0.5 s secondary bounce) followed by rapid rotational decay.
4. **Short-Window Exact Rotation Gravity Tracking (`≤ 1.5 s`) + Horizontal/Vertical Energy Ratio:** Replacing first-order Euler `du/dt = -w × u` with exact Rodrigues / quaternion updates (or complementary AHRS) limits tilt drift during rapid 500–1500 dps arm flails, enabling both cleaner `drop_gyro_m`/`v_down_gyro` and a **vertical-vs-horizontal energy ratio** that rejects horizontal claps, waves, and mahjong slaps.
5. **Axis-Free Pre-Fall Activity Context (Safe Today While `AXES_DONE = false`):** The 30 s `sg_xgb.h` 4-class label is axis-dependent and **not yet calibrated for watch axes** (`AXES_DONE = false`). Instead, use **axis-free** pre-fall activity indicators (`mag_std`, `0.5–3 Hz` and `3–8 Hz` band power from the 30 s buffer, or rolling 0.5 s HAR moving fraction) as a soft prior — never a hard lockout — to raise confirmation scrutiny during vigorous cyclic motion (jogging/exercise) without missing falls during walking.

---

## 1. Waveshare ESP32-S3-Touch-AMOLED-2.06 Hardware Budget

### 1.1 Exact Current Flash Usage & Headroom Analysis

Verified from the 2026-12-11 and 2026-12-14 `arduino-cli` builds of `firmware/latest-ui/latest-ui.ino` using FQBN `esp32:esp32:esp32s3:CDCOnBoot=cdc,PartitionScheme=huge_app,PSRAM=opi`:

- **App Partition (`huge_app`):** `0x300000` = **3,145,728 bytes** (3,072.0 KiB / 3.146 MB).
- **Current Compiled Size:** **2,902,841 bytes (92.3%)**; flashed binary **2,904,000 bytes** (4 KB sector-aligned).
- **Exact Free Headroom Today:** **241,728 bytes (236.1 KiB)** — **only 7.7% free!**

| Firmware Component | Source File(s) | Exact / Estimated Flash Footprint | Notes & Reclaimability |
|---|---|---|---|
| **Multilingual 4-bpp Fonts (21 fonts, EN/ZH/MS/TA + icons)** | `ui_fonts.h`, `ui_lang.h` | **~630–650 KB** (623,163 B bitmaps + glyph tables) | Required for 4-language SG UI; consolidating sizes could save ~150–250 KB if needed |
| **Calibration Voice Prompts (8 kHz 16-bit PCM, 36.75 s)** | `voice_prompts.h` (`CAL_VOICE 1`) | **588,068 B (574.3 KiB)** (`294,034` `int16_t` samples) | **Escape valve:** IMA-ADPCM (4:1) frees ~440 KB; `CAL_VOICE 0` (beeps) frees **574 KB** |
| **30 s Activity Model (XGBoost + HMM)** | `sg_xgb_model.h` (`1,200` trees, `17,896` nodes) | **163,464 B (159.6 KiB)** (`9 B/node + 2 B/tree`) | Runs on Core 0; `sg_xgb_test_vectors.h` adds ~60 KB when `SELF_TEST 1` |
| **Legacy Shadow Fall Forest (30-tree RF)** | `fall_model_trees.h` (11,961 LOC `if/else`) | **~80–120 KB** (compiled `.text`) | **Reclaimable:** retiring shadow forest after validation frees **~80–120 KB** |
| **Current V2 Fall Pipeline (Stage 2 + Confirm)** | `fall_v2_model.h` | **74,960 B (73.2 KiB)** (S2: 60,746 B; CF: 14,214 B) | **Replaced in-place** by the new fall pipeline (`fall_v2_test_vectors.h` ≈ ~38 KB) |
| **ESP-IDF / Arduino / Wi-Fi / mbedTLS / GFX / I2S / Sketch** | Core + `latest-ui.ino` | **~1.30–1.38 MB** | Baseline system stack (cannot shrink materially) |
| **TOTAL** | — | **2,902,841 B (92.3%)** | **236.1 KiB free** |

#### Exact Flash Sizing Formulas for `ml-engineer`

1. **Flat-Table GBDT (Current `fall_v2.h` format — `int8 feat` + `float32 val` + `uint16 left/right/miss`):**
   $$\text{Bytes}_{\text{current}} = 11 \times N_{\text{nodes}} + 2 \times N_{\text{trees}}$$
   - Current V2 Stage 2 (`200` trees, depth 4, `5,486` nodes): `5,486 × 11 + 400` = **60,746 B (59.3 KiB)**.
   - Current V2 Confirm (`100` trees, depth 3, `1,274` nodes): `1,274 × 11 + 200` = **14,214 B (13.9 KiB)**.
2. **Compact GBDT Format (Recommended Firmware Upgrade — pack `default_left` as 1 bit in `feat`, drop `miss[]`):**
   $$\text{Bytes}_{\text{compact}} = 9 \times N_{\text{nodes}} + 2 \times N_{\text{trees}} \quad (-18\% \text{ flash, zero accuracy loss})$$
   - Even with `float32` splits, **180 KB** fits up to **~19,500 total nodes** (e.g., ~600 depth-4 trees or ~1,200 depth-3 trees — nearly **3×** the current V2 capacity!).
   - Quantizing thresholds/leaves to `float16` (`uint16_t` IEEE-754 half) drops storage to **7 B/node** (`-36%`), fitting ~25,000 nodes in 180 KB.
3. **Tiny Neural Network (1D-CNN / Depthwise-Separable TCN / MLP):**
   - `float32` weights: `4 B/param` → 180 KB caps model at **≤ 45,000 params** (including bias/BN folded).
   - `int8` symmetric per-channel quantized weights: `1 B/param` + scales → 180 KB fits up to **~150,000 params** (though CPU latency on Core 1 becomes the binding bottleneck long before 150k params; see §1.3).
4. **Hard Flash Rule:**
   - The new fall pipeline (Stage 2 + Confirmation + any auxiliary classifier/scaler tables) MUST stay **≤ 180 KB total** (replacing the 73.2 KiB `fall_v2_model.h`, so net flash growth is ≤ +107 KB, keeping total firmware ≤ 95.7% with ≥ 130 KB headroom for TLS root CAs, self-test vectors, and bugfixes). Do **not** assume font/voice trimming to pass a bloated model.

---

### 1.2 Internal SRAM vs 8 MB OPI PSRAM Budget

| Memory Region | Total Usable | Current `latest-ui` Usage | Key Consumers & Constraints |
|---|---|---|---|
| **Internal SRAM (DRAM)** | **327,680 B** (static + heap) | **169,472 B (51.7%)** static globals; ~158 KB free heap at boot | `act_x/y/z` + `job_x/y/z` = **36.0 KB**; `sg_cos/sin/mag` = **18.0 KB**; current fall rings (`VEC_RING=256`, 7 ch) + `am_ring[128]` + `static A/Gy[250][3]` = **13.7 KB**. **CRITICAL:** Dual mbedTLS HTTPS connections (`silverguard-ingest` + `silverguard-voice`) require **45–65 KB contiguous internal heap**! Exhausting SRAM causes silent Wi-Fi/TLS alert failures. |
| **8 MB OPI PSRAM** | **8,388,608 B** (`PSRAM=opi`) | **~224 KB** dynamic (only during 7 s voice check-in `cv_rec.buf`) | **> 7.5 MB free!** OPI bus (~40–80 MB/s) is cached through ESP32-S3 DCache. Ideal for large ring buffers (> 24 KB), multi-window feature histories, or TFLite/CNN scratch arenas. |

#### Exact Ring-Buffer Sizing for Extended Pre/Post Windows (at 50 Hz)

Currently, `latest-ui.ino` stores 7 `float32` channels (`vx, vy, vz, amh, gxh, gyh, gzh` = **28 B/sample** = **1,400 B/s**) in `VEC_RING = 256` (5.12 s), PLUS an unnecessary duplicate `static float A[250][3], Gy[250][3]` scratch buffer (6.0 KB) inside `fv2Confirm()`.

| Window Coverage (50 Hz) | Power-of-2 Ring `N` | 6-Axis `float32` (`24 B/samp`) | 7-Ch `float32` w/ `amh` (`28 B/samp`) | Compact 6-Axis `int16` (`12 B/samp`) | Recommended Placement |
|---|---|---|---|---|---|
| **Current 5.12 s** (2 s pre + 3 s post) | `256` | 6.0 KiB | 7.0 KiB (+ 5.9 KiB scratch = 12.9 KiB) | 3.0 KiB | Internal SRAM |
| **8–10 s** (2 s pre + 6–8 s post) | `512` (10.24 s) | **12.0 KiB** | **14.0 KiB** | **6.0 KiB** | **Internal SRAM** (remove duplicate `A/Gy` copy → net **+1.1 KiB**!) |
| **12–15 s** (3 s pre + 10–12 s post) | `1024` (20.48 s) | **24.0 KiB** | **28.0 KiB** | **12.0 KiB** | Internal SRAM if `int16` (12 KiB) or **OPI PSRAM** if `float32` (28 KiB) |
| **30 s full IMU context** | `2048` (40.96 s) | **48.0 KiB** | **56.0 KiB** | **24.0 KiB** | **OPI PSRAM** (`ps_malloc`) |

**Placement & SRAM Rules for `ml-engineer`:**
- **Model tables/weights (`static const`):** ALWAYS stay in **Flash (`.rodata`)** — **0 bytes** of SRAM/PSRAM!
- **Eliminate duplicate slice copies:** Read ring buffers in-place with `(base + i) & (VEC_RING - 1)` bitmask indexing instead of copying into `static float A[LEN][3], Gy[LEN][3]`. Extending from 5 s → **10.24 s (`VEC_RING = 512`)** then costs only **+1.1 KiB** net internal SRAM!
- **Hard SRAM Cap:** Net additional internal SRAM **≤ 20 KB** (keep static DRAM ≤ 190 KB / < 58%). Put any buffer > 24 KB or neural activation arena in **OPI PSRAM** (`ps_malloc`, cap ≤ 256 KB).

---

### 1.3 Dual-Core CPU & Real-Time Tick Budget

The ESP32-S3 runs dual Xtensa LX7 cores at **240 MHz** with a hardware **single-precision (`float32`) FPU** (no hardware `double` FPU — `float64` is ~10–20× slower in software).

```
Core 1 (Arduino loop(), Real-Time 50 Hz = 20.0 ms hard deadline)
├── QMI8658 12-byte I2C burst read @ 400 kHz .................. ~0.4–0.6 ms
├── Calibration + to_model_frame() + ring push ................ ~0.02 ms
├── Every 0.5 s (25 samples): HAR + Fall Stage 1 & Stage 2 .... TARGET ≤ 3.0 ms
├── Event-triggered (+T_post): Physics + Fall Confirmation .... HARD CAP ≤ 5.0 ms
└── AMOLED QSPI partial UI / touch / Wi-Fi tick ............... 0.4–12.3 ms (measured!)
    ─────────────────────────────────────────────────────────────────────────────
    TOTAL WORST-CASE TICK BUDGET .............................. MUST BE < 20.0 ms!

Core 0 (FreeRTOS Background Tasks — never blocks 50 Hz sampling)
├── activityTask (prio 1, 8 KB stack): 30 s DFT + 1,200-tree XGB + HMM (~20–80 ms / 30 s)
├── sgstream (HTTPS/TLS POST to Cloud Run ingest)
└── Wi-Fi / LwIP stack + cvWorker (cloud voice TLS helper)
```

> **CRITICAL SAFETY-HARDWARE COUPLING (`latest-ui.ino:3864–3875`):**  
> If Core 1 misses a single 20.0 ms slot (`late >= 20000 µs`), `dropped` increments and the firmware calls `fv2Confirm(false)` — which **immediately triggers a fail-safe fall alarm** if a candidate was pending! Dec 14 recorder logs proved QSPI screen flushes alone take up to **12.3 ms** (`max_ui_us`), leaving only **~7.0 ms** of margin on a worst-case UI+model tick. Therefore:

- **Hard CPU Cap on Core 1:** **≤ 5.0 ms worst-case** for all feature extraction + inference on any single tick (**≤ 3.0 ms** preferred for the periodic 0.5 s Stage 2 run).
- **Concrete Complexity Ceilings at 240 MHz (Scalar `float32`, C):**
  - **GBDT (XGBoost / LightGBM):** ~20–40 ns per tree node (including flash cache fetches). `300 trees × depth 4` (~1,200 comparisons) runs in **~0.1–0.4 ms** — **10× faster than the cap**.
  - **Time-Domain / Goertzel / Quaternion Physics Features (500–600 samples):** ~100–400 µs (**< 0.5 ms**). Avoid full N-point `O(N²)` DFTs on Core 1; use 3–5 targeted Goertzel bins (e.g., 1.0, 1.5, 2.0, 2.5 Hz for gait detection: `< 0.1 ms`!).
  - **Tiny 1D-CNN / TCN (if evaluated):** Realistic scalar `float32` throughput is ~8–15 MFLOP/s (~4–7 MMAC/s). To stay **≤ 3.0 ms** on Core 1 without assembly SIMD, a Stage-2 neural net (running every 0.5 s) is capped at **≤ 15–20 kMACs** (~30–40 kFLOPs), or **≤ 100–150 kMACs** if `int8` quantized with ESP-DSP PIE SIMD. An event-triggered Confirmation CNN on Core 1 is capped at **≤ 30 kMACs** (`float32`) unless dispatched to a Core 0 task (like `activityTask`), which adds ~5 ms task handoff latency and complexity.
- **Numerical Rules:**
  - Use `float32` (`sqrtf`, `fabsf`, `acosf`, `atan2f`, `expf`) everywhere on Core 1.
  - **Mandatory two-pass variance** (`sum((x - mean)^2) / n`) for `still_std_g` and any low-variance feature near `1.0 g` (single-pass `E[x^2] - E[x]^2` loses precision in `float32` when `σ < 0.02 g`).
  - Explicitly handle `NaN` (XGBoost missing branch) so the pipeline degrades safely if `gyro_sign == 0` or a window starts shortly after boot/gap.

---

### 1.4 QMI8658 IMU Sensor Specifications & Hardware Caveats

Verified from `latest-ui.ino` lines 289–327:

| Parameter | Firmware Setting | Effective Physical Spec | Engineering Implication |
|---|---|---|---|
| **Interface & Bus** | Shared I2C `400 kHz` (`SDA=15, SCL=14`), addr `0x6B` (`0x6A` fallback) | 12-byte burst read (`REG_AX_L = 0x35`, `CTRL1 = 0x40` auto-inc) | Shared with FT3168 touch, AXP2101 PMIC, PCF85063 RTC, ES8311, ES7210 |
| **Accelerometer** | `CTRL2 = 0x36` (`aFS=011`, `aODR=0110`) | **±16 g** (`2048 LSB/g`, `0.488 mg/LSB`), internal ODR **~125 Hz** | Native ±16 g captures hard-tile impacts cleanly; current `fall_v2.h` artificially clips to `±4 g`! |
| **Gyroscope** | `CTRL3 = 0x76` (`gFS=0111`, `gODR=0110`) | **±2048 dps** (`16.0 LSB/dps`, `0.0625 dps/LSB`), internal ODR **~125 Hz** | Wide range prevents saturation even during violent arm whips/claps (~800–1500 dps) |
| **Hardware LPF** | `CTRL5 = 0x77` (`aLPF` + `gLPF` ON, mode `11`) | **13.37% of ODR ≈ 16.7 Hz** (`-3 dB` cutoff) | Prevents severe aliasing at 50 Hz readout (`f_Nyq = 25 Hz`) while preserving 40–250 ms fall peaks (unlike old `0x11` = 1.7 Hz which destroyed falls) |
| **Host Sampling** | `PERIOD_US = 20000` (`50 Hz` polling) | `dt = 0.020 s` (jitter-free scheduled `next_time += PERIOD_US`) | Ultra-brief `< 20 ms` hard-surface impacts can suffer ±10 ms peak-phase sampling error; integrated impulse `impact_dv` is phase-robust |
| **Calibration** | 6-pos NVS accel (`cal_off`, `cal_gain`); 2 s boot static `gyro_bias`; 7-step `gyro_sign` (`+1`) | Accel `||a|-1g|` residual ~0.01–0.03 g; **no thermal gyro drift comp** | Ambient temperature swings (air-con HDB bedroom → humid 33 °C outdoor kopitiam) can drift MEMS gyro bias by `~0.5–3 dps` over hours |
| **Other Sensors** | None used for falls | **No barometer, no PPG/HR, no magnetometer** | Pure 6-axis IMU algorithm required |

---

### 1.5 Battery Impact Analysis

The Waveshare 2.06" watch runs on a compact LiPo battery (~400–550 mAh class, monitored via AXP2101 fuel gauge `0xA4`):

- **Current Baseline Power Profile (Estimated):**
  - Wi-Fi STA with `WiFi.setSleep(false)` (`latest-ui.ino:3647`): **~70–110 mA** continuous (dominant load — ~65% of draw).
  - ESP32-S3 active dual-core + OPI PSRAM: **~35–55 mA** continuous.
  - CO5300 AMOLED screen: **~40–100 mA** when ON (mitigated by black theme + 15 s dim / 30 s auto-off).
  - ES8311/ES7210 + speaker amp (`PA_EN_PIN = HIGH` permanently in `initAudio()`): **~5–15 mA** quiescent.
  - QMI8658 @ 125 Hz (accel + gyro): **~0.8–1.2 mA**.
- **Impact of Upgraded Fall Pipeline (Longer Windows + Richer Features + Confirmation):**
  - Extending ring buffer from 5 s → 10–15 s: **< 0.1 mA** (zero measurable battery cost).
  - Adding +1–2 ms compute every 0.5 s (+0.2–0.4% CPU duty cycle): **< 0.5 mA** (< 0.4% total battery impact).
  - **Net Battery Winner — Crushing False Alarms:** Every false fall alarm wakes the AMOLED screen at full brightness for 30–45 s (~70 mA), drives the speaker amp for tones/TTS (~150 mA peaks), records 7 s stereo I2S audio, and opens a Cloud Run TLS upload (`POST /checkin`, ~200 mA Wi-Fi TX bursts). Reducing real-life false alarms from **~196/day → < 2–5/day** saves **orders of magnitude more battery** than any small extra inference cost!
- **Firmware Power Recommendations (Out of ML Scope, Tracked for Final Build):**
  - Gate `PA_EN_PIN` (`GPIO 46`) LOW when no audio is playing (saves ~5–15 mA continuously).
  - Re-enable `WiFi.setSleep(WIFI_PS_MIN_MODEM)` during idle monitoring and disable only during active voice check-in (can extend battery life ~1.5–2× toward a full 12–16 h SG waking day).

---

## 2. Fall Biomechanics & Sensor Physics (Young Mattress vs Elderly Real Falls)

### 2.1 Impact Dynamics: Soft Mattress vs Hard HDB Ceramic/Terrazzo Tiles

By the Impulse-Momentum Theorem, stopping a falling limb/torso of velocity change $\Delta v$ transfers specific impulse:
$$J/m = \text{impact\_dv} = \int_{t_{\text{imp}}-0.1}^{t_{\text{imp}}+0.2} \max\bigl(\|\mathbf{a}(t)\| - 1g,\; 0\bigr)\,dt \approx \Delta v_{\text{stop}}$$

| Surface / Event Type | Stopping Time $\Delta t$ | Unclipped Peak $\|a\|$ | Specific Impulse (`impact_dv`) | Sharpness (`peak / impact_dv`) | Effect of `±4 g` Axis Clipping (`FV2_CLIP_G`) |
|---|---|---|---|---|---|
| **Young staged fall on foam mat** (Session B / FallAllD / WEDA) | **100–250 ms** (5–13 samples) | **3.0–7.5 g** | High (`2.0–5.0 m/s`) | Low–Medium (broad pulse) | Minimal clipping; looks broad |
| **Elderly real fall on HDB ceramic / terrazzo / wet toilet tiles** | **20–60 ms** (1–3 samples; FOOSH up to 16 g) | **7.0–16+ g** | High (`2.0–5.0 m/s`, **conserved!**) | Medium–High | **Clips peak severely**, underestimates `impact_dv` on hard hits |
| **Distal hand slap / table hit / hard clap / chopping** | **15–40 ms** (1–2 samples) | **4.0–15 g** | **Low–Medium** (`0.5–1.8 m/s`) | **Very High** (razor-sharp spike) | **Flattens peak to ~4–5 g**, erasing sharpness contrast vs mattress falls! |
| **Slow elderly slump / knee-buckling collapse** (`fall_slow_collapse`) | **150–400 ms** | **1.8–3.5 g** | Low–Medium (`0.8–2.5 m/s`) | Very Low | Never clips; **risk of missing `2.5 g` Stage 1 gate!** |

#### Critical BME Warning — The `±4 g` Domain-Shift Trap

- **Why `±4 g` clipping hurts real-watch discrimination:** On the unclipped `±16 g` QMI8658, a brief `12 g` table hit (duration 20 ms) and a `5 g` mattress fall (duration 150 ms) have radically different **pulse widths** and **crest factors (`peak_g / impact_dv`)**. Clipping axes to `±4 g` flattens the table hit's top off, making both look like a `~4.5 g` pulse!
- **Why naive unclipped training is DANGEROUS:** WEDA-FALL is hardware-limited to `±4 g` (`max |a| ≤ 6.93 g`), and young mattress falls (Session B) rarely exceed `7–9 g`, whereas unclipped Session C `table_hit`/`clap` easily hit `10–16 g`. If a tree model sees raw unclipped `peak_g` during training, it can learn the **lethal shortcut**: `"peak_g > 8 g → NOT a fall"`! On a real Singapore HDB ceramic tile floor, an elderly person's fall WILL hit `8–16 g` and would be **silently missed**!
- **Safe Physics Rule for `ml-engineer`:**
  1. Never allow higher `peak_g` or higher `impact_dv` to decrease fall probability — enforce **XGBoost `monotone_constraints` (`+1` on `impact_dv`, `0` or `+1` on `peak_g`, NEVER `-1`)**!
  2. To exploit unclipped `±16 g` sharpness safely, use **pulse duration / width** (e.g., `impact_width_s` = duration `|a| > 1.8 g` or FWHM around peak) and **impulse-to-peak width** (`impact_dv / (peak_g - 1g)` — *wider* is more fall-like, *narrower* is a brief slap), verified against both mattress falls AND simulated hard-tile falls (narrowing pulse width down to 40 ms while conserving `impact_dv`).

---

### 2.2 Descent Physics, Gyro Tracking & Drift Bounds

In `fall_v2.h` (lines 124–143):
1. Reference gravity $\hat{u}_0$ is averaged over `REF = [-2.0, -1.0 s]`.
2. Over `DESCENT = [-1.0, -0.04 s]` (0.96 s), $\hat{u}(t)$ is rotated into the moving watch frame via $\frac{d\hat{u}}{dt} = -\boldsymbol{\omega}(t)\times\hat{u}(t)$.
3. Vertical linear acceleration $a_{\text{up}}(t) = (\mathbf{a}(t)\cdot\hat{u}(t) - 1)\,g$ is integrated once to `v_down_gyro` (m/s) and twice to `drop_gyro_m` (m).

#### Why `drop_gyro_m` and `v_down_gyro` Separate Falls from Hand ADLs
- **Standing / tripping fall:** Center of mass + wrist drop `0.5–1.2 m` over `0.4–0.9 s` (`v_down_gyro ≈ 2.0–3.8 m/s`, `drop_gyro_m ≈ 0.4–1.0 m`), even while the arm flails (gyro tracking keeps vertical error to `18–27°` vs `69–80°` fixed-frame).
- **`clap` / `wave`:** Predominantly horizontal or oscillatory acceleration (`drop_gyro_m ≈ 0.0–0.15 m`).
- **`table_hit`:** Forearm pivots around the elbow (`0.15–0.35 m` drop), producing lower sustained downward drop than full-body collapse — though aggressive downward slams from raised arms can partially mimic short drops (`0.3–0.5 m`).

#### Where Gyro Integration Breaks Down (Drift Bounds)
1. **Quadratic Double-Integration Error (`> 1.5–2.0 s`):** A tilt error $\delta\theta$ leaks gravity into vertical acceleration as $\delta a_z \approx g\sin\delta\theta$ (if initial $\hat{u}_0$ is tilted) or $\frac{1}{2}g\delta\theta^2$ (symmetric tilt). Double integration scales error as $\delta h = \frac{1}{2}\delta a_z t^2$:
   - At `δθ = 10°` (`δa_z ≈ 0.15–1.7 m/s²`): position error is `0.08–0.85 m` at `1.0 s`, **`0.30–3.4 m` at `2.0 s`**, and completely unusable beyond **2.0 s**.
2. **Euler Integration Coning Error:** `fv2_rotate_up()` uses first-order forward Euler (`u -= (w × u) * dt`) + renormalization. During fast `800–1500 dps` (`14–26 rad/s`) wrist whips, `‖ω‖·dt` reaches `0.28–0.52 rad/step`, introducing `4–12%` rotational error per step. **Fix:** Rodrigues axis-angle rotation formula (exact SO(3) update, ~20 FLOPs/sample) or a 6-axis Mahony/Madgwick complementary filter (`β ≈ 0.05–0.1`, gated off when `||a| - 1g| > 0.3 g`).
3. **Active `REF` Contamination (`[-2, -1 s]`):** During walking (`fall_trip`) or brisk arm swings, `REF` contains non-zero linear/centripetal acceleration, tilting $\hat{u}_0$ before descent even starts. Continuous lightweight Mahony/Madgwick tracking maintained at 50 Hz avoids relying on a single noisy `[-2, -1 s]` average!
4. **Uncompensated Thermal Gyro Drift:** `1–3 dps` drift over hours adds `1–3°/s` open-loop error — tolerable over `1.0 s` descent, unacceptable over `> 3 s` open-loop integration without accelerometer fusion.

---

### 2.3 Axis-Free (SO(3)-Invariant) Biomechanical Feature Catalogue

Every candidate feature for `ml-engineer` MUST be **strictly axis-free** (invariant to 3D sensor mounting and left/right wrist swaps):

| Biomechanical Domain | Candidate Feature(s) | Physical Rationale & Target False Alarms Rejected | Causal Horizon | Cost (ESP32-S3) |
|---|---|---|---|---|
| **1. Pre-Impact Free-Fall / Weightlessness** | `dip_min_g`, `dip_time_s` (`|a|<0.75 g`), `max_consec_low_g`, `weightless_dv` in `[-1.0, -0.04 s]` | Real standing/tripping falls exhibit coherent `150–450 ms` low-g unloading before impact; table hits/claps lack sustained free-fall. *Must be soft GBDT feature, NEVER a hard gate (slow collapses have weak dips).* | `≤ 0 s` | `< 0.02 ms` |
| **2. Impact Morphology & Width** | `impact_dv`, `impact_width_s` (`|a|>1.8 g` count), `impact_fwhm_s`, `jerk_to_dv = jerk_max / (impact_dv + 0.2)` | Separates razor-sharp `15–40 ms` distal hand slaps (`table_hit`, `clap`, chopping, mosquito slap) from `80–250 ms` body deceleration. Safe across surfaces when monotonic! | `+0.25 s` | `< 0.02 ms` |
| **3. Multi-Burst & Periodicity** | `bursts_before` (`[-3.0, -0.2 s]`), `bursts_after` (`[+0.3, +T_post]`), `burst_regularity` (std of inter-peak spacing), `n_peaks_2g` | Crushes rhythmic/repeated ADLs: `clap`, `table_hit` (×3), `jump` (×3), `jog`, `wave`, kitchen chopping/pounding, AAC clapping exercises. Already cut public CV FA by `−17–19%` and LOPO FA by `−32%`! | `+T_post` | `< 0.03 ms` |
| **4. Angular-Velocity Envelope** | `gyro_peak_dps`, `gyro_mean_pre`, `gyro_after_dps`, `gyro_std_after`, `gyro_to_impact_ratio = gyro_rms_impact / (impact_dv + 0.2)` | `wave`, `arm_swing`, shaking water off hands, and vigorous gestures generate extreme sustained angular velocity relative to linear impact momentum; stay-down falls show sharp post-impact rotational drop (`gyro_after_dps → 0`). Immune to `gyro_sign`! | `+T_post` | `< 0.05 ms` |
| **5. Horizontal vs Vertical Energy Ratio** | `vert_energy_frac = E_vert / (E_vert + E_horiz)` over `[-1.0, +0.2 s]` using Rodrigues/Mahony $\hat{u}(t)$ | Claps, waves, door pushes, and mahjong tile slaps are predominantly **horizontal** ($E_\perp \gg E_\parallel$); standing/chair falls concentrate energy **vertically** ($E_\parallel$ high). | `+0.2 s` | `< 0.15 ms` |
| **6. Multi-Horizon Post-Impact Stillness & Orientation Stability** | `still_std_3s` (`+1.5–3 s`), `still_std_late` (`+3–6 s` / `+5–8 s`), `moving_frac_late`, `post_orient_drift_deg` ($\angle(\bar{\mathbf{a}}_{1.5..3}, \bar{\mathbf{a}}_{4..7})$), `turn_late_deg` ($\angle(\bar{\mathbf{a}}_{-1.5..-0.5}, \bar{\mathbf{a}}_{4..7})$) | Crushes **Capture-24 real-life daily wear** (~196 FA/day) and `stumble_recover` / `sit_hard` where movement resumes after 3 s. Stay-down falls keep low `still_std_late`, high `turn_late_deg`, and tiny `post_orient_drift_deg` (arm stays resting on floor). | `+5 to +8 s` (or 2-tier) | `< 0.05 ms` |
| **7. Post-Impact Gait Resumption (Spectral)** | Goertzel power at `1.0, 1.5, 2.0, 2.5 Hz` (`gait_band_power_post`) & zero-crossing rate of `|a|-1 g` over `[+2.0, +8.0 s]` | Immediately cancels false alarms if the wearer keeps walking (`stumble_recover`, `jog`, grabbing MRT pole while stepping). Micro-tremor/groaning on floor has almost zero coherent 1–2.5 Hz gait power. | `+6 to +8 s` | `< 0.08 ms` |
| **8. 30 s Pre-Fall Activity Context (Axis-Free Subset)** | Axis-free stats from `act_*` / rolling HAR: `pre30_mag_std`, `pre30_power_0.5_3`, `pre30_power_3_8`, `pre10_moving_frac` | **DO NOT use raw `sg_xgb.h` 4-class `act_label` until `AXES_DONE = true`!** Axis-free 30 s activity intensity safely flags continuous jogging/exercise vs quiet HDB walking/standing so confirmation can demand stricter stillness during MVPA. | `≤ 0 s` (pre-computed) | `~0 ms` (already computed) |

---

### 2.4 Wrist Placement & Geriatric Biomechanics Challenges

1. **Left vs Right Wrist & Dominant-Hand Artifacts:**
   - Wearing the watch on the **dominant wrist** increases false triggers 2–3× (chopping/pounding in kitchen, slapping mahjong tiles, swatting mosquitoes, hitting tables, grabbing MRT handrails).
   - **Data audit note:** P01 wore the watch on the **Right** wrist (40/41 rows) while P02/P03 wore the **Left** wrist (`progress.md:474`).
   - **Physics invariance check:** Moving a rigid watch from left wrist to right wrist is a **proper 3D rotation in SO(3)** (not a mirror reflection of the silicon IMU die!). Therefore, `gyro_sign` (+1 on this QMI8658) is an intrinsic hardware property and **all SO(3)-invariant features** (`|a|`, `|g|`, `turn`, `impact_dv`, `drop_gyro_m`, `v_down_gyro`, `vert_energy_frac`) remain physically identical on both wrists! By contrast, raw `x/y/z` features (`sg_xgb.h`) flip sign/axes and fail across wrists.
2. **Elderly Shuffling, Slow Collapses & Chair/Bed Slides:**
   - Frail seniors (65–85+) frequently suffer **orthostatic hypotension, syncope, or weak-knee slumps** (`fall_slow_collapse`, `fall_from_sitting`) where wrist impact is only **`1.8–3.0 g`** (19/873 public falls already missed Stage 1 `> 2.5 g`, and `protocol.json` flags `fall_slow_collapse` as `impact: false`).
   - *Design implication:* Test whether lowering Stage 1 to `2.0–2.2 g` (paired with a fast Stage 2 + multi-horizon stillness/orientation confirmation) recovers slow collapses without blowing Capture-24 FA/day. Also consider an optional **two-tier confirmation state machine**:
     - **Tier 1 (Immediate, `t = +3.0 s`):** High-confidence fall + clear stillness (`p_confirm ≥ θ_high`) → immediate "Are you okay?" check-in (fast help for severe falls!).
     - **Tier 2 (Borderline Wait, `t = +6.0–10.0 s`):** Ambiguous spike (`θ_low ≤ p_confirm < θ_high`) → watch stays **silently** monitoring for 3–7 extra seconds; if the wearer resumes walking/moving, **cancel silently** without ever waking the screen or bothering the ah gong / ah ma! If still down at `+8 s`, trigger the check-in.
3. **Soft-Tissue & Loose-Strap Coupling:** Older adults often have thinner wrists and prefer looser straps for comfort in Singapore's humid climate; loose straps add transient high-frequency rattle during impacts (attenuated well by the QMI8658 16.7 Hz LPF) and minor baseline orientation creep.

---

## 3. Validation & Safety Rules for Obj 4 (BME Clinical & Engineering Rigor)

### 3.1 Strict Zero-Leakage Validation Protocol

1. **Person-Split Integrity Across All Three Cohorts:**
   - **Public FallAllD + WEDA-FALL (38 people, 873 falls):** Strict 5-fold **GroupKFold by participant**. Stage 2, Confirmation, scalers, and thresholds fit strictly on the 4 training folds.
   - **Own Watch Recordings P01–P03 (110 clean kept trials: 45 falls, 53 hard non-falls, 12 Session A checks):** Strict **3-fold Leave-One-Person-Out (LOPO)**. Exclude `tid=50` (`EXCLUDE` note) and `tid=81` (`qc=bad`, 8 missing samples). Score **only post-`go_at` candidates**. Pick operating thresholds strictly via inner OOF on the 2 training participants (never peek at the held-out participant!).
   - **Capture-24 Real-Life Daily Wear (151 people, ~2,510 h):** Strict person-split CV. Capture-24 is **mandatory** for reporting **real-world False Alarms per 24 h (FA/day)** — scripted Session C alone cannot predict daily wear false alarm rates!
2. **Stratified Recall Reporting (Stay-Down vs Quick-Recovery Falls):**
   - Always report P01–P03 recall separately for:
     - **Critical Stay-Down Falls (42 trials):** `fall_forward`, `fall_backward`, `fall_side_left`, `fall_side_right`, `fall_trip`, `fall_from_sitting`, `fall_slow_collapse` — **primary safety metric**.
     - **Self-Recovery Falls (`fall_get_up`, 3 trials):** Person falls, counts to 5, and stands right back up on their own. Missing a `fall_get_up` under an extended 6–10 s stillness window is clinically acceptable (and aligned with `sg-elderly` / `sg-caregiver` anti-fatigue priorities), whereas missing a stay-down fall is unacceptable.
   - **Session A Check Trials (12 trials: `still_table`, `still_wrist`, `walk`, `arm_swing`):** Must achieve **0/12 false alarms** (zero-tolerance baseline sanity check).

### 3.2 Critical Dataset Artifacts (Must Be Accounted for in Modeling & Obj 4 Reporting)

| Dataset | Structural Artifact | Impact on Metrics | How Neon Swarm Must Handle It |
|---|---|---|---|
| **Own Session C (`clap`, `table_hit`, `sit_hard`, `floor_sit`, `jump`, `wave`)** | **Post-Action Freeze Artifact:** Trials last `15 s`; after performing "clap 5 times" or "hit table 3 times", participants naturally **freeze still waiting for the end beep**. | Makes end-of-burst `clap`, `table_hit`, and `sit_hard` appear **artificially still at `+3–10 s`**, masking the true false-alarm reduction of extended stillness windows! | Rely on **bursts-before + sharpness + horizontal/vertical energy** to reject Session C freezes, AND validate extended stillness (`5–10 s`) on **Capture-24** real wear (and future **Session D**). |
| **FallAllD + WEDA-FALL** | **Early Get-Up Artifact:** Young volunteers routinely get back up **3–5 s after falling** (`30%` already moving at `+5–8 s`, per `README.md` Part 8). | Artificially penalizes `5–10 s` stillness windows on public CV recall (causing `08_longer_after_window.ipynb` to fail on public data!). | Evaluate `5–10 s` stillness recall on **P01–P03 stay-down falls** (`20–25 s` lie-still protocol) while using FallAllD+WEDA to benchmark `≤ 3 s` Stage 2 + early confirmation recall. |
| **Capture-24** | **Accelerometer-Only (No Gyro), 20 Hz BW, UK Adult Cohort:** Cannot execute gyro features (`v_down_gyro`, `drop_gyro_m`, `gyro_after_dps` are `NaN`). | Tests accel-only / missing-gyro branch FA/day only; understates full 6-axis rejection on real watch! | Report Capture-24 FA/day with gyro features set to `NaN` (proving graceful accel-only floor), and flag **Session D (own 6-axis multi-hour daily wear)** as the required next validation gate. |
| **WEDA-FALL Sensor Ceiling** | **Hardware `±4 g` accel clipping** (`max |a| ≈ 6.93 g`). | Creates domain shift if unclipped QMI8658 `peak_g` is used carelessly. | Enforce monotonic constraints on impact amplitude/impulse and test clipped vs unclipped sensitivity explicitly. |

### 3.3 Firmware Safety & Fail-Safe Rules

1. **Zero Dropped Samples Under Load:** Enforce the `< 5 ms` Core 1 compute cap so `dropped == 0` during normal UI + monitoring. (Recommendation: port `silverguard-recorder.ino`'s PSRAM `TrackedCanvas` incremental flush to `latest-ui.ino` to further reduce `max_ui_us` jitter.)
2. **Lockout Safety (`LOCKOUT_CONFIRMED_ONLY`):** Currently `LOCKOUT_CONFIRMED_ONLY = 0` (`latest-ui.ino:135`), meaning a rejected bump locks out fall detection for 5 s — which lost **16/873 falls** in FallAllD/WEDA! `ml-engineer` should test releasing lockout once a rejected candidate is cleared (`LOCKOUT_CONFIRMED_ONLY = 1`) to recover recall at near-zero FA cost.
3. **Graceful Sensor-Calibration Degradation:** If `gyro_sign == 0` (uncalibrated watch) or a pre-spike slice is truncated after a gap, the model MUST fall back cleanly via `NaN` default branches without crashing or suppressing alarms.
4. **C/Python Bit-Parity Gate:** Any recommended model exported to C must pass automated verification against Python (`max |p_C - p_Py| ≤ 1e-3`, zero decision mismatches) on logged watch trials before flashing.

### 3.4 Mandatory Limitations to State in the Obj 4 BME Report

Every engineering summary and the final BME Major Project report MUST state transparently:

1. **Prototype PMT Disclaimer:** SilverGuard is an academic biomedical engineering prototype Personal Monitoring Technology (PMT), **not a Singapore Health Sciences Authority (HSA) registered medical device**, not certified to IEC 60601 / ISO 13485, and not intended for clinical diagnosis or as a standalone replacement for emergency response (`995`) or human caregiving.
2. **Young-Adult Mattress Proxy Limitation:** For ethical and participant safety reasons, all staged falls (FallAllD, WEDA-FALL, and own P01–P03 Session B) were performed by healthy young adults onto cushioned mats rather than real elderly falls onto hard Singapore HDB tiles. Mattress compliance lowers peak acceleration (though impulse `impact_dv` is conserved), and frail older adults exhibit slower gaits, weaker protective reflexes, and higher rates of low-impact syncopal collapses.
3. **Small Own-Watch Cohort & Missing Unscripted 6-Axis Daily Wear:** Own-watch validation currently covers **N = 3 participants (P01–P03)** on scripted Sessions A–C only. Fresh unseen participants (**P04–P06+**) and multi-hour unscripted **Session D** 6-axis wear in real Singapore daily environments (HDB kitchen, MRT/bus, kopitiam, AAC) are required to confirm real-world 6-axis FA/day before any community pilot.
4. **Axis Alignment Pending (`AXES_DONE = false`):** The 30 s activity classifier (`sg_xgb.h`) uses axis-dependent features and remains uncalibrated for watch axes until Stage 7 alignment wear is collected; therefore, the fall pipeline must remain 100% axis-free.
5. **Connectivity & Power Scope:** Alert delivery relies on indoor Wi-Fi + Cloud Run availability (no cellular/LTE modem on the Waveshare board; local fallback is an audible tone + 30 s screen countdown). Continuous Wi-Fi without modem sleep limits battery life and requires daily charging until firmware power management is optimized.
