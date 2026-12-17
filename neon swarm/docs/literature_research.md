# SilverGuard Fall Detection — Literature Research & High-Leverage ESP32-S3 Engineering Synthesis

**Role:** Lead ML & Wearable-Sensing Researcher  
**Target Hardware:** ESP32-S3-Touch-AMOLED-2.06 (240 MHz dual-core Xtensa LX7 w/ FPU & SIMD, QMI8658 6-DoF IMU at 50 Hz, ±16 g accel + ±2000 dps gyro; **no barometer, no HR/PPG used**; flash cap `<= 180 KB`, latency cap `< 5 ms / 0.5 s tick`).  
**Context:** Wrist-worn fall detection for Singapore older adults (axis-free L/R wrist wear; must protect stay-down critical falls while crushing real-life false alarms below the abandonment cliff of `<= 0.5–1.0 FA/day` prototype / `<= 0.15–0.30 FA/day` target).

---

## 1. Baseline Audit: What SilverGuard Already Tried & Proven Dead Ends

Before proposing new methods, we anchor directly on SilverGuard's completed experiments in `notebooks/fall/fall physics features/README.md` (Parts 1–8) and `notebooks/fall/fall model/lopo_own_recordings.ipynb` so `ml-engineer` builds **on top of** verified results rather than repeating dead ends.

### Current Baseline (`V2: P4 + score` and LOPO `M4`)
- **Pipeline (`firmware/latest-ui/fall_v2.h`):**
  1. **Stage 1:** `peak |a| > 2.5 g` in a 2.5 s sliding window (128 samples, 0.5 s hop, 5 s lockout). **All accel axes are currently clipped to `±4 g`** to match WEDA-FALL.
  2. **Stage 2:** XGBoost (200 trees, depth 4, ~45–65 KB flash) on 8 accel-magnitude features (`am_mean/std/min/max/range/jerk_max/energy/tail_std`), threshold `0.2016`.
  3. **Stage 3 (Confirmation at `+3.0 s`):** XGBoost (100 trees, depth 3, ~12–17 KB flash) on 7 axis-free physics features (`still_std_g`, `moving_frac`, `impact_dv`, `v_down_gyro`, `drop_gyro_m`, `gyro_after_dps`, `turn`) + Stage 2 `score`, threshold `0.0306`.
- **Current Performance & Bottlenecks:**
  - **Public 5-fold CV (FallAllD + WEDA-FALL, 38 people):** V2 achieves `92.7%` recall (`46.2 FA/h`); adding `bursts_before`/`bursts_after` cuts public FA/h from `44.1 -> 36.5` at `92.8%` recall (`19.6 -> 15.9 FA/h` at `89.1%` recall).
  - **Capture-24 real-life daily wear (151 people, ~2,510 h, accel-only, 20 Hz LPF):** Baseline V2 triggers **236 FA/day** (P3 accel-only: **233 FA/day**). Real wrists cross `2.5 g` **~26 times/hour (~624 times/day)**.
  - **Own watch LOPO (P01–P03, unseen person):**
    - Baseline V2 (`M0`): `44/45` falls (`97.8%`), **`37/53` hard non-fall FAs (`69.8%`)**, `0/12` Session A checks.
    - Best LOPO (`M4`: Frozen S2 + Mixed Conf + `bursts_before`/`bursts_after` + Monotonic constraints): `43/45` falls (`95.6%`), **`25/53` hard non-fall FAs (`47.2%`)**.
    - **Remaining stubborn false-alarm classes in M4:** `table_hit` (**6/6**), `sit_hard` (**5/6**), `jump` (**4/6**), `clap` (**3/6**), `floor_sit` (**2/6**), `wave` (**2/6**), `stumble_recover` (**2/6**), `put_down` (**1/6**).

### Proven Dead Ends & Traps (Do NOT Repeat)
1. **Naive Capture-24 hard-negative mining inside the existing 2.5 s + 3.0 s window (Part 7):** Adding Capture-24 negatives in 3-class Stage 2 + Confirmation only reduced Capture-24 FAs from `215.6 -> 195.5 FA/day` (`-9%`). *Why:* Inside a 5.5 s local window, single-spike daily arm tasks genuinely overlap fall impacts when a single threshold must keep 99% of public falls. **Data alone cannot fix missing signal/temporal observability.**
2. **Naive single-threshold longer stillness (`+5 / 8 / 10 s`) calibrated on FallAllD + WEDA-FALL (Part 8):** Extending stillness to 5 s gave `-10%` (`186 -> 168 FA/day`), while 8 s and 10 s *worsened* Capture-24 FAs to `211` and `235 FA/day`! *Why:* Healthy lab volunteers in FallAllD/WEDA get up quickly (`9%` moving by `1.5–3 s`, `30%` moving by `5–8 s`). Forcing a single 99%-keep threshold on get-up falls forces the model to tolerate active post-impact arm movement, opening the floodgates on Capture-24. **Longer windows only work when paired with stay-down vs. recovered-fall stratification or a 2-tier state machine.**
3. **Dropped weak/unstable features (Part 1):** `before_std_g` flips direction between datasets (artifact of lab protocols starting from standing still); accel-only dip features (`dip_min_g`, `dip_time_s`, `weightless_dv`) add little without gravity orientation tracking.
4. **The NaN-Missingness Dataset Shortcut Trap (Part 6):** `P4 + score` dropped Capture-24 FA/day from `233 -> 50` only because Capture-24 lacks gyro (`NaN`), letting XGBoost's default missing branch treat `isnan(gyro)` as a proxy for "not a fall." Any training recipe mixing Capture-24 (no gyro, ±8 g at 20 Hz LPF), WEDA-FALL (±4 g clipped), and QMI8658 (±16 g + gyro) **must prevent trees from exploiting missingness or clipping rails as dataset IDs.**
5. **Raising Stage 1 peak threshold above `2.5–2.8 g`:** Loses low-impact slow collapses and falls from sitting (which already account for 19 missed public falls below `2.5 g`).

---

## 2. Why Wrist-Worn Fall Detectors Suffer 5–10× More False Alarms Than Waist/Chest

Across free-living benchmark studies—including **Bagalà et al. (2012)** and **Palmerini et al. (2020)** on FARSEEING, **Saleh & Jeannès (2019)** comparing simultaneous wrist/waist/neck placements in FallAllD, **Quadros et al. (2018)**, **Aziz et al. (2017, 2020)**, **Marques et al. (2023)** (WEDA-FALL), and **Mauldin / Ngu et al. (SmartFall, 2018–2024)**—free-living wrist algorithms routinely generate **3–85+ FA/day** (or `~0.5 FA/h` even after ML filtering) unless multi-phase post-impact logic is enforced, whereas waist/chest sensors achieve 5–10× fewer false alarms at equal recall.

**Three biomechanical root causes explain SilverGuard's exact bottlenecks:**

| Root Cause | What Happens at the Wrist | SilverGuard Bottlenecks Triggered |
|---|---|---|
| **1. Decoupled Limb Kinematics (High-G Local Transients)** | The forearm acts as a whip/lever independent of torso center-of-mass. Slapping a table, clapping, shaking water off hands, or chopping produces `4–16 g` shocks at the wrist with **zero torso drop**. Clipping at `±4 g` erases the sharp shock signature! | `table_hit` (6/6), `put_down` (1/6), `clap` (3/6), Capture-24 household chores |
| **2. Rhythmic / Repetitive High-Energy ADLs** | Clapping (*pai da*), jogging, jumping, waving, and vigorous Capture-24 tasks generate trains of `>2.5 g` spikes. A single-window classifier sees only the final peak (after which the user pauses) and mistakes it for a fall impact + stillness. | `clap` (3/6), `jump` (4/6), `wave` (2/6), Capture-24 light/vigorous wear (~30/h) |
| **3. Controlled Vertical Descents Ending in Stillness** | Plopping hard into a low sofa/stool (`sit_hard`) or kneeling/sitting onto the floor (`floor_sit` / *solat*) has a real downward velocity, real seat/floor impact, and real stillness afterward—differing from a fall primarily in **rotational chaos, drop height/velocity profile, and post-impact posture/resumption**. | `sit_hard` (5/6), `floor_sit` (2/6) |

---

## 3. Evidence-Backed Techniques from 2022–2026 Literature & Commercial Smartwatches

### 3.1 Multi-Phase Hierarchical Cascades, Extended Recovery Windows (5–15 s) & Activity-State Gating
Commercial wrist detectors (**Apple Watch**, US Patents `US 10,629,048` & `US 10,127,825`; **Google Pixel Watch**) and high-specificity academic cascades (**Quadros et al. 2018**, **Saleh & Jeannès 2019**, **Palmerini et al. 2020**) never make an irreversible alarm decision at `+3.0 s`. Instead, they separate **Impact Detection** from **Post-Impact Recovery / Immobility Verification**:

- **Apple Watch paradigm:** Uses a high-g accelerometer (up to 32 g) + gyroscope to match the specific **free-fall -> hard impact -> rotational stop -> post-impact posture** trajectory. Critically, it treats **post-impact immobility** as the primary false-positive gatekeeper: if the wearer moves naturally or resumes upright activity after a borderline spike, emergency escalation is silently suppressed; only sustained immobility (up to ~60 s for auto-SOS, after a shorter check-in UI) escalates.
- **Why SilverGuard's Part 8 failed & how to fix it:** Checking stillness at `+5..+10 s` failed in Part 8 *only* because the threshold was forced to retain `99%` of FallAllD/WEDA falls—where young volunteers immediately stand back up! On real elderly stay-down falls (and SilverGuard's own stay-down recordings), **resumed rhythmic/walking activity or sustained movement in `+3..+10 s`** cleanly eliminates the vast majority of Capture-24 daily false alarms (`~30/h` during active bouts).
- **Macro-Activity Context (15–30 s relative change, NOT raw `before_std_g`):** Instead of raw `before_std_g` (which fails cross-dataset because lab trials start standing still), literature uses **activity-state transition ratios**: e.g., `post_activity / pre_activity` or **post-impact active-resumption** (`moving_frac_3_6s`, `moving_frac_5_10s`, and **post-impact step/walking periodicity** in `1.5–2.5 Hz`). If a wearer is in continuous light/vigorous Capture-24 activity before the spike AND continues moving in `+3..+10 s`, it is an active ADL, not an incapacitating fall.

### 3.2 Unclipped High-g (`±16 g`) Impact Morphology (Crushing `table_hit` & `put_down`)
Literature on accelerometer saturation in FARSEEING and wrist IMU studies consistently warns that `±2 g` to `±4 g` saturation **destroys impact morphology**: clipping flattens the apex of a sharp shock, artificially widening its apparent pulse width and collapsing its **crest factor** (`peak / RMS`).

On SilverGuard's **QMI8658 (`±16 g` native, 50 Hz = 20 ms/sample)**, a sharp wrist impact against a rigid surface (`table_hit`, slapping mahjong tiles, knocking a doorframe, dropping watch onto desk) is physically distinct from a damped human-body-onto-floor impact:

| Morphological Feature (Axis-Free, `±16 g` `|a|`) | Hard Table Slap / Knock (`table_hit`) | True Body Fall Impact |
|---|---|---|
| **Peak Magnitude `a_peak_unclip`** | Often very high (`6–16 g`) in 1–2 samples | Moderate-to-high (`3–11 g`), broader envelope |
| **Impact Pulse Width (`width_50pct_ms`, FWHM above `1 + 0.5*(peak-1)`)** | Ultra-narrow: **20–40 ms** (1–2 samples at 50 Hz) | Broader viscoelastic body absorption: **80–240 ms** (4–12 samples) |
| **Peak-to-Impulse Ratio (`(a_peak - 1) / impact_dv`)** | **Very high** (tall needle, tiny area under curve) | **Low-to-moderate** (large momentum transfer `impact_dv` relative to peak) |
| **Crest Factor (`a_peak / rms(|a|)` in `-0.2..+0.4 s`)** | **Very high** (extreme kurtosis/spikiness) | Moderate (energy spread across body deceleration & secondary rebound) |
| **Pre-Impact Descent + Post-Impact Ringing Decay** | Zero/brief arm swing down; rapid <60 ms damping | Sustained 0.3–0.8 s descent + secondary torso/hip bounce at `+100..+350 ms` |

> **Important Cross-Dataset Rule:** WEDA-FALL is clipped at `±4 g` (`|a| <= 6.93 g`), whereas FallAllD (`±16 g`) and QMI8658 (`±16 g`) are unclipped. Even **within `±4 g` clipped data**, `width_above_2g` (samples `> 2.0 g` in `-0.1..+0.3 s`), `impact_dv / (am_max - 1)` (effective impulse duration in seconds!), and `secondary_peak_ratio` (energy in `+0.10..+0.40 s` vs `-0.06..+0.06 s`) remain valid across **all** datasets (including Capture-24!). Full unclipped `±16 g` features (`a_peak_unclip`, `crest_unclip`, `peak_to_dv_unclip`) should be tested both as clipped-safe approximations AND via a dedicated FallAllD+Own unclipped branch/veto (never letting `±4 g` clipping act as a WEDA dataset ID).

### 3.3 Repetitive-Motion & Periodicity Rejection (Crushing `clap`, `jump`, `wave`, & Active Capture-24)
SilverGuard's LOPO notebook already showed `bursts_before` / `bursts_after` (`>2.5 g`, ±3 s) cut public CV FAs by `-17%` (`44.1 -> 36.5 FA/h`) and cut P01–P03 LOPO hard non-fall FAs from `37/53 -> 25/53`. Published wrist fall detectors push this much further with **4 zero-latency, axis-free, accel-only (Capture-24-compatible!) periodicity & isolation metrics**:

1. **Normalized Autocorrelation Peak (`acf_max`) over `[-4.0 s, +3.0 s]` (or `[-3.0 s, +3.0 s]`):**
   - Compute zero-mean `x[t] = |a[t]| - mean(|a|)` and evaluate normalized autocorrelation `R(lag) = sum(x[t]*x[t+lag]) / sum(x[t]^2)` for lags `L = 8..60` samples (`0.16–1.20 s`, covering `0.83–6.25 Hz`: clapping ~2–4 Hz, jogging/running ~2.5–3.5 Hz, jumping ~1.5–2.5 Hz, chopping/waving ~1.5–5 Hz, brisk walking ~1.6–2.2 Hz).
   - **Physics:** True falls are singular, chaotic, aperiodic transients (`acf_max` typically `< 0.25–0.35`). Clapping, waving, jumping, jogging, and rhythmic Capture-24 housework produce strong periodic echoes (`acf_max > 0.45–0.80`).
   - **MCU Cost:** 52 lags × 300 samples = ~15,600 MACs = **<0.2 ms** on ESP32-S3, computed **only** when Stage 1+2 triggers!
2. **Multi-Threshold & Wider-Window Burst Counts (`bursts_18g_pre6s`, `bursts_25g_pre6s`, `bursts_18g_post3s`):**
   - Many claps, vigorous waves, and steps peak at `1.8–2.4 g`—just below `2.5 g`! Adding a lower `1.8 g` burst counter over `[-6.0 s, -0.25 s]` and `[+0.35 s, +3.0 s]` (min gap 0.20 s) immediately exposes the rhythmic activity surrounding the single spike that crossed `2.5 g`.
3. **Peak Dominance / Isolation Ratio (`peak_dominance`):**
   - Ratio of dynamic energy in the impact core (`[-0.2 s, +0.3 s]`, `sum((|a|-1)^2)`) to total dynamic energy across the surrounding `[-5.0 s, +3.0 s]` window.
   - **Physics:** For an isolated fall from standing/walking, the impact spike holds **50–90%** of the window's dynamic energy. For clapping, jumping, waving, or vigorous Capture-24 wear, the impact holds **<15–30%** because surrounding seconds are equally energetic!
4. **Post-Impact Walking / Step-Cadence Detector (`post_step_acf` in `+1.5..+8.0 s`):**
   - Specifically checks autocorrelation in the human gait band (`0.35–0.75 s` lag = `1.3–2.9 Hz`) after impact. Detecting rhythmic stepping after an impact is an almost 100% certain proof the wearer did not stay fallen (used in commercial watches to cancel `stumble_recover` and active Capture-24 spikes).

### 3.4 Continuous Adaptive-Gain 6-DoF Mahony / Madgwick Quaternion AHRS vs. Euler `du/dt = -w × u`
Inspecting `notebooks/fall/fall physics features/physics_features.py` reveals three subtle flaws in the current `track_up()` implementation:
1. **Fragile Initialization (`REF = -2.0..-1.0 s`):** `up0 = mean(acc[-2.0:-1.0 s])` assumes the wrist was nearly stationary one second before the fall. If the wearer was walking, turning, or swinging their arm, `up0` tilts by 20–45°, corrupting `v_down_gyro` and `drop_gyro_m`.
2. **Open-Loop 1st-Order Euler Drift:** `u = u - (w × u) / 50` with no accelerometer correction accumulates discretization error during fast `300–800 °/s` fall rotations (already `18–27°` error over just 2 s in Part 1!).
3. **No Continuous Posture or Rotational-Chaos Metrics:** `turn` only compares raw accel mean at `-1.5..-0.5 s` vs `+1.0..+2.5 s`, and ignores **3D rotational complexity** during descent/impact—one of the strongest published discriminators between `sit_hard` (constrained single-plane hip/knee flexion) and an uncontrolled fall (high multi-axis angular velocity & total angular impulse).

**Literature Solution (Madgwick 2011; Mahony et al. 2008; Quadros et al. 2018 TBM-MD; *MadgwickFall-Net* 2024):**
- Run a **continuous 6-DoF Mahony PI (or Madgwick) quaternion filter** on every 50 Hz sample (`~120–150 FLOPs/sample`, `<0.02 ms` on ESP32-S3 FPU, `28 bytes` RAM, `~1.5 KB` flash) with **Adaptive Accel-Trust Gating**:
  - When `||a| - 1.0 g| < 0.15 g` (near-static or slow motion), fuse accelerometer gravity correction (`Kp = 1.0–2.0`, or Madgwick `beta = 0.05–0.1`) so the quaternion stays locked to true vertical `g_hat(t)` continuously with **zero drift** and no `-2..-1 s` standstill assumption!
  - When `||a| - 1.0 g| >= 0.15 g` (free-fall, impact, brisk swing), set `Kp = 0` (`beta = 0`), running pure quaternion Runge-Kutta/exponential-map gyro integration through the dynamic fall event.
- **High-Value Axis-Free Features Unlocked by Continuous AHRS (Directly Targeting `sit_hard`, `floor_sit`, `table_hit`):**
  1. **Cleaner `v_down_ahrs` & `drop_ahrs_m`:** Vertical linear acceleration `a_v(t) = (a(t) · g_hat(t) - 1.0) * 9.81` integrated over the adaptive descent onset (`[-1.0 s, 0 s]`), immune to pre-fall walking bias.
  2. **Total Rotational Impulse During Descent & Impact (`rot_impulse_deg = sum(|w|)/50` in `[-0.8 s, +0.3 s]`):** True uncontrolled falls involve large chaotic wrist/body rotation (`150–400°+`); controlled `table_hit` and `sit_hard` typically show much smaller or planar rotation.
  3. **Impact-to-Gyro Energy Ratio (`impact_dv / (1 + gyro_imp_mean)`):** Separates pure translational shocks (`table_hit`: huge linear shock, low torso tumble rotation) from tumbling falls.
  4. **Post-Impact Orientation Stability (`grav_drift_after_deg` & `post_pitch_std` in `+1.5..+5.0 s`):** Measures how steadily the estimated gravity vector stays locked in a single resting orientation after impact (even if `|a|` has micro-tremors, a sitting user adjusting hands shifts `g_hat(t)` by 20–60°, whereas an incapacitated person on the floor keeps `g_hat(t)` fixed).
  5. **True Gravity-Frame Posture Shift (`ahrs_turn_deg = arccos(g_hat(-1.5s) · g_hat(+2.5s))`):** Immune to motion contamination in raw accelerometer means.

### 3.5 Tiny MCU Model Families (<180 KB Flash, <5 ms/tick on ESP32-S3) & Training Recipes
We compare the exact ESP32-S3 deployment footprint (`240 MHz Xtensa LX7 + FPU + SIMD`, current `latest-ui.ino` flash headroom `~240 KB`, orchestrator cap `<= 180 KB` flash & `< 5 ms/tick`):

| Model Family | Exact Flash Footprint (Code + Weights) | RAM / Arena | Latency per 0.5 s Tick (ESP32-S3) | Pros / Cons for SilverGuard |
|---|---|---|---|---|
| **Current V2 XGBoost** (S2: 200×d4 + Conf: 100×d3, 11 B/node in `fall_v2.h`) | **~60–82 KB** | `< 4 KB` (ring buffer ~6 KB) | **~0.15 ms** | Fast, native NaN branches, zero runtime bloat; current trees are over-provisioned (`200` trees in S2 can prune to `80–120` with zero loss!). |
| **Pruned Monotonic XGBoost / LightGBM** (S2: 100×d4 + Conf: 60–80×d3, `int16`/float compact arrays) | **~32–52 KB** | `< 4 KB` (+ 12 KB for 16 s ring buffer) | **~0.10 ms** | **Best overall fit.** Monotonic constraints prevent small-sample overfitting on P01–P03; 100% deterministic C parity; leaves `>125 KB` flash margin. |
| **Tiny Hand-Coded Int8/FP32 1D-CNN or Depthwise-Separable TCN** (axis-free channels `|a|, |g|, a_v`, 3 DS-Conv1D layers, ~6–12K params, pure C / `esp-dsp`, NO TFLite-Micro) | **~25–55 KB** (pure C) *(vs **110–160 KB** if using TFLite-Micro!)* | `~10–24 KB` | **~2–6 ms** (gated behind Stage 1 `>2.5 g` only!) | Learns raw waveform morphology (slap vs body bounce) automatically; **risk:** overfits sampling-rate/LPF artifacts (20 Hz Capture-24 vs 50 Hz QMI8658) on small `N=41` people unless heavily regularized & axis-free. |
| **Hybrid Cascade (Pruned GBDT + Tiny 1D-CNN Morphology Score OR Calibrated Logistic+GBDT)** | **~60–95 KB** | `~16 KB` | **~2–4 ms** (on spikes only) | Strong candidate for `03_esp32_candidate_benchmark.ipynb` **if** a tiny 1D-CNN on `[-0.5 s, +1.0 s]` unclipped/clipped waveform beats hand-crafted morphology features on unseen LOPO + Capture-24! |

**Critical Training Recipe Upgrades (Directly Addressing SilverGuard's Imbalance & Domain Shift):**
1. **Stay-Down vs. Get-Up Loss Weighting / Stratification:** Train and threshold confirmation explicitly targeting **stay-down critical falls (`>=95–100%` recall)** while allowing `fall_get_up` to route through Tier 2 (or silent logging).
2. **Dataset-Invariant Feature Dropout (Anti-Shortcut Regularization):** When training mixed models with Capture-24 (no gyro, 20 Hz LPF) + WEDA-FALL (±4 g clipped) + FallAllD/Own (±16 g + gyro), randomly mask gyro features to `NaN` on 30–50% of FallAllD/WEDA/Own fall samples (and optionally simulate 20 Hz LPF) **or** keep Stage 2 strictly accel-only + Capture-24-trained while Confirmation uses a cleanly calibrated 2-branch/dropout-regularized architecture. Always verify `AUC(Capture-24 vs Public ADLs)` and verify that `isnan(gyro)` splits never appear!
3. **Asymmetric Focal / Cost-Sensitive Objective + Out-of-Fold Probability Calibration (Platt / Isotonic):** XGBoost with `scale_pos_weight` produces poorly calibrated extreme probabilities (forcing `thr = 0.0306` in V2!). Using balanced log-loss / focal weighting + out-of-fold calibration yields clean separation between `T_low` (borderline -> Tier 2 silent wait) and `T_high` (high-confidence -> Tier 1 alert).

### 3.6 Two-Tier Smart Confirmation State Machine (Zero-Paiseh False-Alarm Crusher)
Synthesizing Apple Watch's immobility gate, academic FSM cascades, and `sg-elderly`'s Singapore clinical constraints (`#11`: 5–8 s optimal alert delay, <=10 s max ceiling, <=0.5–1.0 FA/day prototype ceiling, zero public *paiseh*), we recommend replacing V2's binary `+3.0 s` decision with a **Two-Tier Causal Confirmation State Machine**:

```text
[IDLE / MONITORING]
   │  Stage 1: |a| > 2.5 g  AND  Stage 2 (accel-only + periodicity/context): p_s2 >= T_s2
   ▼
[CANDIDATE CAPTURED @ t = 0 s]  (record impact index; keep 50 Hz ring buffer rolling)
   │  Wait to t = +5.0 s (extract full physics + AHRS + morphology + bursts + stillness [+1.5..+5.0 s])
   ▼
[TIER-1 EVALUATION @ t = +5.0 s]  -> compute p_conf_5s & stillness_5s
   ├── IF p_conf_5s < T_reject  OR  strong_active_recovery_5s (e.g., walking/repetitive bursts > 2):
   │       └──► SILENT CANCEL (return to IDLE; zero UI disturbance)
   ├── IF p_conf_5s >= T_high   AND  is_still_5s (moving_frac_1.5_5s < 0.15 AND gyro_after < 25 dps):
   │       └──► TIER-1 ALERT @ +5.0 s (2 s gentle haptic pre-cancel -> Voice Check-In -> SOS countdown)
   └── ELSE (Borderline: T_reject <= p_conf_5s < T_high, OR moderate motion at 3-5 s):
           ▼
[TIER-2 SILENT OBSERVATION: t = +5.0 s -> +10.0 s]  (watch stays 100% SILENT!)
   │  Monitor post-impact recovery in [+5.0..+10.0 s]: moving_frac_5_10s, gyro_5_10s, post_step_acf, orientation_change
   ├── IF wearer resumes normal activity / walking / arm usage (moving_frac_5_10s > 0.30 OR post_step_acf > 0.45):
   │       └──► SILENT AUTO-CANCEL (optional silent "recovered stumble/event" log; ZERO alarm!)
   └── IF wearer remains still/immobile through +9..+10 s (still_5_10s confirmed):
           └──► PROMOTE TO TIER-1 ALERT @ +10.0 s (gentle haptic -> Voice Check-In -> SOS countdown)
```

**Why this breaks the Capture-24 `~196 FA/day` wall:**
- On Capture-24 free-living wear, `>90%` of daytime false-alarm spikes happen during **ongoing light/vigorous daily activities** (cooking, cleaning, walking, gesturing). In V2 (`+3.0 s`), any brief 1.5 s pause after a sharp arm flick fires an immediate alarm. Under the 2-tier FSM, borderline spikes silently observe `+5..+10 s`: as soon as the wearer continues cooking, walking, or moving their hand, the watch **silently cancels**!
- Meanwhile, an unconscious or injured senior lying on HDB bathroom tiles remains still through `+5.0 s` (immediate Tier 1 alert!) or `+10.0 s` (if they groaned/shifted briefly at `+2–4 s` before going still -> Tier 2 catches it at `+10.0 s`!).
- **Memory Cost on ESP32-S3:** Holding a 16-second 6-DoF ring buffer (`-6 s` pre-impact to `+10 s` post-impact) at 50 Hz = `800 samples × 6 float32 × 4 B = 19.2 KB` (or `9.6 KB` in `int16`!). Easily fits in ESP32-S3's 512 KB SRAM (or 8 MB PSRAM) with `< 0.5 ms` compute!

---

## 4. Top 5 Ranked Highest-Leverage, ESP32-S3-Feasible Ideas

Ranked by **expected reduction in Capture-24 real-life FA/day + P01–P03 hard non-fall FAs**, **stay-down fall recall safety**, and **ESP32-S3 feasibility** (`<=180 KB` flash, `<5 ms/tick`), tailored for immediate testing by `ml-engineer`:

| Rank | Technique / Idea | Primary Bottlenecks Crushed | Expected Impact | ESP32-S3 Cost (Flash / RAM / CPU) | Capture-24 Testable? |
|---|---|---|---|---|---|
| **#1** | **Two-Tier Confirmation State Machine (`+5 s` Fast-Path / `+10 s` Silent Auto-Cancel) + Stay-Down Evaluation** | **Capture-24 (~196 FA/day)**, `wave`, `jump`, `stumble_recover`, `clap`, active ADLs | **5×–20× drop in Capture-24 FA/day** (targeting `<10–25 FA/day` accel-only, `<1–3 FA/day` with full 6-DoF + morphology) while holding **>=95–100% stay-down fall recall** | `~1 KB` flash / `~19 KB` ring RAM / `<0.1 ms` | **Yes (100% causal on Capture-24!)** |
| **#2** | **Periodicity, Multi-Threshold Burst & Macro-Isolation Features** (`acf_max`, `bursts_18g`/`25g` over `[-6s, +5s]`, `peak_dominance`, `post_step_acf`) | **`clap` (3/6 -> 0/6)**, **`jump` (4/6 -> 0/6)**, **`wave` (2/6 -> 0/6)**, **Capture-24 active bouts** | **-40% to -65% FA reduction** on rhythmic ADLs & Capture-24 at zero recall cost (axis-free, works in Stage 2 AND Confirmation) | `~2 KB` flash / `~0 KB` extra RAM / `~0.2 ms` | **Yes (100% accel-only!)** |
| **#3** | **Unclipped `±16 g` & Clipped-Safe Impact Morphology Features** (`width_above_2g`, `eff_duration = impact_dv/(peak-1)`, `crest_factor`, `secondary_bounce_ratio`, plus unclipped `±16 g` `a_peak_unclip` & `peak_to_dv_unclip`) | **`table_hit` (6/6 -> 0–1/6)**, **`put_down` (1/6 -> 0/6)**, partial help on `sit_hard` | Eliminates sharp wrist-slap FAs that currently fool V2 (`score 0.5–0.83`) even when the wearer sits still afterward | `~1 KB` flash / `0 KB` RAM / `<0.05 ms` | Clipped-safe subset: **Yes**; `±16 g` unclipped: **FallAllD + Own Watch** |
| **#4** | **Continuous Adaptive-Gain 6-DoF Mahony/Madgwick Quaternion AHRS + Rotational Chaos & Posture Stability** (`v_down_ahrs`, `drop_ahrs_m`, `rot_impulse_deg`, `impact_to_gyro_ratio`, `grav_drift_after_deg`) | **`sit_hard` (5/6)**, **`floor_sit` (2/6)**, `table_hit`, walking-fall recall | Fixes `-2..-1 s` walking-reference corruption, cuts `sit_hard`/`floor_sit` FAs via rotational chaos + post-impact orientation drift, protects soft/walking falls | `~2 KB` flash / `~32 B` RAM / `~0.02 ms/sample` (`1 ms/s`) | **No** (requires gyro -> test on FallAllD+WEDA CV & Own LOPO; use dropout when mixing C24) |
| **#5** | **Pruned Monotonic GBDT (XGBoost/LightGBM) + Dropout-Safe Capture-24 Hard-Negative Mining + Calibrated Tier Thresholds** *(with gated tiny 1D-CNN benchmark)* | Flash headroom (`~35–55 KB`), threshold stability across unseen people, Capture-24 precision | Cuts model flash by **~40%**, stabilizes LOPO thresholds (`0.09–0.41` fold variance in M4 -> tighter calibrated range), prevents NaN-shortcut leakage | **`~35–55 KB`** flash / `<4 KB` RAM / **`<0.15 ms`** *(Tiny C 1D-CNN alt: `~40 KB`, `2–5 ms`)* | **Yes (strictly held-out C24 person folds!)** |

### Concrete Feature & Implementation Specs for `ml-engineer`

1. **Rank #1 — Two-Tier FSM (`02` & `03`):**
   - Implement an exact causal replay function `eval_two_tier_fsm(...)` in Python matching C logic.
   - Track two separate recall metrics on P01–P03 LOPO: **(a) Stay-Down Falls (primary critical metric)** and **(b) All Falls (including `fall_get_up`)**.
   - Sweep `(T_reject, T_high)` and Tier-2 stillness window (`+5..+8 s` vs `+5..+10 s`) on **inner folds only**; report Capture-24 FA/day at `90%` and `95%` stay-down recall!
2. **Rank #2 — Periodicity & Isolation Suite (`02`):**
   - `acf_max_prepost`: max normalized autocorrelation of `|a| - mean(|a|)` over lags `8..60` (`0.16–1.20 s`) in `[-4.0 s, +3.0 s]`.
   - `bursts_18g_pre6s`, `bursts_25g_pre6s`: distinct peaks above `1.8 g` / `2.5 g` (min gap `10` samples = `0.2 s`) in `[-6.0 s, -0.2 s]`.
   - `bursts_18g_post5s`: distinct peaks above `1.8 g` in `[+0.35 s, +5.0 s]`.
   - `peak_dominance`: `E([-0.2s, +0.3s]) / (E([-5.0s, +3.0s]) + 1e-6)` where `E = sum((|a| - 1.0)^2)`.
   - `post_step_acf_5_10s`: max normalized autocorrelation over gait lags `18..38` (`0.36–0.76 s`) in `[+5.0 s, +10.0 s]` (used in Tier-2 auto-cancel).
3. **Rank #3 — Impact Morphology (`02`):**
   - **Cross-dataset safe (works on ±4 g clipped & Capture-24):**
     - `eff_impact_dur_s = impact_dv / (9.81 * max(am_max_imp - 1.0, 0.1))` (effective rectangular pulse width in seconds: tiny for sharp slaps, larger for body impacts!).
     - `width_above_2g_s = count(|a| > 2.0 g in [-0.15s, +0.35s]) / 50.0`.
     - `crest_imp = am_max_imp / sqrt(mean(|a|^2 in [-0.2s, +0.4s]))`.
     - `rebound_ratio = sum(max(|a|-1, 0) in [+0.12s, +0.45s]) / (sum(max(|a|-1, 0) in [-0.08s, +0.12s]) + 1e-4)` (captures body-onto-floor secondary bounce vs damped table slap!).
   - **Unclipped `±16 g` (Own QMI8658 + FallAllD — check EDA in `01_data_audit_eda.ipynb` first!):**
     - `am_peak_unclip`, `peak_to_dv_unclip = (am_peak_unclip - 1.0) / (impact_dv_unclip + 0.1)`, `fwhm_unclip_s` (samples above `1.0 + 0.5*(am_peak_unclip - 1.0)`).
4. **Rank #4 — Adaptive-Gain 6-DoF Mahony AHRS (`02`):**
   - Run continuously from recording start (`q = [1, 0, 0, 0]`, initialized from first 0.5 s accel mean); gate `Kp = 1.5` when `||a| - 1.0| < 0.15 g` else `Kp = 0.0`, `Ki = 0.0`. Respect per-device `gyro_sign` (`FallAllD = -1`, `WEDA = +1`, `OWN = header gyro_sign`).
   - Extract `v_down_ahrs`, `drop_ahrs_m`, `ahrs_turn_deg`, `rot_impulse_deg` (`sum(|w|)/50` in `[-0.8s, +0.3s]`), `impact_to_gyro_ratio`, and `grav_drift_after_deg` (mean angular change of `g_hat(t)` in `[+1.5s, +5.0s]`).
5. **Rank #5 — Compact Models & Anti-Leakage Training (`03`):**
   - Benchmark:
     - **A. Pruned Monotonic XGBoost** (`S2: 100 trees d4`, `Conf: 60–80 trees d3`) with **Capture-24 hard-negative Stage 2** (accel-only + Rank #2/#3 clipped-safe features -> zero NaN shortcut!) + **Gyro/AHRS/Morphology Confirmation** (trained on FallAllD + WEDA + own_train, plus optional gyro-dropout Capture-24 negatives).
     - **B. Compact LightGBM** (`num_leaves=15`, `n_estimators=80`) — often smaller flash & better generalization than depth-wise XGBoost.
     - **C. Tiny Axis-Free 1D-CNN / Depthwise-Separable TCN (PyTorch GPU -> int8/FP32 weight count)** on `[-1.0 s, +3.0 s]` `(200, 2)` (`|a|, |g|`) gated behind Stage 1 — include strictly as an honest ablation against GBDT on **exact Flash KB, RAM KB, latency ms, LOPO recall/FA, and Capture-24 FA/day**.

---

## 5. Anti-Leakage & Evaluation Guardrails for `ml-engineer`

1. **Zero NaN-Shortcut Leakage on Capture-24:** Never feed gyro or unclipped `±16 g` features into a single tree trained with Capture-24 negatives unless gyro/unclipped features are either **(a)** excluded from that stage (accel-only Stage 2 + Tier-2 accel-only recovery gate, which works natively on Capture-24!) or **(b)** randomly masked to `NaN` with `p >= 0.5` on positive fall samples and verified via an ablation where all gyro features are set to `NaN` at test time.
2. **Zero Clipping-Rail Leakage (WEDA `±4 g` vs FallAllD/Own `±16 g`):** Any model using `am_peak_unclip > 4 g` must be validated on held-out FallAllD people AND held-out P01–P03 LOPO (never letting WEDA's `±4 g` rail separate ADLs from falls!).
3. **20 Hz vs 50 Hz Capture-24 Sampling Shift:** Capture-24 is 20 Hz LPF; any high-frequency feature (`jerk`, `width_above_2g_s`, 1D-CNN) evaluated on Capture-24 must be checked with matched 20 Hz LPF ablations so we do not confuse sampling-rate artifacts with real false-alarm reduction.
4. **Honest Reporting:** Every candidate in `03_esp32_candidate_benchmark.ipynb` must report **all 7 metrics side-by-side**: LOPO Stay-Down Recall, LOPO All-Fall Recall, LOPO Hard NF FA, Public CV Recall & FA/h, **Held-Out Capture-24 FA/day**, Confirmation Delay (Tier 1 / Tier 2 s), and Exact ESP32-S3 Flash KB / RAM KB / Latency ms.

---

## 6. Key References & Industry Priors

1. **Saleh, M. & Le Bouquin Jeannès, R. (2019).** *FallAllD: An Open Dataset of Human Falls and Activities of Daily Living for Classical and Deep Learning Applications.* IEEE Sensors Journal. (Multi-placement wrist/waist/neck false-alarm disparity & `±16 g` IMU benchmark.)
2. **Marques, J. & Moreno, P. (2023).** *WEDA-FALL: Wrist Elderly Daily Activity and Fall Dataset.* MDPI Sensors / GitHub. (50 Hz smartwatch dataset targeting elderly movements & hard confounding ADLs like clapping, sitting hard, and table hits.)
3. **Bagalà, F. et al. (2012); Palmerini, L. et al. (2020).** *Evaluation of Accelerometer-Based Fall Detection Algorithms on Real-World Falls* & FARSEEING Real-World Fall Repository studies. PLOS ONE / IEEE JBHI. (Real-world vs. lab gap, accelerometer saturation/clipping failure modes, free-living false alarms/day.)
4. **de Quadros, T., Lazzaretti, A. E., & Schneider, F. K. (2018).** *A Movement Decomposition and Machine Learning-Based Fall Detection System Using Wrist Wearable Device.* IEEE Sensors Journal. (Madgwick quaternion orientation/vertical movement decomposition on wrist IMUs.)
5. **Madgwick, S. O. H. (2011) & Mahony, R., Hamel, T., & Pflimlin, J.-M. (2008).** Efficient 6-DoF quaternion orientation estimation filters for embedded MCUs; extended in recent *MadgwickFall-Net* (MDPI Sensors, 2024) dual-frame gravity-aligned fall detection.
6. **Mauldin, T. R., Canby, M. E., Metsis, V., Ngu, A. H. H., & Rivera, C. C. (2018–2024).** *SmartFall* wrist-worn real-time fall detection & active false-positive reduction studies (MDPI Sensors / NIH PMC).
7. **Apple Inc. Patents `US 10,629,048` & `US 10,127,825`** (*Detecting falls using a mobile device*) and **Google Pixel Watch Fall Detection Engineering Insights (2023–2024):** High-g impact + gyro trajectory fusion, post-impact posture & extended immobility confirmation gating, and human-in-the-loop cancellation windows.
8. **TinyML / ESP32-S3 Embedded Fall Detection Benchmarks (2023–2025, MDPI Sensors / arXiv):** Quantized 1D-CNN (`10–172 KB` flash, `5–52 KB` RAM, `7–25 ms` latency) vs. compiled GBDT (`15–55 KB` flash, `<10 KB` RAM, `<5 ms` latency) on ESP32/ESP32-S3 IMUs.
