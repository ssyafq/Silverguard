# SilverGuard — Final Fall-Detection Pipeline Recommendation (Neon Swarm)

> **Status:** **VERIFIED** (Independent Audit PASS after remediation — see [`docs/verification_report.md`](docs/verification_report.md))  
> **Target Hardware:** Waveshare **ESP32-S3-Touch-AMOLED-2.06** wrist PMT safety watch (`QMI8658` 50 Hz accel `±16 g` + gyro `±2048 dps`, 8 MB OPI PSRAM, 3.14 MB `huge_app` partition; current firmware `latest-ui.ino` at 92.3% flash / 236.1 KiB free)  
> **Regulatory Disclaimer:** SilverGuard is a Temasek Polytechnic Biomedical Engineering Major Project **prototype** Personal Monitoring Technology (PMT) wrist safety watch for older adults in Singapore. It is **not a certified or HSA-registered medical device** and does not contact emergency services (`995`).

---

## 1. Executive Recommendation

**Replace the current 3-second single-stage V2 confirmation pipeline (`C0`: `238.74 FA/day` on Capture-24, `39/53 [73.6%]` Hard NF FAs) with the Dual-Branch 6-DoF Depthwise Learned Two-Tier Confirmation Pipeline (`C3` Primary Recall-First `+5/+8 s`, paired with optional `C4` SG Low-FA Profile `+5/+10 s`).**

### Why This Architecture Wins
1. **Breaks the Real-Life Wrist False-Alarm Wall (-98.8% to -99.2% on Capture-24):**
   - Current Watch V2 (`C0`) triggers **`238.74 FA/day`** (median `189.97/day`, night `8.797/night`) across 151 people / `2,509.7 h` of Capture-24 real-life daily wear — causing immediate drawer abandonment in Singapore kopitiams, MRT rides, mahjong games, and Active Ageing Centres (`docs/sg_elderly_advisory.md`).
   - **`C3` (Primary Recall-First, `+5/+8 s`)** cuts Capture-24 real-life wear by **98.8%** to **`2.93 FA/day`** (median **`1.76 FA/day`**, night `0.305/night`) while **passing both hard clinical recall floors** on unseen P01–P03 LOPO: **`38/42 (90.5%)` stay-down falls** and **`11/12 (91.7%)` slow-collapse + fall-from-sitting**, with **`12/53 (22.6%)`** Hard NF FAs (down 3.3× from V2's `39/53`) and **`0/12`** Session A checks, at **`6.9 s` mean detection delay** (inside the 5–8 s SG wearer/caregiver sweet spot).
   - **`C4` (SG Low-FA / Daytime Active Profile, `+5/+10 s`)** uses the **exact same firmware footprint** (`VEC_RING=512`, `0 KB` PSRAM) and pushes Capture-24 mean FA/day down by **99.2%** to **`1.94 FA/day`** (median **`1.40 FA/day`**, night `0.305/night`) — squarely inside the `<= 1–2 FA/day` SG-viable target — with **`11/53 (20.8%)`** Hard NF FAs, trading 1 P03 `fall_from_sitting` trial (`37/42 = 88.1%` stay-down, `10/12 = 83.3%` slow+sit, `8.4 s` mean delay, `<= 10 s` hard cap).
   - **`C7` (`+16 g` Unclipped Mono-Safe `+5/+8 s`)** ties `C3` on recall (`38/42 [90.5%]`, `11/12 [91.7%]`) with slightly lower Capture-24 (`2.86 FA/day`, median `1.73/day`) at `0.41 ms/tick`, and is an excellent drop-in upgrade once Session D / P04–P06 native `±16 g` data grows (currently `C3` is preferred as primary because it avoids the minor WEDA `±4 g` vs QMI8658 `±16 g` unclipped-feature domain difference).
2. **Smaller and Safer Than Current Watch Firmware:**
   - Both `C3` (`45.3 KB` @ 9 B/node, `54.5 KB` @ 11 B/node) and `C4` (`45.5 KB` / `54.7 KB`) are **~19–28 KB SMALLER in flash than current Watch V2 (`73.2 KiB`)** and **3.3–4.0× below the `180 KB` hard cap**.
   - With `VEC_RING = 512` (`10.24 s`, 7 ch `float32`) plus `96 B` T1 scalar caching at `+5.0 s`, total ring SRAM is **`14.1 KB`** (**only `+1.2 KiB` net extra SRAM**, **`0 KB` PSRAM** — 16× below the `20 KB` net SRAM cap).
   - Worst-case Core 1 tick latency is **`0.38 ms/tick`** (`C3`/`C4`) — **> 13× below the `5.0 ms` hard cap**, preserving `dropped == 0` alongside `12.3 ms` QSPI UI flushes inside the 20 ms 50 Hz loop.
3. **Solves the `fall_get_up` UX Paradox Cleanly:**
   - Rather than firing disruptive alarms when a wearer stumbles and stands right back up (or silencing everything), the Two-Tier FSM separates **Stay-Down Falls** (critical alarm -> `"Are you okay?"` voice check-in -> Telegram if `help`/`none`) from **`fall_get_up`** (`1/3` alarmed where wearer stayed still for 5 s; `2/2` fast recoveries `tid 20` & `tid 108` silently logged as `recovered_fall` on the Caregiver Dashboard, with `0` missed stay-down falls mislogged and `5.26–5.30/day` silent recovery logs on Capture-24).

---

## 2. Verified Candidate Benchmark (`03_esp32_candidate_benchmark.ipynb` / `cache/benchmark_summary.csv`)

All candidates below were evaluated under **strict zero-leakage person splits** (P01–P03 LOPO, 38-person 5-fold FallAllD+WEDA CV, 151-person / `2,509.7 h` Capture-24 OOF with `919.0 h` night 23:00–06:00), **exact Own+C24 deployment-recipe parity**, **nested inner-CV thresholds on `C0`/`C1`**, and **zero NaN-gyro or WEDA `±4 g` clipping shortcuts** (verbatim from `cache/benchmark_summary.csv`):

| ID | Candidate Pipeline | Stay (42) | All (45) | Slow+Sit (12) | GetUp (Al/Log) | Hard NF (53) | PutDn (6) | Chk (12) | Pub All/StayT2% | Pub FA/h | C24 FA/day | C24 Med/d | C24 Nt/nt | C24 Rec/d | Delay (s) | Flash 9B/11B KB | SRAM+PSRAM KB | Tick ms | ESP32 Fit |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **C0** | Current Watch V2 (P4+score, +3s) | 41/42 (97.6%) | 44/45 (97.8%) | 12/12 (100.0%) | 3/0 | 39/53 (73.6%) | 1/6 | 0/12 | 92.9/99.8% | 48.31 | 238.74 | 189.97 | 8.797 | 0.00 | 3.0 | 62.7/75.8 | 7.0+0.0 | 0.17 | PASS |
| **C1** | Prior Best LOPO M4 (Bursts+Mono, +3s) | 41/42 (97.6%) | 43/45 (95.6%) | 12/12 (100.0%) | 2/0 | 24/53 (45.3%) | 1/6 | 0/12 | 89.1/97.8% | 16.75 | 116.97 | 102.81 | 5.469 | 0.00 | 3.0 | 62.7/75.8 | 7.0+0.0 | 0.17 | PASS |
| **C2** | Pruned Accel-Only Learned 2-Tier (100x4 S2, +5/+8s) | 37/42 (88.1%) | 38/45 (84.4%) | 10/12 (83.3%) | 1/2 | 13/53 (24.5%) | 1/6 | 0/12 | 42.8/69.3% | 10.89 | 2.95 | 2.04 | 0.358 | 5.26 | 5/8 (7.0) | 38.9/46.8 | 14.1+0.0 | 0.27 | PASS |
| **C3** | **Dual-Branch 6-DoF Depthwise Learned 2-Tier (+5/+8s) [PRIMARY]** | **38/42 (90.5%)** | **39/45 (86.7%)** | **11/12 (91.7%)** | **1/2** | **12/53 (22.6%)** | **1/6** | **0/12** | **42.8/69.7%** | **4.81** | **2.93** | **1.76** | **0.305** | **5.26** | **5/8 (6.9)** | **45.3/54.5** | **14.1+0.0** | **0.38** | **PASS** |
| **C4** | **Dual-Branch 6-DoF Depthwise Learned 2-Tier (+5/+10s, SG) [LOW-FA]** | **37/42 (88.1%)** | **38/45 (84.4%)** | **10/12 (83.3%)** | **1/2** | **11/53 (20.8%)** | **1/6** | **0/12** | **42.6/68.1%** | **5.18** | **1.94** | **1.40** | **0.305** | **5.30** | **5/10 (8.4)** | **45.5/54.7** | **14.1+0.0** | **0.38** | **PASS** |
| **C5** | Leaf-Wise (LGBM-equiv) Dual-Branch 6-DoF (+5/+8s) | 37/42 (88.1%) | 38/45 (84.4%) | 10/12 (83.3%) | 1/2 | 11/53 (20.8%) | 1/6 | 0/12 | 43.5/70.3% | 4.66 | 2.56 | 1.52 | 0.297 | 5.94 | 5/8 (6.7) | 43.1/51.7 | 14.1+0.0 | 0.40 | PASS |
| **C6** | Ultra-Compact Pruned 6-DoF (60x4 S2 + 35/40x3, +5/+8s) | 36/42 (85.7%) | 36/45 (80.0%) | 9/12 (75.0%) | 0/1 | 12/53 (22.6%) | 1/6 | 0/12 | 41.5/68.9% | 4.81 | 3.02 | 1.99 | 0.335 | 5.17 | 5/8 (7.8) | 30.6/36.6 | 14.1+0.0 | 0.37 | PASS |
| **C7** | Dual-Branch 6-DoF + Unclipped 16g Mono-Safe (+5/+8s) | 38/42 (90.5%) | 39/45 (86.7%) | 11/12 (91.7%) | 1/2 | 12/53 (22.6%) | 1/6 | 0/12 | 43.0/69.9% | 4.73 | 2.86 | 1.73 | 0.343 | 5.26 | 5/8 (6.9) | 45.3/54.5 | 14.1+0.0 | 0.41 | PASS |
| **C8a** | Tiny Pure-C 1D-CNN (h=12) Standalone + 2-Tier (5/8s) | 28/42 (66.7%) | 28/45 (62.2%) | 6/12 (50.0%) | 0/2 | 7/53 (13.2%) | 0/6 | 0/12 | 28.1/46.1% | 2.48 | 7.22 | 5.75 | 0.708 | 5.19 | 5/8 (7.8) | 35.1/40.5 | 20.0+0.0 | 4.79 | PASS |
| **C8b** | Hybrid Tiny 1D-CNN + C3 Dual-Branch GBDT (+5/+8s) | 38/42 (90.5%) | 39/45 (86.7%) | 11/12 (91.7%) | 1/2 | 9/53 (17.0%) | 1/6 | 0/12 | 42.8/69.7% | 3.76 | 2.48 | 1.59 | 0.274 | 5.26 | 5/8 (6.9) | 52.4/61.6 | 20.0+0.0 | 4.92 | PASS |

### Why Tiny 1D-CNN (`C8a`/`C8b`) and Ultra-Compact (`C6`) Were Rejected
- **Standalone Tiny 1D-CNN (`C8a`):** Collapses to `28/42 (66.7%)` stay-down recall, `6/12 (50.0%)` slow+sit, and `7.22 FA/day` on Capture-24 while burning `4.79 ms/tick` (right at the 5.0 ms wall).
- **Hybrid 1D-CNN + GBDT (`C8b`):** Matches `C3` recall (`38/42`) and trims 3 Hard NF FAs (`9/53`) and `0.45 FA/day` (`2.48` vs `2.93`), **but costs 13× more CPU (`4.92 ms` vs `0.38 ms` — dangerously close to the `5.0 ms` limit alongside 12.3 ms UI flushes)** and uses the full `20.0 KB` SRAM budget. Not worth the real-time dropout risk.
- **Ultra-Compact (`C6`):** Saves ~15 KB flash (`30.6 KB`), which is unnecessary since `C3`/`C4` already sit 3–4× under the 180 KB cap and smaller than current V2, while losing 2 stay-down falls (`85.7%`, below the `90%` floor).

---

## 3. Winning Architecture Deep Dive (`C3` / `C4`)

### Why the Breakthrough Worked (Data-Proven Signals from `01` & `02`)
1. **Resolving the Stillness Horizon Paradox (`01_data_audit_eda.ipynb`):**
   - Previous repo experiments (Part 8) rejected 5–10 s stillness checks because young FallAllD (`34.7%`) and WEDA (`69.4%`) volunteers got up early after staged falls.
   - Our audit proved that **Own Stay-Down Falls are `2.4%` moving at `+3..8 s` and `0.0%` moving at `+3..10 s`**, whereas **Capture-24 real-life spikes keep moving `89.9%–90.6%` of the time**. Extending confirmation to `+5/+8 s` (`C3`) or `+5/+10 s` (`C4`) with stay-down stratification immediately collapses Capture-24 false alarms by ~99%.
2. **Axis-Free (SO(3)-Invariant) High-Signal Physics (`02_feature_engineering_experiments.ipynb`):**
   - **Isolation & Periodicity (crushes `clap`, `table_hit`, `jump`, `wave`, SG *pai da* / kitchen chopping / mahjong):** `peak_dominance_3s` achieves **`0.910` AUC** on Own Stay-Down vs Hard NF (`1.000` vs `clap`, `0.984` vs `table_hit`, `0.922` vs Capture-24); `bursts_18g_total_5s` achieves **`0.887` AUC**; `post_gait_goertzel_5_10s` achieves **`0.969` AUC** vs Capture-24.
   - **Adaptive-Gain 6-DoF Mahony Gravity Tracker (`<= 1.5 s` drift limit):** Cuts impact gravity tracking error from `16.87° -> 5.82°` (Own), `18.76° -> 10.23°` (FallAllD), and `26.71° -> 19.94°` (WEDA) — stabilizing `drop_mahony_m`, `v_down_mahony`, and post-impact orientation drift (`post_orient_drift_3_8s_deg`) to reject `sit_hard` and `floor_sit`.
   - **Monotonic Physics Safety Constraints:** Strictly enforce `+1` on `impact_dv` and `eff_impact_dur_s`/`impact_width_*`, `-1` on post-impact stillness/bursts/ACF, and **never `-1` on `peak_g`**. Verified via HDB 10–16 g ceramic-tile stress test (`13/13 -> 13/13` unseen P01 falls retained, `med prob 0.959 -> 0.964`) and 20 Hz LPF invariance (`39/42` stay-down, `13/53` NF identically at 50 Hz and 20 Hz LPF).
3. **Dual-Branch Clean Fusion (Zero NaN-Gyro Shortcut):**
   - **Branch A (Accel-Only T1 `+5 s` & T2 `+8 s`/`+10 s`):** Trained across Public + Capture-24 (151 people) + Own with **0 gyro columns**, providing the rock-solid real-life stillness/periodicity/isolation filter.
   - **Branch B (6-DoF Gyro-Augmented GBDT):** Trained on Public + Own (where 6-DoF gyro exists) using Adaptive-Mahony descent (`drop_mahony_m`, `v_down_mahony`), `gyro_path_post3s_deg`, `gyro_after_dps`, and `turn_3_6s` (soft inside GBDT — avoiding hard `>= 20°` turn cutoffs that hurt `fall_trip`). On the real QMI8658 watch, both branches run causally in parallel (`+0.11 ms` vs accel-only `C2`, cutting Public FA/h from `10.89 -> 4.81 FA/h` and boosting Stay-Down recall `88.1% -> 90.5%` and Slow+Sit `83.3% -> 91.7%`).

### Two-Tier Watch State Machine (UX + Clinical Fit)
```text
[Stage 1: Peak |a| > 2.5 g] (protects slow collapses / sitting falls down to 3.20 g)
       │
       ▼
[Stage 2: Pruned 3-Class Accel GBDT (100 trees, depth 4)]  ──(below gate)──► Ignore
       │
       ▼ (At T1 = +5.0 s: compute & cache ~96 B T1 scalar features + g_e)
[Tier 1 Evaluation (+5.0 s): Accel T1 + 6-DoF Branch]
   ├── High-confidence obvious stay-down (p >= thr_high = 0.90) ──► 2 s gentle haptic pre-cancel ──► Voice Check-In ("Are you okay?")
   ├── Clear active recovery + high isolated impact (score>=0.88, dv>=2.8, low pre-bursts, moving>=0.15)
   │      └──► Silent Caregiver Dashboard Log (`recovered_fall`, no watch alarm, no Telegram)
   └── Borderline candidate ──► Silent wait to T2 (+8.0 s in C3 / +10.0 s in C4)
                                       │
                                       ▼ (Reads [+1.5..+8/+10 s] from VEC_RING=512 + cached T1 scalars)
                               [Tier 2 Evaluation (+8 s or +10 s)]
                                  ├── Sustained stillness & low gait ACF (p >= thr_t2) ──► 2 s haptic ──► Voice Check-In
                                  └── Wearer resumed moving / walking / gesturing ──► Auto-cancel silently (0 wearer annoyance)
```

---

## 4. Waveshare ESP32-S3-Touch-AMOLED-2.06 Firmware Integration Blueprint

Verified against `firmware/latest-ui/` (`docs/bme_hardware_spec.md` & `docs/verification_report.md`):

| Resource | Hard Cap (`#13`) | Current Watch V2 (`C0`) | Recommended `C3` (`+5/+8 s`) | Low-FA `C4` (`+5/+10 s`) | Engineering Notes |
|---|---|---|---|---|---|
| **Flash (Model + C FSM)** | `<= 180 KB` (`<= 120 KB` target) | `73.2 KiB` (`62.7 / 75.8 KB`) | **`45.3 KB` (9B) / `54.5 KB` (11B)** | **`45.5 KB` (9B) / `54.7 KB` (11B)** | Reclaims **~19–28 KB flash**! Retiring legacy shadow forest frees another ~80–120 KB. |
| **Ring Buffer SRAM** | `<= 20 KB` net extra | `7.0 KB` (+ duplicate scratch = `12.9 KiB`) | **`14.1 KB` (`+1.2 KiB` net)** | **`14.1 KB` (`+1.2 KiB` net)** | Drop duplicate `A/Gy` scratch; use `VEC_RING=512` (14.0 KiB) + `~96 B` T1 scalar cache. |
| **OPI PSRAM** | `<= 256 KB` | `0 KB` | **`0 KB`** | **`0 KB`** | Leaves >7.5 MB OPI PSRAM completely free for UI canvas & audio buffers. |
| **Core 1 CPU Tick (50 Hz)** | `< 5.0 ms` (`<= 3.0 ms` target) | `0.17 ms` | **`0.38 ms`** | **`0.38 ms`** | >13× margin under 5.0 ms alongside `12.3 ms` QSPI UI flushes (`dropped == 0`). |
| **Causality & Axis Safety** | 100% causal, SO(3)-invariant | Causal, axis-free | **Bit-for-bit PASS (`< 1e-3` SO(3))** | **Bit-for-bit PASS (`< 1e-3` SO(3))** | Safe for L/R wrist wear without waiting for `AXES_DONE=true` (`sg_xgb.h` raw labels NOT used). |

### Mandatory Firmware Implementation Details
1. **T1 Scalar Feature Caching (`~96 B`) Inside `VEC_RING = 512`:** At `T1 = +5.0 s`, compute and store all pre-impact / T1 scalars (`bursts_18g_pre5s`, `peak_dominance_3s`, `impact_dv`, Mahony descent, and the 3-float reference gravity vector `g_e`) while `[-5.0..+5.0 s]` (`500 <= 512` samples) is resident in the ring. At `T2 = +8.0 s` or `+10.0 s`, only `[+1.5..+10.0 s]` (`<= 425 <= 512` samples) is needed.
2. **Packed 9 B/Node GBDT Export + Boot Self-Test:** Pack `default_left` into the `feat` byte (`9 B/node + 2 B/tree`), use two-pass `float32` variance, and add boot self-test vectors asserting `|C - Python| <= 1e-3` across both T1 and T2 outputs.
3. **Mode Toggle (`C3` vs `C4`) With Minimal Overhead:** Because `C3` (`+5/+8 s`) and `C4` (`+5/+10 s`) share the exact same Stage 2, T1, 6-DoF branch, and `VEC_RING=512`, caregivers can optionally toggle between **Recall-First (`C3`, default)** and **Active Daytime Low-FA (`C4`)** if desired (only the small T2 accel confirmation tree differs, ~6–8 KB).
4. **Wearer UX Enhancements (`#11`, `#12`):** Add a **2-second gentle haptic pre-cancel cue** before playing the loud spoken `"Are you okay?"` check-in (eliminating kopitiam/MRT *paiseh*), keep mic strictly event-triggered (never always-on), log `recovered_fall` silently to Firestore/Dashboard, and preserve the red `"Can't see"` disconnect banner and non-medical-device disclaimer.

---

## 5. Honest Trade-Offs, Gaps & Limitations (Mandatory for Obj 4 BME Report)

1. **Simulated Falls & Small Own Sample Size (`n = 3`):** All 45 own falls (`42` stay-down, `3` `fall_get_up`) were staged onto a mattress by 3 healthy young teammates (`P01–P03`), not older adults falling onto HDB ceramic/terrazzo tiles. Mattress cushioning reduces peak `g` (though impulse `impact_dv` is conserved, and our monotonic constraints verified 10–16 g tile safety). Global FSM thresholds (`thr_high=0.90`, `THR_T2_8S=0.64`, `THR_T2_10S=0.65`) were fixed rather than nested per-fold due to `n = 3` (28 stay-down falls/train fold).
2. **Capture-24 Lacks Gyroscope (`Accel-Only` Real-Life Floor):** Capture-24 (`151` people, `2,509.7 h`) provides accel only. While our Dual-Branch design guarantees zero NaN-gyro shortcuts, the real-life **6-DoF** FA/day on our watch (including **night-time `0.305/night`** vs the `<= 0.1–0.2/night` caregiver goal) is an accel-only upper bound and must be measured on real 6-axis watch wear.
3. **Remaining Hard Non-Falls & Session C Freeze Artifact:** Session C hard non-falls fell 3.3× (`73.6% -> 20.8–22.6%`), just shy of the `<= 20%` target, largely because scripted participants froze completely still after `sit_hard` (3/6) and `table_hit` (2–3/6) (`med moving_frac_3_8s = 0.000`). One unworn watch **`put_down`** (`tid 30`, `gyro_after = 0.52 dps`) still triggers (`1/6` vs `0/6` goal) and should be targeted with an explicit low-pre-impact-motion / charging-dock heuristic during Session D validation.
4. **Public Lab Dataset (`FallAllD + WEDA`) Recall Drop (`42.8%` All / `69.7%` Stay-T2):** Heavy Capture-24 real-life negative calibration (`40k` daily spikes) + 8–10 s stillness cuts Public FA/h **10×** (`48.31 -> 4.81 FA/h`), but lowers public lab recall because `34.7%` (FallAllD) to `69.4%` (WEDA) of lab volunteers stand up or fidget within 3–8 s of landing on a mattress.
5. **Non-Medical-Device Prototype Status:** SilverGuard is an academic BME prototype PMT watch. It must never be marketed or presented as an HSA-registered medical device or a replacement for emergency services (`995`) or human caregiving.

---

## 6. Concrete Next Validation & Deployment Roadmap

1. **Collect Fresh Unseen `P04–P06` + Multi-Hour `Session D` 6-Axis SG Daily Wear:** Record at least 3 unseen participants (falls + Session C) AND 24–72+ hours of real-life QMI8658 6-axis wear in Singapore contexts (kitchen chopping, mahjong, AAC clapping, MRT/bus rides, low sofa sitting, overnight sleep, watch put-downs) to lock thresholds without peeking and measure true 6-DoF FA/day and night FA/night (`<= 0.1/night` goal).
2. **Export `C3` (and Optional `C4` Profile) to `firmware/latest-ui/`:** Implement `VEC_RING=512` + `96 B` T1 scalar cache, Adaptive-Mahony quaternion tracker, packed 9 B/node GBDT tables, and boot parity self-test (`|C - Python| <= 1e-3`); flash and verify `dropped == 0` and `< 0.5 ms` measured `max_model_us` on COM8.
3. **Shadow-Mode Field Test Before Cutover:** Run `C3` alongside V2 (or log `recovered_fall` events to Firestore) during Session D wear, verify Telegram false-alert rate (`<= 1–2/week`) and end-to-end fall-to-Telegram latency (`<= 50–60 s`), and add the 2-second haptic pre-cancel prompt before voice playback.
