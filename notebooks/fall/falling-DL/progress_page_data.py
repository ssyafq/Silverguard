"""Builds the data files behind the "fall detector: progress from the start" page, from this folder's results.

Run from this folder:  python progress_page_data.py <output folder>
Round 1 numbers (notebooks/fall/fall model/, 8-9 Nov) are copied from those notebooks' saved outputs (named per row);
round 2 numbers are read from results/ here.
Each file is JSON {rows, meta}; meta carries this script, so the page can show how its numbers were made.
"""
import json
import sys
from pathlib import Path

import numpy as np
import pandas as pd

R = Path('results')
OUT = Path(sys.argv[1])
OUT.mkdir(parents=True, exist_ok=True)
CODE = Path(__file__).read_text(encoding='utf-8')


def ev_row(cnt):
    return {'recall': round(cnt.tp.sum() / cnt.fall_windows.sum(), 4),
            'fa_per_h': round(cnt.fp.sum() / cnt.hours.sum(), 1),
            'falls_caught': int(cnt.tp.sum()), 'falls_total': int(cnt.fall_windows.sum())}


def win_counts(pred, y, subject, rec):
    """Window recall / false alarms per hour / fall recordings caught (common.person_counts, pooled)."""
    d = pd.DataFrame({'p': pred, 'y': y, 'rec': rec})
    fw, nf = d[d.y == 1], d[d.y == 0]
    hours = len(nf) * 62 / 50 / 3600
    caught = fw.groupby('rec').p.max()
    return {'recall': round(fw.p.mean(), 4), 'fa_per_h': round(nf.p.sum() / hours, 1),
            'falls_caught': int(caught.sum()), 'falls_total': len(caught)}


# ------------------------------------------------------------ every evaluation, in order
ev = []
def add(**k):
    ev.append({'order': len(ev) + 1, **k, 'recall_pct': round(k['recall'] * 100, 1)})

R1 = 'single split (people 1, 11, 12)'
add(date='2026-11-08', round='Round 1: building', step='Rule: spike > 2.5 g', test=R1, counted_as='windows',
    features='peak |a|', recall=1.0, fa_per_h=312.9, falls_caught=73, falls_total=73,
    source='fall model/modeltrainingFallAllD.ipynb, cell 17')
add(date='2026-11-08', round='Round 1: building', step='Random forest (300 trees)', test=R1, counted_as='windows',
    features='44 (accel + gyro, all axes)', recall=0.966, fa_per_h=29.5, falls_caught=73, falls_total=73,
    source='fall model/modeltrainingFallAllD.ipynb, cell 17')
add(date='2026-11-09', round='Round 1: building', step='Two-stage: 2.5 g trigger + forest', test=R1, counted_as='windows',
    features='14 (accel + gyro magnitude)', recall=0.945, fa_per_h=76.8, falls_caught=72, falls_total=73,
    source='fall model/testing FallAllD model on WedaFall.ipynb, cell 7')
s1 = np.load(R / 'stage1_cv_votes.npz')
# the watch's 30-tree forest on the old split, re-run in stage1_cv_by_person.ipynb section 4 (= export_models_to_c.py)
add(date='2026-11-09', round='Round 1: building', step='Watch forest (30 trees) exported to C', test=R1, counted_as='windows',
    features='14 (accel + gyro magnitude)', recall=0.9384, fa_per_h=85.7, falls_caught=73, falls_total=73,
    source='falling-DL/stage1_cv_by_person.ipynb, section 4 (reproduces export_models_to_c.py)')
s1sum = pd.read_csv(R / 'stage1_cv_summary.csv')
f = s1sum[s1sum.method.str.startswith('forest')].iloc[0]
cv1 = win_counts(s1['forest_pred'], s1['y'], s1['subject'], s1['rec'])
add(date='2026-11-27', round='Round 2: re-testing', step='Stage 1: every person tested once', test='leave one person out (13)',
    counted_as='windows', features='14 (accel + gyro magnitude)', recall=round(float(f.recall), 4),
    fa_per_h=round(float(f.false_alarms_per_h), 1), falls_caught=cv1['falls_caught'], falls_total=cv1['falls_total'],
    source='falling-DL/results/stage1_cv_summary.csv')
s2 = np.load(R / 'stage2_accel_only_votes.npz')
add(date='2026-11-27', round='Round 2: re-testing', step='Stage 2: accelerometer only', test='leave one person out (13)',
    counted_as='windows', features='8 (accel magnitude)',
    **win_counts(s2['pred_accel'], s2['y'], s2['subject'], s2['rec']),
    source='falling-DL/results/stage2_accel_only_votes.npz')
s3 = pd.read_csv(R / 'stage3_final_per_person.csv')
fa3 = s3[s3.dataset == 'FallAllD']
add(date='2026-11-27', round='Round 2: re-testing', step='Stage 3: whole watch pipeline (watch now)',
    test='leave one person out (13)', counted_as='alarm events', features='14 (accel + gyro magnitude)',
    **ev_row(fa3[fa3.pipeline == 'watch now (accel + gyro)']), source='falling-DL/results/stage3_final_per_person.csv')
add(date='2026-11-27', round='Round 2: re-testing', step='Stage 3: whole pipeline, accel only, no stage 4',
    test='leave one person out (13)', counted_as='alarm events', features='8 (accel magnitude)',
    **ev_row(fa3[fa3.pipeline == 'accel only, no stage 4']), source='falling-DL/results/stage3_final_per_person.csv')
s4 = pd.read_csv(R / 'stage4_pipeline_per_person.csv')
s5 = pd.read_csv(R / 'stage5_svm_pipeline_per_person.csv')
for name, df, src in (('XGBoost', s4, 'stage4'), ('1D CNN', s4, 'stage4'), ('SVM (RBF)', s5, 'stage5')):
    d = df[(df.dataset == 'FallAllD') & (df.model == name)]
    add(date='2026-12-01', round='Round 2: re-testing', step=f'Stage {src[-1]}: {name} in place of the forest',
        test='leave one person out (13)', counted_as='alarm events', features='8 (accel magnitude)' if name != '1D CNN' else 'raw 2.5 s of |a|',
        **ev_row(d), source=f'falling-DL/results/{src}_*pipeline_per_person.csv')

# ------------------------------------------------------------ what each stage does (accel only, FallAllD + WEDA)
st = pd.read_csv(R / 'stage3_stages_accel_only.csv')
stages = []
for _, r in st.iterrows():
    caught, total = map(int, r['FallAllD falls'].split('/'))
    wc, wt = map(int, r['WEDA falls (young)'].split('/'))
    stages.append({'stage': r.stage, 'fallalld_falls': caught, 'fallalld_total': total,
                   'fallalld_fa_per_h': float(r['FallAllD false alarms/h']), 'weda_falls': wc, 'weda_total': wt,
                   'weda_fa_young': float(r['WEDA false alarms/h young']), 'weda_fa_older': float(r['WEDA false alarms/h older'])})

# ------------------------------------------------------------ people (Stage 1, the watch forest)
pp = pd.read_csv(R / 'stage1_cv_per_person.csv')
people = [{'person': f'P{int(r.subject):02d}', 'fall_recordings': int(r.fall_recs),
           'recall_pct': None if pd.isna(r.recall) else round(float(r.recall) * 100, 1),
           'fa_per_h': round(float(r.false_alarms_per_h), 1),
           'in_old_test_split': int(r.subject) in (1, 11, 12)} for _, r in pp.iterrows()]

# ------------------------------------------------------------ four stage 2 models, whole pipeline, both datasets
wtr_young = None
models = []
both = pd.concat([s3[s3.pipeline == 'accel only, no stage 4'].assign(model='random forest (watch)'),
                  s4[s4.model != 'random forest (watch)'], s5])
for name in ['random forest (watch)', 'XGBoost', '1D CNN', 'SVM (RBF)']:
    d = both[both.model == name]
    fa, we = d[d.dataset == 'FallAllD'], d[d.dataset == 'WEDA']
    young, older = we[we.fall_windows > 0], we[we.fall_windows == 0]   # in WEDA only young people recorded falls
    models.append({'model': name, 'fallalld_falls': int(fa.tp.sum()), 'fallalld_total': int(fa.fall_windows.sum()),
                   'fallalld_fa_per_h': round(fa.fp.sum() / fa.hours.sum(), 1),
                   'weda_falls': int(young.tp.sum()), 'weda_total': int(young.fall_windows.sum()),
                   'weda_fa_young': round(young.fp.sum() / young.hours.sum(), 1),
                   'weda_fa_older': round(older.fp.sum() / older.hours.sum(), 1)})

# ------------------------------------------------------------ milestones (what was done and found)
milestones = [
    ('2026-11-08', 'Round 1', 'Chose FallAllD, wrist device', 'Resampled 238 → 50 Hz, cut into 2.5 s windows; a window is a fall if it holds the impact.', 'fall model/choosing dataset.ipynb'),
    ('2026-11-08', 'Round 1', 'First models on one split', 'The 2.5 g rule catches every fall but cries wolf; the random forest wins.', 'fall model/modeltrainingFallAllD.ipynb'),
    ('2026-11-09', 'Round 1', 'Does the gyro help?', 'Found the gyro units. Bumps spin the wrist as fast as falls: the gyro removes only 10–17% of false alarms.', 'fall model/will gyro reading help.ipynb'),
    ('2026-11-09', 'Round 1', 'Two stages, tested on another watch', 'Trigger, then forest. On WEDA-FALL falls are still caught but false alarms are 4–8x higher: domain shift.', 'fall model/testing FallAllD model on WedaFall.ipynb'),
    ('2026-11-09', 'Round 1', 'Onto the watch', '30-tree forest (14 features) exported to C with a self-test.', 'fall model/export_models_to_c.py'),
    ('2026-11 (prototype)', 'Round 1', 'Stages 3 and 4 added', 'Table hits and putting the watch down set it off: added "wrist turned > 20°" and "falling motion before the spike".', 'fall model/confirm_stage_eval.py'),
    ('2026-11-27', 'Round 2', 'Every person tested once', 'Only 9 of 13 people recorded falls; the old 73/73 was one person. 13 falls never reach 2.5 g.', 'falling-DL/stage1_cv_by_person.ipynb'),
    ('2026-11-27', 'Round 2', 'Drop the gyro?', 'Same recall, about 5% more false alarms for the forest.', 'falling-DL/stage2_accel_only.ipynb'),
    ('2026-11-27', 'Round 2', 'The whole watch, simulated', 'Wrist turn is the big filter but loses ~30 falls; stage 4 does almost nothing; accel only without stage 4 is as good. A lockout flaw loses 1–3 falls.', 'falling-DL/stage3_on_device_pipeline.ipynb'),
    ('2026-12-01', 'Round 2', 'XGBoost, CNN, SVM vs the forest', 'None beats the forest on both datasets: the stage 2 model is not the bottleneck.', 'falling-DL/stage4_xgb_cnn.ipynb, stage5_svm.ipynb'),
]
milestones = [dict(zip(('date', 'round', 'title', 'finding', 'file'), m)) for m in milestones]

for name, rows, inputs in (('evaluations', ev, 'results/stage1-5 files, round 1 notebook outputs'),
                           ('stages', stages, 'results/stage3_stages_accel_only.csv'),
                           ('people', people, 'results/stage1_cv_per_person.csv'),
                           ('models', models, 'results/stage3_final_per_person.csv, stage4_pipeline_per_person.csv, stage5_svm_pipeline_per_person.csv'),
                           ('milestones', milestones, 'written from the notebooks\' conclusions')):
    meta = [{'label': 'progress_page_data.py', 'value': CODE, 'type': 'code', 'lang': 'python'},
            {'label': 'Input', 'value': inputs}]
    (OUT / f'{name}.json').write_text(json.dumps({'rows': rows, 'meta': meta}, ensure_ascii=False), encoding='utf-8')
    print(name, len(rows), 'rows')
print(json.dumps(ev, indent=0)[:3000])
print(models)
