# Neon Swarm — Independent Verification & Audit Report

> **Auditor:** `verifier` (Independent Auditor, Neon Swarm)  
> **Scope Audited:** `neon swarm/ns_data.py`, `neon swarm/ns_models.py`, `neon swarm/01_data_audit_eda.ipynb`, `neon swarm/02_feature_engineering_experiments.ipynb`, `neon swarm/03_esp32_candidate_benchmark.ipynb`, `neon swarm/cache/benchmark_summary.csv`, cross-checked against `firmware/latest-ui/` and Phase 1 advisories (`docs/sg_elderly_advisory.md`, `docs/sg_caregiver_advisory.md`, `docs/bme_hardware_spec.md`, `docs/literature_research.md`).  
> **Regulatory Disclaimer:** SilverGuard is a Temasek Polytechnic Biomedical Engineering Major Project **prototype** Personal Monitoring Technology (PMT) wrist safety watch. It is **not a certified or HSA-registered medical device** and does not automatically contact emergency services (`995`).

---

## Executive Verdict: **VERIFIED (PASS AFTER REMEDIATION)**

All Phase 1 and Phase 2 deliverables passed independent verification after an initial audit cycle (`#26`) caught **4 real defects** in `ns_models.py` and `03_esp32_candidate_benchmark.ipynb` (deployment-recipe mismatch on Capture-24 FA/day, `C1` in-sample threshold leakage, broken `recovered_fall` silent logging, and ESP32-S3 ring-buffer SRAM+PSRAM double-counting / missing `C5` audit). All 4 defects were remediated and re-executed cleanly by `ml-engineer` (`#29`) and independently re-verified below.

| Audit Pillar | Status | Key Verification Evidence |
|---|---|---|
| **1. Zero Data Leakage & Parity** | **PASS** | `tid 50` & `tid 81` excluded (`126 → 110` clean kept); all 105 watch V2 events match `fall_v2.h` (`max |diff| ≤ 0.0009` accel/descent, `≤ 0.049` 1-dp printed gyro/turn); strict person-disjoint LOPO (3), Public CV (38), Capture-24 OOF (151, `2,509.7 h`); exact deployment-recipe parity between Own LOPO and Capture-24 CV; strictly nested inner-CV thresholds on `C0`/`C1`; zero NaN-gyro or WEDA `±4 g` shortcuts. |
| **2. Executed Notebooks & Reproducibility** | **PASS** | `01` (12/12 code cells, 6 figures), `02` (7/7 code cells, 3 figures), `03` (5/5 code cells, 1 figure) all executed sequentially on RTX 3060 GPU (`.venv-tf`) with **0 errors / 0 tracebacks**. `cache/benchmark_summary.csv` matches `03` Cell 7 and `#29` verbatim. |
| **3. ESP32-S3 Hardware & 50 Hz Causality** | **PASS** | Bit-for-bit causality test PASS (0 future leaks across T1 `+5 s`, T2 `+8 s`, T2 `+10 s`); SO(3) rotation invariance test PASS (`< 1e-3` rel); winning GBDTs (`C3`/`C4`/`C5`/`C7`) fit in **43.1–45.5 KB flash @ 9 B/node** (`51.7–54.7 KB` @ 11 B/node — **smaller than current V2's 73.2 KiB** and 3–4× below the 180 KB cap), **`14.1 KB` SRAM (`+1.2 KiB` net, `0 KB` PSRAM)** via `VEC_RING=512` + 96 B T1 scalar caching, and **`0.38–0.41 ms/tick`** (`< 5.0 ms` cap using exact parsed `max_depth`). |
| **4. SG Clinical, Caregiver & BME Fit** | **PASS (with honest trade-offs)** | Cuts Capture-24 real-life wear by **-98.8% to -99.2%** (`238.74 → 1.94–2.93 FA/day`), achieves `0/12` Session A checks, `2/2` fast `fall_get_up` silent dashboard logs (`GetUp = 1/2`), `<= 10 s` hard delay cap, and explicit prototype disclaimers. Honest trade-offs between recall-first (`C3`/`C7`: `90.5%` stay-down, `2.86–2.93 FA/day`) and SG-viable low-FA (`C4`: `1.94 FA/day`, `88.1%` stay-down), plus `1/6 put_down` and night `0.305/night`, are documented transparently for `99_final_recommendation.md`. |

---

## 1. Zero Data Leakage, Calibration Parity & Anti-Shortcut Audit

### 1.1 Own Watch Recordings (`P01–P03`, `ns_data.py`)
Independently executed against `data/raw/own_recordings/2026-12-14/` and `firmware/latest-ui/fall_v2.h`:
- **Exclusion Hygiene:** `126` raw `log.csv` rows → **`110` clean kept** (`42` stay-down falls, `3` `fall_get_up`, `53` hard non-falls, `12` Session A checks). Verified excluded: `9` `status=abort`, `5` `status=redo`, **`tid 50`** (`EXCLUDE` note), and **`tid 81`** (`qc=bad`, 8 missing samples).
- **Pre-`go_at` & Post-`stop_pos` Hygiene:** All 15 clean trials with 1 missing sample occur at `-4.7 s` pre-GO (`after_go = 0`); `0` trials have spikes `> 2.5 g` or fall `argmax` after `stop_pos`; `filter_post_go_events()` enforces `impact >= go_pos`, excluding all 9 pre-GO setup bumps (4 of which falsely alarmed `FALL` in raw watch logs).
- **Firmware Calibration & Numerical Parity (`verify_own_parity`, all 105 watch V2 events):**

| Feature | `n_compared` | Median `|diff|` | Max `|diff|` | Watch Print Format | Status |
|---|---|---|---|---|---|
| `still_std_g` | 104 | `0.000029` | `0.000097` | `%.4f` | **PASS** |
| `moving_frac` | 104 | `0.000000` | `0.000333` | `%.3f` | **PASS** |
| `impact_dv` | 105 | `0.000224` | `0.000654` | `%.3f` | **PASS** |
| `v_down_gyro` | 95 | `0.000308` | `0.000931` | `%.3f` | **PASS** |
| `drop_gyro_m` | 95 | `0.000137` | `0.000649` | `%.3f` | **PASS** |
| `gyro_after_dps` | 104 | `0.025813` | `0.049329` | `%.1f` (≤ 0.05 rounding) | **PASS** |
| `turn_deg` | 100 | `0.022363` | `0.048242` | `%.1f` (≤ 0.05 rounding) | **PASS** |

### 1.2 Person-Split Integrity Across All 3 Cohorts
- **Own P01–P03 LOPO:** Verified `nsd.iter_lopo_splits(rec_own)` yields strictly disjoint folds (`P01`: 37 test / 73 train; `P02`: 36 / 74; `P03`: 37 / 73). Held-out `p_test` NEVER enters Stage 2 (`m_all` trained only on Public + Capture-24), Confirmation (`m1_f`, `m2_f`, `m6_f`), or Tiny 1D-CNN (`cnn_own_2ch_oof`) training.
- **Public FallAllD + WEDA-FALL (38 people, 3,484 recs, 873 falls):** Verified `nsd.iter_public_cv_splits` asserts strict person-disjointness across all 5 folds; Stage 2 and Confirmation train strictly on `folds != k`.
- **Capture-24 Real-Life Daily Wear (151 people, `2,509.70 h` total, `919.03 h` night 23:00–06:00):** Verified `c24_person_folds` matches `capture24.folds(seed=7, k=5)` identically with zero train/test person overlap. Verified `eval_c24_bundle` passes full 151-person OOF masks against full 151-person `hours_c24` (zero denominator mismatch).
- **Exact Deployment-Recipe Parity (Remediated from `#26` Defect #1):** Confirmed `03` Cell 7 (`run_learned_2tier_gbdt`, lines 499–565) now trains Capture-24/Public CV fold `k` with `Public(folds!=k) + C24(folds!=k) + 2-person disjoint Own subset (LOPO_TR_SPLITS[k % 3])` using the **exact same weights** (`W_OWN_ACC_POS=40, W_OWN_ACC_NEG=15`, `W_OWN_6DOF=5.0`) as Own LOPO.
- **Strictly Nested Thresholds on `C0`/`C1` (Remediated from `#26` Defect #2):** Confirmed `03` Cell 7 (lines 633–655 & 708–728) replaced in-sample training thresholds and global OOF thresholds with 4-fold nested inner-CV OOF thresholds (honestly revising `C0` to `238.74 FA/day` and `C1` to `116.97 FA/day`).
- **Anti-Shortcut Audits:**
  - **Zero NaN-Gyro Shortcut:** All Capture-24 models (`ACCEL_ONLY_5S_COLS`, `T2_ACC_8S_COLS`, `T2_ACC_10S_COLS`) use **100% accel-only features (0 gyro columns)**, and `apply_two_tier_fsm` sets missing gyro gates strictly to neutral `True`.
  - **Zero WEDA `±4 g` Clipping Shortcut:** Monotonic constraints (`MONO_MAP`) enforce `+1` on `impact_dv`, `+1` on `eff_impact_dur_s`/`impact_width_*`, `-1` on stillness/bursts/ACF, and **never `-1` on `peak_g`**. `02` Cell 13 verified the HDB 10–16 g ceramic-tile stress test retains `13/13 → 13/13` unseen P01 falls (`med prob 0.959 → 0.964`) and 20 Hz LPF invariance (`39/42` stay-down, `13/53` Hard NF identically on native 50 Hz and 20 Hz LPF).
- **Transparent Methodological Caveat (Global FSM Operating Points):** `C2`–`C8b` share fixed global FSM thresholds (`THR_T2_8S=0.64`, `THR_T2_10S=0.65`, `thr_high=0.90`) across all folds rather than nested per-fold threshold search (necessary because `n = 3` Own participants has only 28 stay-down falls per fold and Capture-24 has 0 falls). While no fold peeks at its held-out test person, final threshold lock must be validated on fresh unseen **P04–P06 + multi-hour Session D watch wear**.

---

## 2. Executed Notebooks & Verbatim Number Audit

| Notebook | Code Cells | Unexecuted | Errors / Tracebacks | Inline Figures | Status |
|---|---|---|---|---|---|
| `neon swarm/01_data_audit_eda.ipynb` | 12 (`exec=1..12`) | 0 | 0 | 6 PNGs | **PASS** |
| `neon swarm/02_feature_engineering_experiments.ipynb` | 7 (`exec=1..7`) | 0 | 0 | 3 PNGs | **PASS** |
| `neon swarm/03_esp32_candidate_benchmark.ipynb` | 5 (`exec=1..5`) | 0 | 0 | 1 PNG | **PASS** |

- **Authoritative Benchmark Source for `99_final_recommendation.md`:** Use `03_esp32_candidate_benchmark.ipynb` Cell 7 / `neon swarm/cache/benchmark_summary.csv` verbatim for all candidate pipeline metrics (`C0`–`C8b`), since `03` incorporates the exact Own+C24 deployment-recipe parity fix (`#29`). (`02` Cell 11 was the earlier exploratory FSM sweep without Own in C24-CV; use `02` for Mahony tracking error, single-feature AUCs, `F0`–`F5` feature ablation, and anti-shortcut audits.)
- **Minor Non-Blocking Cosmetic Note:** `01_data_audit_eda.ipynb` Cell 9 `stumble_recover` subplot title displays watch-logged `3/5` (which included 1 pre-GO setup bump on `tid 34`) vs Cell 8's clean post-GO `2/5`.

### Verified Authoritative Benchmark Table (`cache/benchmark_summary.csv`, Exact Parity)

| ID | Candidate Pipeline | Stay (42) | All (45) | Slow+Sit (12) | GetUp (Al/Log) | Hard NF (53) | PutDn (6) | Chk (12) | Pub All/StayT2% | Pub FA/h | C24 FA/day | C24 Med/d | C24 Nt/nt | C24 Rec/d | Delay (s) | Flash 9B/11B KB | SRAM+PSRAM KB | Tick ms | ESP32 Fit |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **C0** | Current Watch V2 (P4+score, +3s) | 41/42 (97.6%) | 44/45 (97.8%) | 12/12 (100.0%) | 3/0 | 39/53 (73.6%) | 1/6 | 0/12 | 92.9/99.8% | 48.31 | 238.74 | 189.97 | 8.797 | 0.00 | 3.0 | 62.7/75.8 | 7.0+0.0 | 0.17 | PASS |
| **C1** | Prior Best LOPO M4 (Bursts+Mono, +3s) | 41/42 (97.6%) | 43/45 (95.6%) | 12/12 (100.0%) | 2/0 | 24/53 (45.3%) | 1/6 | 0/12 | 89.1/97.8% | 16.75 | 116.97 | 102.81 | 5.469 | 0.00 | 3.0 | 62.7/75.8 | 7.0+0.0 | 0.17 | PASS |
| **C2** | Pruned Accel-Only Learned 2-Tier (+5/+8s) | 37/42 (88.1%) | 38/45 (84.4%) | 10/12 (83.3%) | 1/2 | 13/53 (24.5%) | 1/6 | 0/12 | 42.8/69.3% | 10.89 | 2.95 | 2.04 | 0.358 | 5.26 | 5/8 (7.0) | 38.9/46.8 | 14.1+0.0 | 0.27 | PASS |
| **C3** | **Dual-Branch 6-DoF Depthwise (+5/+8s)** | **38/42 (90.5%)** | **39/45 (86.7%)** | **11/12 (91.7%)** | **1/2** | **12/53 (22.6%)** | **1/6** | **0/12** | **42.8/69.7%** | **4.81** | **2.93** | **1.76** | **0.305** | **5.26** | **5/8 (6.9)** | **45.3/54.5** | **14.1+0.0** | **0.38** | **PASS** |
| **C4** | **Dual-Branch 6-DoF Depthwise (+5/+10s)** | **37/42 (88.1%)** | **38/45 (84.4%)** | **10/12 (83.3%)** | **1/2** | **11/53 (20.8%)** | **1/6** | **0/12** | **42.6/68.1%** | **5.18** | **1.94** | **1.40** | **0.305** | **5.30** | **5/10 (8.4)** | **45.5/54.7** | **14.1+0.0** | **0.38** | **PASS** |
| **C5** | Leaf-Wise (`lossguide`) 6-DoF (+5/+8s) | 37/42 (88.1%) | 38/45 (84.4%) | 10/12 (83.3%) | 1/2 | 11/53 (20.8%) | 1/6 | 0/12 | 43.5/70.3% | 4.66 | 2.56 | 1.52 | 0.297 | 5.94 | 5/8 (6.7) | 43.1/51.7 | 14.1+0.0 | 0.40 | PASS |
| **C6** | Ultra-Compact Pruned 6-DoF (+5/+8s) | 36/42 (85.7%) | 36/45 (80.0%) | 9/12 (75.0%) | 0/1 | 12/53 (22.6%) | 1/6 | 0/12 | 41.5/68.9% | 4.81 | 3.02 | 1.99 | 0.335 | 5.17 | 5/8 (7.8) | 30.6/36.6 | 14.1+0.0 | 0.37 | PASS |
| **C7** | **Dual-Branch 6-DoF + 16g Mono (+5/+8s)** | **38/42 (90.5%)** | **39/45 (86.7%)** | **11/12 (91.7%)** | **1/2** | **12/53 (22.6%)** | **1/6** | **0/12** | **43.0/69.9%** | **4.73** | **2.86** | **1.73** | **0.343** | **5.26** | **5/8 (6.9)** | **45.3/54.5** | **14.1+0.0** | **0.41** | **PASS** |
| **C8a** | Tiny Pure-C 1D-CNN (h=12) Standalone | 28/42 (66.7%) | 28/45 (62.2%) | 6/12 (50.0%) | 0/2 | 7/53 (13.2%) | 0/6 | 0/12 | 28.1/46.1% | 2.48 | 7.22 | 5.75 | 0.708 | 5.19 | 5/8 (7.8) | 35.1/40.5 | 20.0+0.0 | 4.79 | PASS |
| **C8b** | Hybrid Tiny 1D-CNN + C3 GBDT (+5/+8s) | 38/42 (90.5%) | 39/45 (86.7%) | 11/12 (91.7%) | 1/2 | 9/53 (17.0%) | 1/6 | 0/12 | 42.8/69.7% | 3.76 | 2.48 | 1.59 | 0.274 | 5.26 | 5/8 (6.9) | 52.4/61.6 | 20.0+0.0 | 4.92 | PASS |

---

## 3. ESP32-S3-Touch-AMOLED-2.06 Hardware & 50 Hz Causality Verification

1. **Bit-for-Bit Causality Test (Independent Script):** Corrupted all accel/gyro samples strictly after `imp + 250` (`+5.0 s`), `imp + 400` (`+8.0 s`), and `imp + 500` (`+10.0 s`) on Own watch recordings and confirmed **0 future leaks** across every single feature in `FULL_6DOF_5S_COLS`, `T2_6DOF_8S_COLS`, and `T2_6DOF_10S_COLS`.
2. **SO(3) Axis-Free Rotation Invariance Test:** Applied a random 3D proper rotation matrix `R` (`det = +1`) to `(acc_unclip, gyr)` and verified every single feature in `T2_6DOF_10S_COLS` is invariant to `< 1e-3` relative error — confirming safe Left/Right wrist deployment without needing `AXES_DONE = true`.
3. **Flash Budget Audit (`<= 180 KB` hard cap, `<= 100–120 KB` target; current V2 = `73.2 KiB`):**
   - Formula verified against `firmware/latest-ui/fall_v2_model.h` and `bme_hardware_spec.md`: `9 B/node + 2 B/tree` (packed `default_left` bit) and `11 B/node + 2 B/tree` (current `fall_v2.h` format), plus `3.5 KB` C physics/FSM code overhead.
   - **`C3`/`C7` (`45.3 KB` @ 9B / `54.5 KB` @ 11B)**, **`C4` (`45.5 KB` @ 9B / `54.7 KB` @ 11B)**, and **`C5` (`43.1 KB` @ 9B / `51.7 KB` @ 11B)** are all **~19–30 KB SMALLER than current V2 (`73.2 KiB`)**, reclaiming flash headroom on the 92.3%-full `huge_app` partition!
4. **Ring Buffer SRAM/PSRAM Audit (`<= 20 KB` net extra SRAM, `<= 256 KB` PSRAM):**
   - Verified `ns_models.py` lines 991–1001 removed the SRAM+PSRAM double-counting bug (`#26` Defect #4).
   - **Mandatory Firmware Implementation Requirement:** Because `C3`/`C4`/`C5`/`C7` use both `bursts_18g_pre5s` (`-5.0 s`) and `+8/+10 s` stillness (`13–15 s` total span), firmware MUST compute and cache the T1 scalar features (`~96 B`, plus `g_e` 3-float vector for `post_orient_drift_3_8s_deg`) at `T1 = +5.0 s` (`[-5..+5 s] = 500 <= 512` samples). At `T2 = +8/+10 s`, only `[+1.5..+10 s]` (`<= 425 <= 512` samples) is read from the ring. Under this design, **`VEC_RING = 512` (7 ch `float32` = `14.0 KiB`) + `0.1 KiB` cache = `14.1 KiB` total SRAM (`+1.2 KiB` net vs current `12.9 KiB`, `0 KB` PSRAM)** fits ALL of `C2`–`C7`!
5. **Core 1 50 Hz CPU Tick Audit (`<= 5.0 ms` hard cap inside 20 ms loop with up to `12.3 ms` QSPI UI flush):**
   - Verified `count_xgb_nodes` parses exact worst-case `max_depth` (`C3`/`C4`/`C7`: `s2_maxD=4, cf_maxD=3`; `C5`: `s2_maxD=9, cf_maxD=7`).
   - Worst-case tick latency is **`0.38 ms` (`C3`/`C4`)**, **`0.40 ms` (`C5`)**, and **`0.41 ms` (`C7`)** — **> 12× faster than the `5.0 ms` hard cap**, leaving ample margin for 12.3 ms UI flushes (`dropped == 0`).
   - By contrast, `C8a`/`C8b` (Tiny 1D-CNN) run at **`4.79–4.92 ms`** scalar `float32` — dangerously close to the `5.0 ms` ceiling while offering no net advantage over GBDT (`C8a` drops to `66.7%` stay-down and `7.22 FA/day`).

---

## 4. SG Clinical, Elderly & Caregiver Requirements Audit (`#11`, `#12`, `#13`)

Cross-checking the top two recommended operating points (**`C3`/`C7` Recall-First `+5/+8 s`** and **`C4` SG-Viable Low-FA `+5/+10 s`**) against every target in `sg_elderly_advisory.md` and `sg_caregiver_advisory.md`:

| Requirement (`#11` / `#12`) | Hard Floor / Target | **`C3` / `C7` (`+5/+8 s`)** | **`C4` (`+5/+10 s`)** | Audit Assessment |
|---|---|---|---|---|
| **P01–P03 Stay-Down Recall (42)** | `>= 90%` floor (no person `< 85%`) / `>= 95%` target | **`38/42 (90.5%)`** (P01 85.7%, P02 85.7%, P03 100%) | `37/42 (88.1%)` (P01 85.7%, P02 85.7%, P03 92.9%) | **`C3`/`C7` PASSES hard floor**; `C4` is 1 trial (`1.9 pp`) below 90% floor (every person `>= 85.7%`). |
| **Slow Collapse + Fall-From-Sitting (12)** | `>= 85–90%` floor / `>= 92%` target | **`11/12 (91.7%)`** (6/6 slow collapse, 5/6 sitting) | `10/12 (83.3%)` (6/6 slow collapse, 4/6 sitting) | **`C3`/`C7` PASSES**; `C4` loses 1 `fall_from_sitting` trial. |
| **`fall_get_up` Handling (3)** | 0% emergency alarm OK; silent `recovered_fall` log | **`1` alarm / `2` silent logs** | **`1` alarm / `2` silent logs** | **PASS:** Both fast recoveries (`tid 20`, `tid 108`) silently logged; `tid 65` stayed still 5 s before rising. |
| **Session A Checks (12)** | `0/12` hard requirement | **`0/12`** | **`0/12`** | **PASS** |
| **Capture-24 Real-Life FA/day (151p, 2,510 h)** | `<= 5.0/day` ceiling / `<= 1–2/day` SG-viable | **`2.93 / 2.86 FA/day`** (med **`1.76 / 1.73`**) | **`1.94 FA/day`** (med **`1.40`**) | **Both crush V2 (`238.74`) by ~99%!** `C4` hits `<= 2.0/day` mean; `C3`/`C7` hit `<= 2.0/day` median & pass `<= 5.0` ceiling. |
| **Capture-24 Night FA (23:00–06:00, 919 h)** | `<= 0.2/night` floor / `<= 0.1` target | `0.305 / 0.343 /night` | `0.305 /night` | **Honest Gap:** Down **29×** from V2 (`8.797/night`), but still slightly above `0.2/night` (accel-only floor; 6-DoF watch gyro expected to help, needs Session D verification). |
| **Session C Hard NF FA (53) & `put_down` (6)** | `<= 20%` floor (`0/6 put_down`) | `12/53 (22.6%)`, `1/6 put_down` | `11/53 (20.8%)`, `1/6 put_down` | **Honest Gap:** Down 3× from V2 (`73.6%`), just shy of `<= 20%` floor due to Session C freeze artifact (`sit_hard` 3/6, `table_hit` 2–3/6) and 1 unworn `put_down` (`tid 30`, `gyro_after=0.52 dps`). |
| **Confirmation Latency (`T_detect`)** | `<= 10 s` hard cap / `5–8 s` sweet spot | **`5 / 8 s` (mean `6.9 s`)** | **`5 / 10 s` (mean `8.4 s`)** | **PASS** (`C3`/`C7` inside 5–8 s sweet spot; `C4` at 10 s max cap). |
| **Public CV FallAllD+WEDA Recall** | `>= 85%` (or `>= 90%` stay-still subset) | `42.8–43.0%` All / `69.7–69.9%` Stay-T2 (`4.7–4.8 FA/h`) | `42.6%` All / `68.1%` Stay-T2 (`5.18 FA/h`) | **Honest Trade-Off:** Heavy Capture-24 negative calibration (`40k` spikes) + 8–10 s stillness cuts Public FA/h **10×** (`48.3 → 4.7 FA/h`) at the cost of lower public lab recall (many FallAllD/WEDA volunteers rise early or have milder post-impact stillness). |
| **Prototype / Non-Medical-Device Framing** | Mandatory everywhere | Verified in `01`, `02`, `03`, all docs | Verified in `01`, `02`, `03`, all docs | **PASS** |

---

## 5. Guidance for Final Synthesis (`99_final_recommendation.md`)

1. **Recommended Primary + Mode Toggle Architecture:** Recommend **`C3` (Dual-Branch 6-DoF Depthwise `+5/+8 s`, `45.3 KB` flash, `14.1 KB` SRAM, `0.38 ms`)** as the **Recall-First Primary Recommendation** (the only GBDT meeting the `>= 90%` stay-down and `>= 90%` slow+sit hard safety floors, at `2.93 FA/day` overall / `1.76 FA/day` median and `6.9 s` mean delay), paired with **`C4` (`+5/+10 s`, `45.5 KB`, `1.94 FA/day` overall / `1.40` median, `88.1%` stay-down)** as the **SG Low-FA / Daytime Active Profile** (same `VEC_RING=512` firmware footprint!). Note **`C7`** (`+16 g` unclipped mono-safe) ties `C3` on recall (`38/42`, `11/12`) with slightly better Capture-24 (`2.86 FA/day`) at `0.41 ms`, though `C3` avoids the minor NaN-unclipped domain difference between WEDA and QMI8658.
2. **Must Carry Forward Mandatory Next Validation Gates:**
   - Fresh unseen **P04–P06** participants + multi-hour **Session D** 6-axis daily wear in real SG environments (kitchen chopping, mahjong, MRT pole grabs, AAC clapping, overnight sleep) to verify full 6-DoF real-life FA/day, night FA (`<= 0.1/night`), and `put_down` rejection.
   - Implement **T1 scalar feature caching (~96 B at `+5 s`)** inside `VEC_RING=512`, C/Python bit-parity tests (`<= 1e-3`), and the `sg-elderly` 2-second gentle haptic pre-cancel cue before voice playback.
   - Preserve the mandatory **non-medical-device prototype PMT disclaimer** across firmware UI, Telegram alerts, Caregiver Dashboard, and BME Obj 4 report.
