# Testing the gyro: does the gyroscope help the fall model?

Done 5–6 Dec 2026. Data: FallAllD (wrist) + WEDA-FALL, the two datasets with a usable wrist gyroscope.

## Answer

**Keep the watch accelerometer-only for now.**
- **The gyro alone is worse than the accelerometer.** It catches as many falls but raises far more false alarms.
- **Added to the accelerometer, it removes about 10% of false alarms** after the whole watch pipeline, with no falls lost.
  That holds clearly only on FallAllD, not on the second watch (WEDA-FALL).
- **Next step:** re-test on our own watch recordings, which already include the gyro, before deciding for good.

| Question | Answer | Evidence |
|---|---|---|
| Can the gyro classify falls on its own? | No | 2.7× accel's false alarms alone, 1.3× after the 2.5 g spike (02) |
| Does it help alongside the accel? | A little | Model only: about 20% fewer false alarms (02). Whole pipeline: −10%, −4.3 /h (95% range −6.3 to −2.2), no falls lost (03) |
| On another watch? | Not clearly | FallAllD −14% (sure); WEDA-FALL −2 to −4% (ranges cross 0) (03) |
| Is it just repeating stage 3 (wrist turned)? | No | Only 38% of the false alarms it removes would stage 3 also remove (03) |
| Can it rescue the falls stage 3 loses? | No | Those falls rotate *less* than the false alarms (median 290° vs 415°); 3 of 31 at best (03) |

**Why (physics):** table hits, clapping and jogging spin the wrist as fast as a fall does (both about 200–800 °/s). The
gyro only measures turning, so it can't tell them apart. What separates them is how hard the wrist is stopped (impact),
which only the accelerometer measures.

## Notebooks

| File | What it does |
|---|---|
| `01_match_merge_split.ipynb` | Both datasets to 50 Hz, units checked, accel clipped to ±4 g, merged (3,484 recordings, 38 people, 873 falls), split by person (7 test people aside, 31 in 4 folds). Found the two datasets' **axes don't line up**, so only axis-free features are used |
| `02_gyro_vs_accel.ipynb` | Gyro only vs accel only vs both, same XGBoost (GPU), 8 features per sensor, per-window scores |
| `03_full_pipeline.ipynb` | Accel vs accel + gyro through the watch's stages 1–3, counted as events; overlap with stage 3; can the gyro rescue stage 3's lost falls |
| `gyro_common.py` | Loading, windows, features, training and the stages 1–3 simulator (same rules as `falling-DL/pipeline.py`) |
| `person_split.csv` | Which person is in which fold (fold 0 = test, not yet used) |
| `results/` | Summary tables from 02 and 03 |

`processed/` (git-ignored) is remade by 01. Notebooks 02–03 run in `../../adl/still-moving-DL/.venv-tf` (XGBoost on the GPU;
no CPU training).

## Limits

- Cross-validation on 31 people. The 7 test people are kept for a final check later.
- XGBoost stands in for the watch's forest in both pipelines, so only the gyro's effect is compared.
- Falls staged by young people onto mattresses. False alarms come from scripted activities, not real days.
- False alarms per hour here use the merged data and XGBoost, so they differ from the numbers in `context.md`.
  Compare rows within a notebook, not across studies.
