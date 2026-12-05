"""Train the upgraded fall pipeline ("P4 + score") on all 38 people and export it to C for the watch.

    ..\\..\\adl\\still-moving-DL\\.venv-tf\\Scripts\\python.exe export_upgraded_models.py ..\\..\\firmware\\esp32W-models-upgraded

Writes, into that firmware folder:
    fall_v2_model.h          both XGBoost models as flat tables + thresholds (generated, don't edit)
    fall_v2_test_vectors.h   a few real candidates with Python's answers, and fv2_self_test() for the boot check
Then compiles the firmware's own fall_v2.h on the laptop (zig cc) and compares it with Python on every candidate.

The models (fixed by 04_stacking_cv.ipynb, nothing tuned here):
    stage 2       XGBoost, 200 trees depth 4, the 8 accel features of the 2.5 s window past 2.5 g (each axis clipped to
                  +-4 g); threshold by the watch's rule (90% of fall windows) from inner cross-validation by person
    confirmation  XGBoost, 100 trees depth 3, on still_std_g, moving_frac, impact_dv, v_down_gyro, drop_gyro_m,
                  gyro_after_dps, turn and the stage 2 score, for every stage 2 candidate (no 20-degree rule);
                  threshold keeps 99% of the falls reaching it, from inner cross-validation by person

WHY all 38 people: the 7 test people were used up by 03_confirmatory_test.ipynb, so the final model may learn from
everyone. The stage 2 scores the confirmation model learns from are out-of-fold (each person scored by a stage 2 model
that never saw them), like the scores it will see on new people.
GPU only (XGBoost on the RTX 3060): require_gpu() stops if XGBoost can't use it.
"""
import subprocess
import sys
import time
from pathlib import Path

import numpy as np
import pandas as pd
import xgboost as xgb

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'testing for gyro'))
import gyro_common as gc  # noqa: E402
import physics_features as pf  # noqa: E402

SIGN = {'FallAllD': -1, 'WEDA': 1}                 # gyro sign per dataset (01_physics_features_eda.ipynb)
CONF_COLS = ['still_std_g', 'moving_frac', 'impact_dv', 'v_down_gyro', 'drop_gyro_m', 'gyro_after_dps', 'turn', 'score']
CONF_PARAMS = dict(n_estimators=100, max_depth=3, learning_rate=0.1, subsample=0.8, tree_method='hist',
                   device='cuda', eval_metric='logloss')
KEEP = 0.99
FOLDS = (0, 1, 2, 3, 4)                            # all 38 people: fold 0 = the old test people
PRE, POST = 100, 150                               # the slice around a spike (fall_v2.h FV2_PRE / FV2_POST)
EXPORT = HERE / 'export'


def stage2_train(X8, y, fold, use, folds_in, seed):
    """Stage 2 model on folds_in, threshold from inner CV over them (the watch's 90% rule)."""
    m_in = np.isin(fold, folds_in)
    inner = np.full(len(y), np.nan)
    for j in folds_in:
        a, b = use & m_in & (fold != j), use & (fold == j)
        inner[b] = gc.fit_xgb(X8[a], y[a], seed + j).predict_proba(X8[b])[:, 1]
    need = min(gc.MIN_RECALL * (y[m_in] == 1).sum() / (y[m_in & use] == 1).sum(), 1.0)
    thr = gc.strictest_threshold(inner[m_in & use], y[m_in & use], need)
    return gc.fit_xgb(X8[use & m_in], y[use & m_in], seed), thr


def fit_conf(X, y, seed):
    spw = (y == 0).sum() / max((y == 1).sum(), 1)
    return xgb.XGBClassifier(**CONF_PARAMS, scale_pos_weight=spw, random_state=seed).fit(X, y)


def tables(model, X_check):
    """The trees as flat tables, walked exactly like fall_v2.h, checked against XGBoost."""
    df = model.get_booster().trees_to_dataframe()
    ids = {nid: i for i, nid in enumerate(df['ID'])}
    leaf = (df['Feature'] == 'Leaf').to_numpy()
    t = {'feat': np.where(leaf, -1, [0 if l else int(str(f).lstrip('f')) for f, l in zip(df['Feature'], leaf)]).astype(np.int8),
         'val': np.where(leaf, df['Gain'], df['Split']).astype(np.float32),
         'left': np.array([ids[v] if isinstance(v, str) else 0 for v in df['Yes']], dtype=np.uint16),
         'right': np.array([ids[v] if isinstance(v, str) else 0 for v in df['No']], dtype=np.uint16),
         'miss': np.array([ids[v] if isinstance(v, str) else 0 for v in df['Missing']], dtype=np.uint16),
         'roots': np.array([ids[f'{k}-0'] for k in range(df['Tree'].nunique())], dtype=np.uint16)}
    assert len(df) < 65536
    X32 = X_check.astype(np.float32)
    s = walk(X32, t)
    t['base'] = np.float32((model.get_booster().predict(xgb.DMatrix(X32), output_margin=True) - s).mean())
    p = 1 / (1 + np.exp(-(s + t['base'])))
    t['gap'] = float(np.abs(p - model.predict_proba(X32)[:, 1]).max())
    assert t['gap'] < 1e-5, t['gap']
    return t


def walk(X32, t):
    out = np.zeros(len(X32), np.float32)
    for r in t['roots']:
        n = np.full(len(X32), r)
        while True:
            inner = t['feat'][n] >= 0
            if not inner.any():
                break
            x = X32[np.arange(len(X32)), np.where(inner, t['feat'][n], 0)]
            nxt = np.where(np.isnan(x), t['miss'][n], np.where(x < t['val'][n], t['left'][n], t['right'][n]))
            n = np.where(inner, nxt, n)
        out += t['val'][n]
    return out


def c_float(v):
    """One float as a C literal: always with a '.' or exponent, so 4 becomes 4.0f (4f is not valid C)."""
    if np.isnan(v):
        return 'NAN'
    s = f'{float(v):.9g}'
    return (s if ('.' in s or 'e' in s) else s + '.0') + 'f'


def c_floats(a, per_line=8):
    a = np.asarray(a, np.float32).ravel()
    items = [c_float(v) for v in a]
    return ',\n  '.join(', '.join(items[i:i + per_line]) for i in range(0, len(items), per_line))


def c_nested(a, indent='  '):
    """A multi-dimensional array as nested C braces (a flat list for a 2-D/3-D array warns: -Wmissing-braces)."""
    a = np.asarray(a, np.float32)
    if a.ndim == 1:
        return '{' + ', '.join(c_float(v) for v in a) + '}'
    return '{\n' + ',\n'.join(indent + c_nested(x, indent + '  ') for x in a) + '}'


def c_ints(a, per_line=24):
    a = np.asarray(a).ravel()
    return ',\n  '.join(', '.join(str(int(v)) for v in a[i:i + per_line]) for i in range(0, len(a), per_line))


def model_header(t2, thr2, tc, thrc, info):
    out = ['// GENERATED by notebooks/fall/fall physics features/export_upgraded_models.py. Do not edit: re-run the script.',
           f'// {info}',
           '#ifndef FALL_V2_MODEL_H', '#define FALL_V2_MODEL_H', '#include <stdint.h>', '',
           '#define FV2_CLIP_G 4.0f              // each accel axis clipped to +-4 g (the training data\'s range)',
           f'#define FV2_S2_THRESHOLD {c_float(thr2)}  // stage 2: candidate if score >= this',
           f'#define FV2_CF_THRESHOLD {c_float(thrc)}  // confirmation: FALL if score >= this', '']
    for tag, t, what in [('S2', t2, 'stage 2: am_mean, am_std, am_min, am_max, am_range, am_jerk_max, am_energy, am_tail_std'),
                         ('CF', tc, 'confirmation: ' + ', '.join(CONF_COLS))]:
        out += [f'// {what}',
                f'#define FV2_{tag}_N_TREES {len(t["roots"])}', f'#define FV2_{tag}_N_NODES {len(t["feat"])}',
                f'static const float FV2_{tag}_BASE = {c_float(t["base"])};',
                f'static const int8_t FV2_{tag}_FEAT[] = {{\n  {c_ints(t["feat"])}}};',
                f'static const float FV2_{tag}_VAL[] = {{\n  {c_floats(t["val"])}}};',
                f'static const uint16_t FV2_{tag}_LEFT[] = {{\n  {c_ints(t["left"])}}};',
                f'static const uint16_t FV2_{tag}_RIGHT[] = {{\n  {c_ints(t["right"])}}};',
                f'static const uint16_t FV2_{tag}_MISS[] = {{\n  {c_ints(t["miss"])}}};',
                f'static const uint16_t FV2_{tag}_ROOT[] = {{\n  {c_ints(t["roots"])}}};', '']
    return '\n'.join(out + ['#endif', ''])


def slice_of(acc, gyr, imp):
    """FV2_LEN samples around the spike, zero-padded before the recording start. -> acc, gyr, first valid index."""
    A, G = np.zeros((PRE + POST, 3), np.float32), np.zeros((PRE + POST, 3), np.float32)
    lo = imp - PRE
    first = max(0, -lo)
    A[first:] = acc[lo + first:imp + POST]
    G[first:] = gyr[lo + first:imp + POST]
    return A, G, first


def main():
    out_dir = Path(sys.argv[1]).resolve()
    assert (out_dir / 'fall_v2.h').exists(), f'{out_dir} must hold the hand-written fall_v2.h'
    gc.require_gpu()
    t0 = time.time()
    rec, ACC, GYR = gc.load_merged()
    win, F = gc.make_windows(rec, ACC, GYR)
    X8, y, fold = F[gc.ACCEL].to_numpy(), win.y.to_numpy(), win.fold.to_numpy()
    use = win.am_max.to_numpy() > gc.TRIGGER_G
    print(f'{rec.person.nunique()} people, {len(rec)} recordings, {use.sum()} windows past 2.5 g')

    # 1. out-of-fold candidates for every person (5 folds), with their physics inputs
    evs = []
    for k in FOLDS:
        m, thr = stage2_train(X8, y, fold, use, [j for j in FOLDS if j != k], 100 + 10 * k)
        for r in np.flatnonzero(rec.fold.to_numpy() == k):
            ev = gc.candidates(ACC[r], GYR[r], m, thr, gc.ACCEL)
            if len(ev):
                evs.append(ev.assign(rec=r))
    EV = pd.concat(evs, ignore_index=True)
    EV['dataset'] = rec.dataset.to_numpy()[EV.rec]
    EV['fold'] = rec.fold.to_numpy()[EV.rec]
    is_fall, impact = rec.is_fall.to_numpy(), rec.impact.to_numpy()
    at = is_fall[EV.rec] & (np.abs(EV.impact.to_numpy() - impact[EV.rec]) <= gc.MATCH_S * gc.FS)
    EV['label'] = np.where(at, 'fall', np.where(is_fall[EV.rec], 'other', 'adl'))
    EV = pd.concat([EV, pd.DataFrame([pf.features(ACC[r], GYR[r], i, SIGN[d])
                                      for r, i, d in zip(EV.rec, EV.impact, EV.dataset)])], axis=1)
    print(f'{len(EV)} out-of-fold candidates ({(EV.label == "fall").sum()} at a fall, {(EV.label == "adl").sum()} '
          f'in daily activity), {time.time() - t0:.0f} s')

    # 2. confirmation model: threshold from inner CV (keep 99% of falls), then on everyone
    lab = EV.label.isin(['fall', 'adl']).to_numpy()
    Xc, yc, fc = EV[CONF_COLS].to_numpy(np.float32), (EV.label == 'fall').to_numpy().astype(int), EV.fold.to_numpy()
    oof = np.full(len(EV), np.nan)
    for j in FOLDS:
        a, b = lab & (fc != j), lab & (fc == j)
        oof[b] = fit_conf(Xc[a], yc[a], 200 + j).predict_proba(Xc[b])[:, 1]
    thr_c = gc.strictest_threshold(oof[lab], yc[lab], KEEP)
    conf = fit_conf(Xc[lab], yc[lab], 200)

    # sanity check only (threshold chosen on these same out-of-fold scores, so a little optimistic)
    pp0 = gc.event_counts(EV, gc.stage3_pass(EV), rec)
    pp4 = gc.event_counts(EV, lab & (oof >= thr_c), rec)
    for name, pp in [('today (stages 1-3)', pp0), ('P4 + score', pp4)]:
        print(f'  CV sanity, {name:20s}: falls {pp.tp.sum()}/{pp.fall_recs.sum()}, '
              f'false alarms {pp.fp.sum() / pp.hours.sum():.1f} /h')

    # 3. final stage 2 model on everyone
    s2, thr2 = stage2_train(X8, y, fold, use, list(FOLDS), 100)
    print(f'thresholds: stage 2 {thr2:.4f}, confirmation {thr_c:.4f}; trained in {time.time() - t0:.0f} s')

    # 4. tables + checks against XGBoost
    t2 = tables(s2, X8[use])
    tc = tables(conf, Xc[lab])
    print(f'stage 2: {len(t2["roots"])} trees, {len(t2["feat"])} nodes (gap {t2["gap"]:.1e}); '
          f'confirmation: {len(tc["roots"])} trees, {len(tc["feat"])} nodes (gap {tc["gap"]:.1e})')
    info = (f'P4 + score, trained on all {rec.person.nunique()} people of FallAllD + WEDA-FALL (merged, 50 Hz). '
            f'Stage 2 {len(t2["feat"])} nodes, confirmation {len(tc["feat"])} nodes.')
    (out_dir / 'fall_v2_model.h').write_text(model_header(t2, thr2, tc, thr_c, info))

    # 5. test vectors: 6 candidates (3 falls, 3 daily activity, both datasets) with a full slice
    full = (EV.impact >= PRE) & (EV.impact + POST <= rec.n.to_numpy()[EV.rec]) & lab
    pick = []
    for lbl in ('fall', 'adl'):
        for ds, n in (('FallAllD', 2), ('WEDA', 1)):
            pick += list(EV[full & (EV.label == lbl) & (EV.dataset == ds)].sample(n, random_state=1).index)
    tv_acc, tv_gyr, tv_phys, tv_conf = [], [], [], []
    for i in pick:
        e = EV.loc[i]
        A, G, first = slice_of(ACC[e.rec], GYR[e.rec], int(e.impact))
        tv_acc.append(A); tv_gyr.append(G)
        tv_phys.append(EV.loc[i, CONF_COLS[:7]].to_numpy(np.float32))
        tv_conf.append(conf.predict_proba(Xc[[i]])[0, 1])
    s2_idx = np.random.default_rng(1).choice(np.flatnonzero(use), 8, replace=False)
    tv = ['// GENERATED by notebooks/fall/fall physics features/export_upgraded_models.py. Do not edit.',
          '// Real candidates (merged FallAllD + WEDA-FALL) with Python\'s answers, for the boot self-test.',
          '#ifndef FALL_V2_TEST_VECTORS_H', '#define FALL_V2_TEST_VECTORS_H', '#include "fall_v2.h"', '',
          f'#define FV2_TV_N {len(pick)}',
          f'static const int FV2_TV_SIGN[] = {{{c_ints([SIGN[EV.loc[i, "dataset"]] for i in pick])}}};',
          f'static const float FV2_TV_SCORE[] = {{{c_floats(EV.loc[pick, "score"])}}};',
          f'static const float FV2_TV_ACC[FV2_TV_N][FV2_LEN][3] = {c_nested(np.stack(tv_acc))};',
          f'static const float FV2_TV_GYR[FV2_TV_N][FV2_LEN][3] = {c_nested(np.stack(tv_gyr))};',
          f'static const float FV2_TV_PHYS[FV2_TV_N][FV2_N_PHYS] = {c_nested(np.stack(tv_phys))};',
          f'static const float FV2_TV_CONF[FV2_TV_N] = {{{c_floats(tv_conf)}}};',
          f'#define FV2_TV_S2_N {len(s2_idx)}',
          f'static const float FV2_TV_S2_F[FV2_TV_S2_N][8] = {c_nested(X8[s2_idx])};',
          f'static const float FV2_TV_S2_P[FV2_TV_S2_N] = {{{c_floats(s2.predict_proba(X8[s2_idx])[:, 1])}}};',
          '',
          '// -> worst relative feature error and worst probability error (both should be ~1e-5 or less)',
          'static void fv2_self_test(float* worst_feat, float* worst_prob) {',
          '  *worst_feat = 0; *worst_prob = 0;',
          '  for (int k = 0; k < FV2_TV_N; k++) {',
          '    float phys[FV2_N_PHYS], x[8];',
          '    fv2_physics(FV2_TV_ACC[k], FV2_TV_GYR[k], 0, FV2_TV_SIGN[k], phys);',
          '    for (int i = 0; i < FV2_N_PHYS; i++) {',
          '      float e = (isnan(phys[i]) && isnan(FV2_TV_PHYS[k][i])) ? 0.0f',
          '              : fabsf(phys[i] - FV2_TV_PHYS[k][i]) / (fabsf(FV2_TV_PHYS[k][i]) + 1e-3f);',
          '      if (!(e <= *worst_feat)) *worst_feat = e;      // also catches NaN on one side only',
          '      x[i] = phys[i];',
          '    }',
          '    x[7] = FV2_TV_SCORE[k];',
          '    float e = fabsf(fv2_confirm_proba(x) - FV2_TV_CONF[k]);',
          '    if (!(e <= *worst_prob)) *worst_prob = e;',
          '  }',
          '  for (int k = 0; k < FV2_TV_S2_N; k++) {',
          '    float e = fabsf(fv2_stage2_proba(FV2_TV_S2_F[k]) - FV2_TV_S2_P[k]);',
          '    if (!(e <= *worst_prob)) *worst_prob = e;',
          '  }',
          '}', '', '#endif', '']
    (out_dir / 'fall_v2_test_vectors.h').write_text('\n'.join(tv))

    # 6. compile fall_v2.h on the laptop and compare with Python on every candidate
    EXPORT.mkdir(exist_ok=True)
    harness = EXPORT / 'fall_v2_harness.c'
    harness.write_text(r'''
#include <stdio.h>
#include "fall_v2_test_vectors.h"
int main(int argc, char** argv) {
  float wf, wp;
  fv2_self_test(&wf, &wp);
  printf("self-test: worst feature error %g, worst probability error %g\n", wf, wp);
  FILE *in = fopen(argv[1], "rb"), *out = fopen(argv[2], "wb");
  int n;
  fread(&n, sizeof(int), 1, in);
  static float acc[FV2_LEN][3], gyr[FV2_LEN][3];
  for (int k = 0; k < n; k++) {
    int first, sign; float score, phys[FV2_N_PHYS], x[8];
    fread(&first, sizeof(int), 1, in); fread(&sign, sizeof(int), 1, in); fread(&score, sizeof(float), 1, in);
    fread(acc, sizeof(float), FV2_LEN * 3, in); fread(gyr, sizeof(float), FV2_LEN * 3, in);
    fv2_physics((const float (*)[3])acc, (const float (*)[3])gyr, first, sign, phys);
    for (int i = 0; i < FV2_N_PHYS; i++) x[i] = phys[i];
    x[7] = score;
    float p = fv2_confirm_proba(x);
    fwrite(phys, sizeof(float), FV2_N_PHYS, out); fwrite(&p, sizeof(float), 1, out);
  }
  fread(&n, sizeof(int), 1, in);
  for (int k = 0; k < n; k++) {
    float f[8]; fread(f, sizeof(float), 8, in);
    float p = fv2_stage2_proba(f);
    fwrite(&p, sizeof(float), 1, out);
  }
  fclose(out);
  return 0;
}
''')
    ok = lab & (EV.impact + POST <= rec.n.to_numpy()[EV.rec]).to_numpy()
    idx = np.flatnonzero(ok)
    s2_check = np.flatnonzero(use)
    with open(EXPORT / 'check_in.bin', 'wb') as fh:
        np.array([len(idx)], np.int32).tofile(fh)
        for i in idx:
            e = EV.loc[i]
            A, G, first = slice_of(ACC[e.rec], GYR[e.rec], int(e.impact))
            np.array([first, SIGN[e.dataset]], np.int32).tofile(fh)
            np.array([e.score], np.float32).tofile(fh)
            A.tofile(fh); G.tofile(fh)
        np.array([len(s2_check)], np.int32).tofile(fh)
        X8[s2_check].astype(np.float32).tofile(fh)
    exe = EXPORT / 'fall_v2_harness.exe'
    build = subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-O2', '-Wall', '-Wno-unused-function',
                            f'-I{out_dir}', '-o', str(exe), str(harness)], capture_output=True, text=True)
    assert build.returncode == 0, build.stderr
    run = subprocess.run([str(exe), str(EXPORT / 'check_in.bin'), str(EXPORT / 'check_out.bin')],
                         capture_output=True, text=True)
    assert run.returncode == 0, run.stderr
    print('C build:', 'no warnings' if not build.stderr.strip() else build.stderr.strip(), '|', run.stdout.strip())
    res = np.fromfile(EXPORT / 'check_out.bin', np.float32)
    c_cand = res[:len(idx) * 8].reshape(len(idx), 8)
    c_s2 = res[len(idx) * 8:]
    py_phys = EV.loc[idx, CONF_COLS[:7]].to_numpy(np.float32)
    both_nan = np.isnan(c_cand[:, :7]) & np.isnan(py_phys)
    rel = np.where(both_nan, 0, np.abs(c_cand[:, :7] - py_phys) / (np.abs(py_phys) + 1e-3))
    py_conf = conf.predict_proba(Xc[idx])[:, 1]
    flips = int(((c_cand[:, 7] >= thr_c) != (py_conf >= thr_c)).sum())
    s2_gap = float(np.abs(c_s2 - s2.predict_proba(X8[s2_check])[:, 1]).max())
    print(f'C vs Python on {len(idx)} candidates: worst feature error {np.nanmax(rel):.2e} '
          f'(per feature: {", ".join(f"{c} {v:.1e}" for c, v in zip(CONF_COLS[:7], np.nanmax(rel, axis=0)))}); '
          f'confirmation probability gap {np.abs(c_cand[:, 7] - py_conf).max():.2e}, decisions that differ: {flips}')
    print(f'C vs Python stage 2 on {len(s2_check)} windows: probability gap {s2_gap:.2e}')
    print(f'wrote {out_dir / "fall_v2_model.h"} and fall_v2_test_vectors.h in {time.time() - t0:.0f} s')


if __name__ == '__main__':
    main()
