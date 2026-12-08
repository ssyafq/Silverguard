# Fall physics features

Features grounded in the physics of a fall (descent, impact, lying still), to cut the false alarms that get through
all three watch stages. Uses the merged FallAllD + WEDA-FALL data and person split from `../testing for gyro/`
(run its `01_match_merge_split.ipynb` first). Notebooks run in `../../adl/still-moving-DL/.venv-tf` (GPU).

| File | What it does |
|---|---|
| `00_three_stages_explained.ipynb` | Pictures of the watch's three stages on real recordings, and what each stage removes |
| `physics_features.py` | The features, and the gyro tracking of "up" (du/dt = −ω × u) |
| `01_physics_features_eda.ipynb` | Physics checks, then how well each feature separates falls from the remaining false alarms. Nothing trained on the features |
| `02_physics_in_pipeline.ipynb` | The features as a confirmation model in the watch pipeline, tested as events against a pass rule set before the run |
| `03_confirmatory_test.ipynb` | One run on the 7 untouched test people, with the pipeline, threshold and pass rule fixed in advance |
| `04_stacking_cv.ipynb` | Stacking: the confirmation model also gets the stage 2 score (cross-validation only) |
| `05_recall_check.ipynb` | Recall of the latest pipeline (P4 + score) on all 38 people, nested 5-fold CV; where missed falls are lost |
| `06_capture24_false_alarms.ipynb` | False alarms per day of real wear (Capture-24, 151 people, ~2,500 h) for today's design, P4 + score and P3 + score |
| `results/01_candidate_features.csv` | Every candidate with its features (training people only) |
| `capture24.py` | Capture-24 for the fall pipeline: loads it, describes every spike past 2.5 g once, replays the watch's lockout for any stage 2 model |
| `07_capture24_hard_negatives.ipynb` | Capture-24 added to training as "not a fall" (2- and 3-class stage 2), false alarms per day on held-out Capture-24 people |
| `08_longer_after_window.ipynb` | Stillness checked until 5, 8, 10 s after the spike (and a 15–30 s what-if on Capture-24); recall vs false alarms per day |

## Findings so far (part 1, 6 Dec 2026)

- **The gyro can track "up" through a fall:** error 18–27° instead of 69–80° untracked. The gyro sign differs by device
  (FallAllD −1, WEDA-FALL +1). Our watch's sign must be measured.
- **Speeds make physical sense:** WEDA falls from walking 3.2 m/s and 0.8 m drop (predicted 3–4 m/s), falls from sitting 1.8 m/s.
- **Separate the false alarms left after stage 3** (AUC 0.7–0.85 each): stillness after the impact (accel), momentum
  change at the impact (accel), downward speed and drop height (gyro-tracked only; the accel-only versions are weak).
- **Dropped:** dip features without the gyro, `before_std_g` (flips direction between datasets).
- **Quiet falls lost to stage 3:** hard to win back (8 of 31 at best with one feature).

## Part 2 (6 Dec 2026): in the pipeline

| | Falls caught | False alarms/h | Pass? |
|---|---|---|---|
| P0 today (stages 1–3) | 620/690 (89.9%) | 43.5 | |
| P1 + accel physics after stage 3 | 612 (88.7%) | 29.1 (−33%) | no: −1.2 points falls |
| P2 + accel/gyro physics after stage 3 | 613 (88.8%) | 26.3 (−40%) | no: −1.01 points falls, by one fall |
| P3 physics + turn instead of stage 3 | 645 (93.5%) | 51.8 (+19%) | no |
| P4 same with gyro | 647 (93.8%) | 48.7 (+12%) | no |

Pass rule (set first): ≥25% fewer false alarms (sure), falls caught down ≤1 point, ≥10% fewer on each dataset.
`moving_frac` (moving after the spike) carries most of each decision; the gyro features add 7 points in P2.
Next: fix a stricter keep level in advance and test P2 once on the 7 test people; trade-off curve for P4; check
stillness on own recordings and Capture-24.

## Part 3 (6 Dec 2026): confirmatory test on the 7 test people

Fixed in advance: P2 with the confirmation model keeping 99.5% of falls reaching it; same pass rule.

| | Falls caught | False alarms/h | vs today |
|---|---|---|---|
| P0 today | 154/183 (84.2%) | 37.7 | |
| P1 accel physics (secondary) | 153 (83.6%) | 29.3 | −22%, −0.5 points |
| **P2 accel + gyro physics (primary)** | 150 (82.0%) | 23.5 | **−38% (−52 to −21), −2.2 points** |

**P2 fails the rule** (loses 4 falls; 1 point allowed). The false-alarm cut repeats on new people (~40%), but the fall
cost is larger than the threshold promised. No physics stage goes on the watch yet; the test people are used up. Next
decider: our own watch recordings, with any revised stage fixed in advance.

## Part 4 (6 Dec 2026): stacking, cross-validation only

The confirmation model also gets the stage 2 score (out-of-fold, so no leak).

| | Falls caught | False alarms/h |
|---|---|---|
| P0 today | 620/690 | 43.5 |
| P2 + score (after stage 3) | 615 | 28.1 (−35%), passes the rule in CV by 0.3 points |
| **P4 + score (instead of stage 3)** | **646** | **41.8 (−4%)**: +3.8 points falls at today's false-alarm rate |

Most promising design: **P4 + score**, replacing the 20° rule with a stacked model. Not confirmed: needs our own
recordings with a recall-first rule fixed in advance.

## Part 5 (6 Dec 2026): recall of the latest pipeline

All 38 people, 5 folds by person, stage 2 + confirmation model + both thresholds from the other folds only.

| | Falls caught | Recall (95% range) | False alarms/h |
|---|---|---|---|
| Today (stages 1–3) | 785/873 | 89.9% (86.7–93.0%) | 44.8 |
| **P4 + score** | **809/873** | **92.7% (89.1–95.6%)** | 46.2 |

Paired: recall **+2.7 points (+1.2 to +4.1)**, real (FallAllD +4.4, WEDA +0.3); false alarms +1.4 /h, not clear.
Missed falls lost at: stage 1 (impact under 2.5 g) 19, stage 2 20, lockout 16, confirmation 9.

## Part 6 (6 Dec 2026): false alarms in real life (Capture-24)

151 people, ~2,500 h of normal wear, no falls; models trained on the 38 fall-dataset people.

| | Recall (fall datasets) | False alarms per 24 h of real wear |
|---|---|---|
| Today's design | 89.9% | **236** |
| P4 + score | 92.7% | 50 (not trustworthy: Capture-24 has no gyro) |
| P3 + score (accel only) | 92.7% | **233** |

Real wrists pass 2.5 g ~26 times an hour; most false alarms come during light and vigorous activity (~30 /h), few in
sleep (<1 /h). **Not usable as is.** Next: train with Capture-24 negatives (hard-negative mining), use a longer
after-fall stillness check, set a false-alarm target first.

## Part 7 (8 Dec 2026): training with Capture-24 as "not a fall"

Capture-24 people split into the same 5 folds as the fall people; every number from people the model never saw. Fall
data filtered at 20 Hz like Capture-24; confirmation accel-only (P3 + score) because Capture-24 has no gyro.

| P3 + score | Recall | Capture-24 false alarms per day | vs A (95%) |
|---|---|---|---|
| A: fall data only | 92.1% | 215.6 | |
| B: + Capture-24 in stage 2 | 92.9% | 203.1 | −12.5 (−18.7 to −6.9) |
| C: + Capture-24 in stage 2 and confirmation | 93.1% | 213.0 | −2.6 (−11.1 to +6.3) |
| **D: as C, 3-class stage 2 (fall / active / other)** | **93.6%** | **195.5** | **−20.1 (−27.2 to −13.1)** |

D wins by the pre-set rule (no recall cost) but removes only ~9%: **~196 false alarms a day is still not usable.** At 90% /
99% of falls kept, real-life arm spikes look like falls in a 2.5 s window plus 3 s after; more negatives can't fix what
the inputs don't show. Next: stillness / lying 10–30 s after the spike, the 30 s activity level as context, a false-alarm
target first. Datasets still distinguishable (AUC 0.83, filter or not).

## Part 8 (8 Dec 2026): a longer look after the spike

Base: part 7's D. Only the stillness window changes (+1.5 s to +T s); each comparison on the same candidates.

| Stillness until | Recall vs 3 s | Capture-24 false alarms per day vs 3 s |
|---|---|---|
| 5 s | +0.1 points | 186 → 168 (−10%, passes the rule) |
| 8 s | 0.0 | 184 → 211 (+15%) |
| 10 s | +0.5 | 183 → 235 (+28%) |
| 15–30 s (what-if rule, falls not measurable) | ? | 235 → ~200 |

**Doesn't help on these datasets, because their volunteers get up:** 9% of falls are moving 1.5–3 s after the impact,
30% at 5–8 s. Keeping 99% of falls then lets real arm movement through. The idea needs falls where the person stays down
(our own recordings). Also: the strict 99% confirmation rule costs a lot (out-of-fold picture: ~69 per day at 90% recall
vs 187 under the rule); 1 per day is not reached at any recall.
