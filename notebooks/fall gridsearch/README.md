# Fall model grid search (XGBoost, GPU)

`01_xgb_gridsearch.ipynb`: 96 XGBoost settings for the stage 2 fall model (trees 50–400, depth 2–6, learning rate
0.05–0.3, min_child_weight 1/5), trained on the RTX 3060 with 4-fold cross-validation by person on the 31 training
people of the merged FallAllD + WEDA-FALL data (from `../testing for gyro/`). The top 5 were then run through the whole
watch pipeline (stages 1–3, events) against today's settings (200 trees, depth 4, lr 0.1). Done 6 Dec 2026, about 5 min.

**Result: no setting is adopted.** The best is 8% better on windows (102 → 94 false alarms/h) but no better in the
pipeline (43.5 → 43.0 /h, 95% range −2.0 to +1.2; falls caught unchanged). Only very small models (under ~1,000
nodes) are clearly worse. The limit is the information in the 8 accel features, not the settings.

The watch's own forest is scikit-learn (CPU only) so it isn't searched here; XGBoost stands in for it.
