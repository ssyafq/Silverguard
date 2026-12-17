# Neon Swarm — Orchestrator Plan & Evaluation Contract

> **Scope:** All Neon Swarm deliverables live strictly inside `c:\Users\syafi\SilverGuard Major Project\neon swarm\`. Existing repository files outside `neon swarm/` are **read-only**.
>
> **Regulatory Disclaimer:** SilverGuard is a Temasek Polytechnic Biomedical Engineering Major Project **prototype** Personal Monitoring Technology (PMT) wrist safety watch for older adults in Singapore. It is **not a certified medical device** and does not contact emergency services.

---

## 1. Mission & Current Baseline

**Goal:** Design, rigorously test (via executed GPU Jupyter notebooks), independently verify, and recommend the **highest-recall, lowest-false-alarm fall-detection pipeline** that fits on the **Waveshare ESP32-S3-Touch-AMOLED-2.06** wrist watch (`QMI8658` 50 Hz accel `±16 g` + gyro `±2048 dps`, 8 MB OPI PSRAM, 3.14 MB Huge APP partition) for older adults in Singapore.

### Current Baseline Reference (`latest-ui`, V2 = P4 + score)

| Evaluation Benchmark | Current V2 Baseline (`M0`) | Previous Best LOPO (`M4`, bursts + mono) | Key Gap to Solve |
|---|---|---|---|
| **Own Watch P01–P03 (Strict LOPO, 110 clean trials)** | 44/45 falls (97.8%), **37/53 hard NF FAs (69.8%)**, 0/12 check FAs | 43/45 falls (95.6%), **25/53 hard NF FAs (47.2%)**, 0/12 check FAs | Still too many `sit_hard`, `table_hit`, `clap`, `jump` FAs; need stay-down vs `fall_get_up` breakdown |
| **FallAllD + WEDA-FALL (5-fold person CV, 38 people, 873 falls)** | ~92.7–92.8% recall, **44.1–46.2 FA/h** | 92.8% @ 36.5 FA/h (keep-99%) / 89.1% @ 15.9 FA/h (keep-95%) | High scripted ADL FA/h; WEDA `±4 g` clipping vs watch `±16 g` |
| **Capture-24 Real-Life Daily Wear (151 people, ~2,510 h, accel-only)** | **~233–236 FA/day** (P3+score / V1) | **~195.5 FA/day** (3-class S2 hard-neg) | **Unusable in real life (~8–10 alarms/h while active)**; must dramatically reduce FA/day while protecting stay-down recall |
| **ESP32-S3-Touch-AMOLED-2.06 Firmware** | 2.90 MB / 3.14 MB flash (**92% full**, ~240 KB headroom), 20 ms 50 Hz loop | Same architecture (+2 scalar burst features) | New pipeline must fit safely in **<= 180 KB flash** and **< 5 ms per 0.5 s tick** |

---

## 2. Team Roster, Ownership & Interfaces

Each agent owns its designated files exclusively; no two agents edit the same file.

| Agent | Phase | Owned Deliverables | Upstream Inputs | Downstream Consumer |
|---|---|---|---|---|
| `sg-elderly` | Phase 1 | `docs/sg_elderly_advisory.md` | Repo context + SG elderly domain | `orchestrator` -> `ml-engineer`, `verifier` |
| `sg-caregiver` | Phase 1 | `docs/sg_caregiver_advisory.md` | Repo context + SG caregiver domain | `orchestrator` -> `ml-engineer`, `verifier` |
| `bme-lead` | Phase 1 | `docs/bme_hardware_spec.md` | `firmware/latest-ui/*`, `progress.md` | `orchestrator` -> `ml-engineer`, `verifier` |
| `researcher` | Phase 1 | `docs/literature_research.md` | Previous fall notebooks + SOTA literature | `orchestrator` -> `ml-engineer` |
| `data-scientist` | Phase 1 | `ns_data.py`, `01_data_audit_eda.ipynb` (executed) | Own P01–P03, FallAllD+WEDA, Capture-24 | `ml-engineer`, `orchestrator` -> `verifier` |
| `ml-engineer` | Phase 2 | `02_feature_engineering_experiments.ipynb` (executed), `03_esp32_candidate_benchmark.ipynb` (executed), optional `ns_models.py` | `ns_data.py` + routed Phase 1 advisories | `orchestrator` -> `verifier` |
| `verifier` | Phase 3 | `docs/verification_report.md` | All notebooks, `ns_data.py`, advisories, hardware spec | `orchestrator` (sign-off gate) |
| `orchestrator` | All | `00_orchestrator_plan.md`, `README.md`, `99_final_recommendation.md` | All `#seq` reports & verified deliverables | `coordinator` |

---

## 3. Execution Workflow & Handoff Protocol

1. **Phase 1 — Advisories & Data Audit (Parallel):**
   - `sg-elderly`, `sg-caregiver`, `bme-lead`, `researcher`, and `data-scientist` produce their Phase 1 deliverables independently.
   - `data-scientist` notifies `@ml-engineer` and `@orchestrator` upon completing `ns_data.py` and executed `01_data_audit_eda.ipynb`.
   - `orchestrator` collects all five Phase 1 `#seq` posts, synthesizes non-negotiable constraints, target thresholds, and top ranked experimental hypotheses, and routes a concise brief (referencing `#seq` numbers, never copy-pasting long reports) to `@ml-engineer`.
   - `orchestrator` also routes `ns_data.py` + `01_data_audit_eda.ipynb` to `@verifier` early if helpful so data-integrity issues are caught before Phase 2 finishes.

2. **Phase 2 — Feature Engineering & ESP32-S3 Candidate Benchmark (GPU Only):**
   - `ml-engineer` executes all XGBoost/PyTorch workloads on the **RTX 3060 GPU** via `notebooks\adl\still-moving-DL\.venv-tf\Scripts\python.exe` (calling `gc.require_gpu()`).
   - `ml-engineer` designs, ablates, and benchmarks candidate pipelines across **all four criteria**: SG elderly/caregiver requirements, P01–P03 LOPO, FallAllD+WEDA 5-fold CV, Capture-24 held-out FA/day, and ESP32-S3 flash/RAM/latency.
   - Both `02_feature_engineering_experiments.ipynb` and `03_esp32_candidate_benchmark.ipynb` are executed end-to-end with `nbconvert --to notebook --execute --inplace` with zero errors and saved figures/tables.

3. **Phase 3 — Independent Verification & Remediation:**
   - `orchestrator` routes all executed notebooks and helper modules by `#seq` to `@verifier`.
   - `@verifier` audits zero data leakage, calibration parity, causal 50 Hz computability, executed outputs, ESP32-S3 resource math, and SG clinical/caregiver alignment.
   - Any defects are routed directly back to the responsible author for correction and re-verification.

4. **Phase 4 — Final Synthesis & Delivery:**
   - Once `@verifier` signs off with `VERIFIED` and `docs/verification_report.md` is complete, `orchestrator` writes `README.md` and `99_final_recommendation.md` matching executed notebook numbers verbatim, then reports `[done]` to `@coordinator`.

---

## 4. Target Success Criteria & Non-Negotiable Rules

### A. Detection & Clinical/Caregiver Targets (Refined Once Phase 1 Advisories Land)
- **Recall-First (Stratified):**
  - Report **All Falls** AND **Stay-Down / Unresponsive Falls** separately on P01–P03 LOPO (protecting stay-down falls is paramount; `fall_get_up` behavior will be explicitly guided by `sg-elderly` and `sg-caregiver`).
  - Maintain strong public-dataset CV recall on FallAllD + WEDA-FALL (38 people, 5-fold person CV).
- **Major False-Alarm Reduction (Dual Validation):**
  - Substantially reduce hard non-fall FAs on P01–P03 LOPO (beating `M0` 37/53 and `M4` 25/53) while keeping Session A checks at 0/12 FAs.
  - Dramatically cut **Capture-24 real-life daily wear FA/day** from the unusable ~196–236 FA/day baseline (evaluated strictly on held-out Capture-24 people, with transparent handling of Capture-24's accel-only limitation — never letting a missing-gyro shortcut inflate results!).
- **Confirmation Latency & UX:**
  - Respect the acceptable watch confirmation delay (e.g., 3 s immediate tier vs 5–10 s extended verification tier for borderline spikes) defined by `sg-elderly` and `sg-caregiver`.

### B. ESP32-S3-Touch-AMOLED-2.06 Hard Engineering Caps (Refined by `bme-lead`)
- **Flash budget:** `<= 180 KB` for the entire fall-detection model + confirmation logic (respecting current ~240 KB headroom on the 3.14 MB Huge APP partition).
- **Inference latency:** `< 5 ms` per 0.5 s evaluation tick on core 1 (safe inside the 20 ms 50 Hz loop alongside QMI8658 I2C reads and PSRAM UI canvas flushes).
- **Memory & Causality:** Explicit SRAM vs OPI PSRAM ring-buffer budget (KB); every feature must be **strictly causal** at 50 Hz using QMI8658 `±16 g` / `±2048 dps` (zero lookahead beyond the declared confirmation delay; no dataset-clipping shortcuts).

### C. Zero Data Leakage & Reproducibility Contract
1. **Strict Person Splits Only:**
   - P01–P03: strict **Leave-One-Person-Out (LOPO)** — the held-out participant never touches Stage 2 training, Confirmation training, feature scaling/selection, or threshold picking.
   - FallAllD + WEDA-FALL: strict **5-fold person-grouped CV** across 38 people.
   - Capture-24: strict **person-grouped folds** (no participant appears in both train and test).
2. **Own-Data Hygiene:**
   - Exclude `tid 50` (`EXCLUDE` note in `log.csv`) and `tid 81` (`qc=bad`, 8 missing samples).
   - Apply exact watch header calibration: `cal = (raw - offset_g) * gain`, `gyr = raw_gyr - gyro_bias_dps`.
   - Score only post-`go_at` events; assert numerical parity against watch `*_events.csv`.
3. **GPU-Only Execution:** All XGBoost/PyTorch training uses `.venv-tf` on RTX 3060 (`gc.require_gpu()`).
4. **Honest Limitations:** Explicitly document simulated mattress falls by healthy teammates, `n = 3` own participants (need fresh P04–P06 + real Session D daily wear), Capture-24 lacking gyro, and prototype non-medical-device status.
