"""Train the final C3 fall pipeline on all the data and export it to C for the watch (firmware/latest-ui).

    notebooks\\adl\\still-moving-DL\\.venv-tf\\Scripts\\python.exe "neon swarm\\export_c3.py" firmware\\latest-ui

C3 = Neon Swarm's "Dual-Branch 6-DoF Depthwise Learned 2-Tier (+5/+8 s)" (03_esp32_candidate_benchmark.ipynb).
The recipe and every setting are copied from that notebook and FROZEN (nothing is tuned here):
    stage 2   binary XGBoost, 100 trees depth 4, the 8 accel features of the 2.5 s window past 2.5 g, trained on
              FallAllD + WEDA-FALL (38 people) + 60k Capture-24 spikes as non-falls; threshold by inner CV (gc rule)
    model A   T1 (+5 s), 50 trees depth 3, 16 accel features (ACCEL_ONLY_5S_COLS)
    model B   T2 (+8 s), 60 trees depth 3, 21 accel features (T2_ACC_8S_COLS)
    model C   T2 (+8 s), 60 trees depth 3, 30 accel + gyro features (T2_6DOF_8S_COLS)
    A, B: public stay-down falls + public ADL, all Capture-24 candidates as non-falls, own P01-P03 (falls x40, non-falls x15)
    C:    public + own only (Capture-24 has no gyro), own x5
    FSM   CFG_8S + THR_T2_8S = 0.64 (blend 0.55 B + 0.45 C), exactly as the notebook.
The notebook trained these per fold (2 own people each); here the final models learn from all 3 own people.

Writes, into the firmware folder:
    fall_c3_model.h          the four models as flat tables + thresholds (generated, don't edit)
    fall_c3_test_vectors.h   two real own-watch candidates with Python's answers, for the boot self-test
Then compiles the hand-written fall_c3.h on the laptop (zig cc) and compares it with Python on every candidate.
GPU only (XGBoost on the RTX 3060): require_gpu() stops if XGBoost can't use it.
"""
import subprocess
import sys
import time
from pathlib import Path

import numpy as np
import pandas as pd

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / 'notebooks' / 'fall' / 'fall physics features'))
import ns_data as nsd  # noqa: E402
import ns_models as nsm  # noqa: E402
import export_upgraded_models as v2x  # noqa: E402  (tables(), C literal helpers)

gc = nsd.gc
PUB_FOLDS = (0, 1, 2, 3, 4)
W_OWN_6DOF, W_OWN_ACC_POS, W_OWN_ACC_NEG = 5.0, 40.0, 15.0
S2_SEED, SEED = 200, 1300                 # notebook 03: bin_100 bundle seed_base 200, C3 seed 1300
PRE, POST1, POST2 = 250, 250, 400         # fall_c3.h: slice from -5 s; T1 at +5 s, T2 at +8 s
EXPORT = HERE / 'cache' / 'c3_export'

# master feature order = model C's columns (A uses the first 16, B the first 21), then the FSM-only feature
FEATS = list(nsm.T2_6DOF_8S_COLS) + ['bursts_25g_post5s']
assert FEATS[:16] == list(nsm.ACCEL_ONLY_5S_COLS) and FEATS[:21] == list(nsm.T2_ACC_8S_COLS)
NA, NB, NC, NF = 16, 21, 30, len(FEATS)
T1_FEATS = list(range(16)) + [FEATS.index(c) for c in ('gyro_after_15_5s_dps', 'bursts_25g_post5s')]

CFG = nsm.TwoTierConfig(                  # notebook 03 CFG_8S (frozen)
    t1_s=5.0, t2_s=8.0, thr_reject=0.20, thr_high=0.90,
    t1_still_std_max=0.032, t1_moving_max=0.05, t1_gyro_max=25.0,
    t2_still_std_max=0.055, t2_moving_max=0.14, t2_gait_acf_max=0.45, t2_orient_drift_max=38.0, t2_gyro_max=45.0,
    recover_log_thr=0.88, recover_dv_min=2.8, recover_bursts_max=1.0, recover_moving_min=0.15,
)
THR_T2 = 0.64
W_B, W_C = 0.55, 0.45


def load_all():
    rec_own, acc_own, _, gyr_own, _ = nsd.load_own_dataset(verify_parity=True)
    rec_own = rec_own.reset_index(drop=True)
    rec_pub, acc_pub, gyr_pub = nsd.load_public_merged()
    T_c24, hours_c24, fmap_c24, _ = nsm.build_or_load_c24_rich(verbose=False)
    return rec_own, acc_own, gyr_own, rec_pub, acc_pub, gyr_pub, T_c24, hours_c24, fmap_c24


def main():
    out_dir = Path(sys.argv[1]).resolve()
    assert (out_dir / 'fall_c3.h').exists(), f'{out_dir} must hold the hand-written fall_c3.h'
    nsd.require_gpu()
    t0 = time.time()
    rec_own, ACC_own, GYR_own, rec_pub, ACC_pub, GYR_pub, T_c24, hours_c24, fmap_c24 = load_all()

    win_pub, F_pub = gc.make_windows(rec_pub, ACC_pub, GYR_pub)
    X8_pub = F_pub[gc.ACCEL].to_numpy(np.float32)
    y_pub = win_pub.y.to_numpy(np.int32)
    fold_pub = win_pub.fold.to_numpy(np.int32)
    use_pub = win_pub.am_max.to_numpy() > gc.TRIGGER_G
    X8_c24 = T_c24[gc.ACCEL].to_numpy(np.float32)
    c24_fold_w = T_c24['fold'].to_numpy(np.int32)
    print(f'data ready in {time.time() - t0:.0f} s')

    # ---- stage 2 (notebook 03 fit_s2_variant, mode bin_100) ----
    def s2_fit(fin, s):
        a = use_pub & np.isin(fold_pub, fin)
        c_idx = np.flatnonzero(np.isin(c24_fold_w, fin))
        c_sub = np.random.default_rng(s).choice(c_idx, size=min(60000, len(c_idx)), replace=False)
        X = np.vstack([X8_pub[a], X8_c24[c_sub]])
        yy = np.concatenate([y_pub[a], np.zeros(len(c_sub), np.int32)])
        w = np.concatenate([np.ones(a.sum(), np.float32), np.full(len(c_sub), 0.5, np.float32)])
        return nsm.fit_xgb_gpu(X, yy, seed=s, n_estimators=100, max_depth=4, learning_rate=0.1,
                               subsample=0.8, colsample_bytree=0.8, sample_weight=w)

    def s2_variant(folds_in, seed):
        m_in = np.isin(fold_pub, folds_in)
        inner = np.full(len(y_pub), np.nan)
        for j in folds_in:
            b = use_pub & (fold_pub == j)
            inner[b] = s2_fit([i for i in folds_in if i != j], seed + j).predict_proba(X8_pub[b])[:, 1]
        need = min(gc.MIN_RECALL * (y_pub[m_in] == 1).sum() / (y_pub[m_in & use_pub] == 1).sum(), 1.0)
        thr = gc.strictest_threshold(inner[m_in & use_pub], y_pub[m_in & use_pub], need)
        return s2_fit(folds_in, seed), thr

    # ---- candidate tables (notebook 03 build_stage2_bundle): public + C24 out-of-fold, own from the final stage 2 ----
    evs_pub = []
    c24_sc = np.empty(len(T_c24), np.float32)
    c24_th = np.empty(len(T_c24), np.float32)
    for k in PUB_FOLDS:
        m_k, thr_k = s2_variant([j for j in PUB_FOLDS if j != k], S2_SEED + 10 * k)
        for r in np.flatnonzero(rec_pub.fold.to_numpy() == k):
            ev = gc.candidates(ACC_pub[r], GYR_pub[r], m_k, thr_k, gc.ACCEL)
            if len(ev):
                evs_pub.append(ev.assign(rec=r))
        mk = c24_fold_w == k
        c24_sc[mk] = m_k.predict_proba(X8_c24[mk])[:, 1]
        c24_th[mk] = thr_k
    EV_p = pd.concat(evs_pub, ignore_index=True)
    EV_p['dataset'] = rec_pub.dataset.to_numpy()[EV_p.rec]
    is_fp, imp_p = rec_pub.is_fall.to_numpy(), rec_pub.impact.to_numpy()
    at_p = is_fp[EV_p.rec] & (np.abs(EV_p.impact.to_numpy() - imp_p[EV_p.rec]) <= gc.MATCH_S * gc.FS)
    EV_p['label'] = np.where(at_p, 'fall', np.where(is_fp[EV_p.rec], 'other', 'adl'))
    pf_df = pd.DataFrame([nsm.extract_rich_features(ACC_pub[r], GYR_pub[r], int(i), nsd.SIGN_PUB[d])
                          for r, i, d in zip(EV_p.rec, EV_p.impact, EV_p.dataset)])
    EV_p = pd.concat([EV_p.drop(columns=[c for c in pf_df.columns if c in EV_p.columns]), pf_df], axis=1)
    print(f'public: {len(EV_p)} out-of-fold candidates, {time.time() - t0:.0f} s')

    s2, thr_s2 = s2_variant(PUB_FOLDS, S2_SEED)
    evs_own = []
    for r in range(len(rec_own)):
        ev = gc.candidates(ACC_own[r], GYR_own[r], s2, thr_s2, gc.ACCEL)
        if len(ev):
            evs_own.append(ev.assign(rec=r))
    EV_o = nsd.filter_post_go_events(pd.concat(evs_own, ignore_index=True), rec_own)
    for col in ('person', 'trial', 'kind', 'tid', 'is_stay_down', 'is_get_up', 'gyro_sign'):
        EV_o[col] = rec_own[col].to_numpy()[EV_o.rec]
    is_fo, imp_o = rec_own.is_fall.to_numpy(), rec_own.impact.to_numpy()
    at_o = is_fo[EV_o.rec] & (np.abs(EV_o.impact.to_numpy() - imp_o[EV_o.rec]) <= gc.MATCH_S * gc.FS)
    EV_o['label'] = np.where(at_o, 'fall', np.where(is_fo[EV_o.rec], 'other', 'adl'))
    of_df = pd.DataFrame([nsm.extract_rich_features(ACC_own[r], GYR_own[r], int(i), int(gs))
                          for r, i, gs in zip(EV_o.rec, EV_o.impact, EV_o.gyro_sign)])
    EV_o = pd.concat([EV_o.drop(columns=[c for c in of_df.columns if c in EV_o.columns]), of_df], axis=1)
    EV_o = EV_o.reset_index(drop=True)

    c24_mask = nsd.c24_decide_lockout(T_c24, c24_sc, c24_th)
    EV_c = T_c24.loc[c24_mask].copy().reset_index(drop=True)
    EV_c['score'] = c24_sc[c24_mask]
    print(f'own: {len(EV_o)} candidates; Capture-24: {len(EV_c)} candidates; stage 2 threshold {thr_s2:.4f}')

    # ---- final A, B, C on everything (notebook 03 run_learned_2tier_gbdt, Own LOPO recipe with all 3 people) ----
    lab_p = EV_p.label.isin(['fall', 'adl']).to_numpy()
    stay_p = ((EV_p.label == 'fall').to_numpy() & (EV_p['moving_frac_15_5s'].fillna(0.0).to_numpy() <= 0.25)) \
        | (EV_p.label == 'adl').to_numpy()
    y_p = (EV_p.label == 'fall').to_numpy(np.int32)
    eo = EV_o[((EV_o.label == 'fall') & EV_o.is_stay_down) | (EV_o.kind == 'nonfall')]
    y_eo = (eo.label == 'fall').to_numpy(np.int32)

    def fit_acc(cols, n_est, seed):
        X = np.vstack([EV_p.loc[stay_p, cols].to_numpy(np.float32), EV_c[cols].to_numpy(np.float32),
                       eo[cols].to_numpy(np.float32)])
        y = np.concatenate([y_p[stay_p], np.zeros(len(EV_c), np.int32), y_eo])
        w = np.concatenate([np.where(y_p[stay_p] == 1, 20.0, 1.0), np.ones(len(EV_c)),
                            np.where(y_eo == 1, W_OWN_ACC_POS, W_OWN_ACC_NEG)]).astype(np.float32)
        m = nsm.fit_xgb_gpu(X, y, seed=seed, n_estimators=n_est, max_depth=3, min_child_weight=5.0, reg_lambda=3.0,
                            sample_weight=w, monotone=nsm.mono_tuple(cols), scale_pos_weight=1.0)
        return m, X

    mA, XA = fit_acc(FEATS[:NA], 50, SEED + 103)
    mB, XB = fit_acc(FEATS[:NB], 60, SEED + 123)
    cols_c = FEATS[:NC]
    XC = np.vstack([EV_p.loc[stay_p, cols_c].to_numpy(np.float32), eo[cols_c].to_numpy(np.float32)])
    yC = np.concatenate([y_p[stay_p], y_eo])
    wC = np.concatenate([np.ones(stay_p.sum()), np.full(len(eo), W_OWN_6DOF)]).astype(np.float32)
    mC = nsm.fit_xgb_gpu(XC, yC, seed=SEED + 143, n_estimators=60, max_depth=3, sample_weight=wC,
                         monotone=nsm.mono_tuple(cols_c))
    print(f'models trained, {time.time() - t0:.0f} s')

    def score_fsm(EV, has_gyro=True):
        pa = mA.predict_proba(EV[FEATS[:NA]].to_numpy(np.float32))[:, 1]
        pb = mB.predict_proba(EV[FEATS[:NB]].to_numpy(np.float32))[:, 1]
        pc = mC.predict_proba(EV[FEATS[:NC]].to_numpy(np.float32))[:, 1] if has_gyro else None
        p2 = W_B * pb + W_C * pc if has_gyro else pb
        return pa, pb, pc, nsm.apply_two_tier_fsm(EV, pa, CFG, scores_t2=p2, thr_t2=THR_T2)

    # in-sample sanity only (the final models saw these people; the honest numbers are notebook 03's LOPO/CV)
    _, _, _, fo = score_fsm(EV_o)
    al = np.zeros(len(rec_own), bool)
    is_f, imp_r = rec_own.is_fall.to_numpy(), rec_own.impact.to_numpy()
    for i, row in EV_o.iterrows():
        r = int(row.rec)
        if fo['alarm'][i] and ((not is_f[r]) or abs(row.impact - imp_r[r]) <= gc.MATCH_S * gc.FS):
            al[r] = True
    s = nsd.evaluate_own_predictions(rec_own, al)['summary']
    _, _, _, fc = score_fsm(EV_c, has_gyro=False)
    full = np.zeros(len(T_c24), bool)
    full[c24_mask] = fc['alarm']
    c24r = nsd.evaluate_c24_fa_per_day(T_c24, full, hours_c24, fmap_c24)
    print(f'IN-SAMPLE sanity (optimistic): own stay-down {s["stay_down_tp"]}/42, hard non-falls {s["hard_nf_fp"]}/53, '
          f'checks {s["check_fp"]}/12; Capture-24 {c24r["overall_fa_day"]:.2f} FA/day')

    # ---- tables, checked against XGBoost ----
    tS = v2x.tables(s2, X8_pub[use_pub])
    tA, tB, tC = v2x.tables(mA, XA), v2x.tables(mB, XB), v2x.tables(mC, XC)
    for n, t in (('stage 2', tS), ('A', tA), ('B', tB), ('C', tC)):
        print(f'  {n}: {len(t["roots"])} trees, {len(t["feat"])} nodes, table vs XGBoost gap {t["gap"]:.1e}')
    nodes = sum(len(t['feat']) for t in (tS, tA, tB, tC))
    info = (f'C3 (Neon Swarm, frozen settings), trained on FallAllD + WEDA-FALL (38 people), Capture-24 '
            f'({len(EV_c)} candidates as non-falls) and own P01-P03 ({len(eo)} candidates). {nodes} nodes in all.')
    write_model_header(out_dir / 'fall_c3_model.h', tS, thr_s2, tA, tB, tC, info)

    # ---- C vs Python on every own candidate and every public candidate with a full slice ----
    EXPORT.mkdir(parents=True, exist_ok=True)
    pa_o, pb_o, pc_o, fo = score_fsm(EV_o)
    own_ok = np.array([int(i) + POST2 <= len(ACC_own[r]) for r, i in zip(EV_o.rec, EV_o.impact)])
    EV_ok = EV_o[own_ok].reset_index(drop=True)
    print(f'own candidates with 8 s after the spike recorded: {own_ok.sum()}/{len(EV_o)}')
    pa_k, pb_k, pc_k, fk = score_fsm(EV_ok)
    lab_ok = lab_p & (EV_p.impact + POST2 <= rec_pub.n.to_numpy()[EV_p.rec]).to_numpy()
    EV_pk = EV_p[lab_ok].reset_index(drop=True)
    pa_p, pb_p, pc_p, fp = score_fsm(EV_pk)
    jobs = [(EV_ok, ACC_own, GYR_own, EV_ok.gyro_sign.to_numpy(), pa_k, pb_k, pc_k, fk),
            (EV_pk, ACC_pub, GYR_pub, np.array([nsd.SIGN_PUB[d] for d in EV_pk.dataset]), pa_p, pb_p, pc_p, fp)]
    write_test_vectors(out_dir / 'fall_c3_test_vectors.h', EV_o, ACC_own, GYR_own, pa_o, pb_o, pc_o)
    c_check(out_dir, jobs)
    print(f'wrote fall_c3_model.h and fall_c3_test_vectors.h into {out_dir} in {time.time() - t0:.0f} s')


def slice_of(acc, gyr, imp, n_post):
    """PRE + n_post samples from -5 s, zero-padded before the recording start. -> acc, gyr, first valid index."""
    A = np.zeros((PRE + POST2, 3), np.float32)
    G = np.zeros((PRE + POST2, 3), np.float32)
    lo = imp - PRE
    first = max(0, -lo)
    A[first:PRE + n_post] = acc[lo + first:imp + n_post]
    G[first:PRE + n_post] = gyr[lo + first:imp + n_post]
    return A, G, first


def write_model_header(path, tS, thr_s2, tA, tB, tC, info):
    c = v2x.c_float
    out = ['// GENERATED by "neon swarm/export_c3.py". Do not edit: re-run the script.',
           f'// {info}',
           '#ifndef FALL_C3_MODEL_H', '#define FALL_C3_MODEL_H', '#include <stdint.h>', '',
           f'#define FC3_S2_THRESHOLD {c(thr_s2)}  // stage 2: candidate if score >= this',
           '// two-tier settings, frozen from 03_esp32_candidate_benchmark.ipynb (CFG_8S, THR_T2_8S)',
           f'#define FC3_THR_REJECT {c(CFG.thr_reject)}', f'#define FC3_THR_HIGH {c(CFG.thr_high)}',
           f'#define FC3_T1_STILL_STD_MAX {c(CFG.t1_still_std_max)}', f'#define FC3_T1_MOVING_MAX {c(CFG.t1_moving_max)}',
           f'#define FC3_T1_GYRO_MAX {c(CFG.t1_gyro_max)}', f'#define FC3_T1_BURSTS_POST_MAX {c(CFG.t1_bursts_post_max)}',
           f'#define FC3_T2_STILL_STD_MAX {c(CFG.t2_still_std_max)}', f'#define FC3_T2_MOVING_MAX {c(CFG.t2_moving_max)}',
           f'#define FC3_T2_GAIT_ACF_MAX {c(CFG.t2_gait_acf_max)}', f'#define FC3_T2_DRIFT_MAX {c(CFG.t2_orient_drift_max)}',
           f'#define FC3_T2_GYRO_MAX {c(CFG.t2_gyro_max)}',
           f'#define FC3_THR_T2 {c(THR_T2)}', f'#define FC3_W_B {c(W_B)}', f'#define FC3_W_C {c(W_C)}',
           f'#define FC3_RECOVER_SCORE {c(CFG.recover_log_thr)}', f'#define FC3_RECOVER_DV {c(CFG.recover_dv_min)}',
           f'#define FC3_RECOVER_BURSTS {c(CFG.recover_bursts_max)}', f'#define FC3_RECOVER_MOVING {c(CFG.recover_moving_min)}',
           '', '// feature order (fall_c3.h FC3_F_*): ' + ', '.join(FEATS), '']
    for tag, t, what in [('S2', tS, 'stage 2: ' + ', '.join(gc.ACCEL)),
                         ('A', tA, f'model A (T1, +5 s): features 0-{NA - 1}'),
                         ('B', tB, f'model B (T2, +8 s): features 0-{NB - 1}'),
                         ('C', tC, f'model C (T2, +8 s, gyro): features 0-{NC - 1}')]:
        out += [f'// {what}',
                f'#define FC3_{tag}_N_TREES {len(t["roots"])}', f'#define FC3_{tag}_N_NODES {len(t["feat"])}',
                f'static const float FC3_{tag}_BASE = {c(t["base"])};',
                f'static const int8_t FC3_{tag}_FEAT[] = {{\n  {v2x.c_ints(t["feat"])}}};',
                f'static const float FC3_{tag}_VAL[] = {{\n  {v2x.c_floats(t["val"])}}};',
                f'static const uint16_t FC3_{tag}_LEFT[] = {{\n  {v2x.c_ints(t["left"])}}};',
                f'static const uint16_t FC3_{tag}_RIGHT[] = {{\n  {v2x.c_ints(t["right"])}}};',
                f'static const uint16_t FC3_{tag}_MISS[] = {{\n  {v2x.c_ints(t["miss"])}}};',
                f'static const uint16_t FC3_{tag}_ROOT[] = {{\n  {v2x.c_ints(t["roots"])}}};', '']
    path.write_text('\n'.join(out + ['#endif', '']))


def write_test_vectors(path, EV_o, ACC, GYR, pa, pb, pc):
    """One stay-down fall and one hard non-fall from our own watch, full slice, with Python's answers."""
    full = np.array([PRE <= int(i) and int(i) + POST2 <= len(ACC[r]) for r, i in zip(EV_o.rec, EV_o.impact)])
    pick = [EV_o[full & (EV_o.label == 'fall').to_numpy() & EV_o.is_stay_down.to_numpy()].index[0],
            EV_o[full & (EV_o.kind == 'nonfall').to_numpy()].index[0]]
    A, G, F = [], [], []
    for i in pick:
        a, g, first = slice_of(ACC[EV_o.rec[i]], GYR[EV_o.rec[i]], int(EV_o.impact[i]), POST2)
        assert first == 0
        A.append(a); G.append(g)
        F.append(EV_o.loc[i, FEATS].to_numpy(np.float32))
    tv = ['// GENERATED by "neon swarm/export_c3.py". Do not edit.',
          '// Two candidates from our own watch recordings (a stay-down fall, a hard non-fall) with Python\'s answers.',
          '#ifndef FALL_C3_TEST_VECTORS_H', '#define FALL_C3_TEST_VECTORS_H', '#include "fall_c3.h"', '',
          f'#define FC3_TV_N {len(pick)}',
          f'static const int FC3_TV_SIGN[] = {{{v2x.c_ints(EV_o.gyro_sign[pick])}}};',
          f'static const float FC3_TV_SCORE[] = {{{v2x.c_floats(EV_o.score[pick])}}};',
          f'static const float FC3_TV_ACC[FC3_TV_N][FC3_LEN][3] = {v2x.c_nested(np.stack(A))};',
          f'static const float FC3_TV_GYR[FC3_TV_N][FC3_LEN][3] = {v2x.c_nested(np.stack(G))};',
          f'static const float FC3_TV_F[FC3_TV_N][FC3_NF] = {v2x.c_nested(np.stack(F))};',
          f'static const float FC3_TV_P[FC3_TV_N][3] = {v2x.c_nested(np.stack([pa[pick], pb[pick], pc[pick]], 1))};',
          '',
          '// -> worst relative feature error and worst probability error (both should be ~1e-4 or less)',
          'static void fc3_self_test(float* worst_feat, float* worst_prob) {',
          '  *worst_feat = 0; *worst_prob = 0;',
          '  for (int k = 0; k < FC3_TV_N; k++) {',
          '    float f[FC3_NF], p[3];',
          '    fc3_features(FC3_TV_ACC[k], FC3_TV_GYR[k], 0, FC3_LEN, FC3_TV_SIGN[k], FC3_TV_SCORE[k], f);',
          '    for (int i = 0; i < FC3_NF; i++) {',
          '      float e = (isnan(f[i]) && isnan(FC3_TV_F[k][i])) ? 0.0f',
          '              : fabsf(f[i] - FC3_TV_F[k][i]) / (fabsf(FC3_TV_F[k][i]) + 1e-3f);',
          '      if (!(e <= *worst_feat)) *worst_feat = e;      // also catches NaN on one side only',
          '    }',
          '    p[0] = fc3_proba_a(f); p[1] = fc3_proba_b(f); p[2] = fc3_proba_c(f);',
          '    for (int j = 0; j < 3; j++) {',
          '      float e = fabsf(p[j] - FC3_TV_P[k][j]);',
          '      if (!(e <= *worst_prob)) *worst_prob = e;',
          '    }',
          '  }',
          '}', '', '#endif', '']
    path.write_text('\n'.join(tv))


HARNESS = r'''
#include <stdio.h>
#include "fall_c3_test_vectors.h"
// in: n, then per candidate: first, sign, score, acc[FC3_LEN][3], gyr[FC3_LEN][3]
// out per candidate: T1 features (n = FC3_T1_N), T2 features (n = FC3_LEN), pA, pB, pC, verdict (FC3_*)
int main(int argc, char** argv) {
  float wf, wp;
  fc3_self_test(&wf, &wp);
  printf("self-test: worst feature error %g, worst probability error %g\n", wf, wp);
  FILE *in = fopen(argv[1], "rb"), *out = fopen(argv[2], "wb");
  int n;
  if (fread(&n, sizeof(int), 1, in) != 1) return 1;
  static float acc[FC3_LEN][3], gyr[FC3_LEN][3];
  for (int k = 0; k < n; k++) {
    int first, sign; float score, f1[FC3_NF], f2[FC3_NF], r[4];
    if (fread(&first, sizeof(int), 1, in) != 1 || fread(&sign, sizeof(int), 1, in) != 1 ||
        fread(&score, sizeof(float), 1, in) != 1 || fread(acc, sizeof(float), FC3_LEN * 3, in) != FC3_LEN * 3 ||
        fread(gyr, sizeof(float), FC3_LEN * 3, in) != FC3_LEN * 3) return 1;
    fc3_features((const float (*)[3])acc, (const float (*)[3])gyr, first, FC3_T1_N, sign, score, f1);
    fc3_features((const float (*)[3])acc, (const float (*)[3])gyr, first, FC3_LEN, sign, score, f2);
    float pa = fc3_proba_a(f1);
    int t1 = fc3_tier1(f1, pa);
    float pb = fc3_proba_b(f2), pc = fc3_proba_c(f2);
    int verdict = t1 == FC3_ALARM_T1 ? FC3_ALARM_T1 : fc3_tier2(f2, pa, pb, pc);
    r[0] = pa; r[1] = pb; r[2] = pc; r[3] = (float)verdict;
    fwrite(f1, sizeof(float), FC3_NF, out); fwrite(f2, sizeof(float), FC3_NF, out); fwrite(r, sizeof(float), 4, out);
  }
  fclose(out);
  return 0;
}
'''


def c_check(out_dir, jobs):
    harness = EXPORT / 'fall_c3_harness.c'
    harness.write_text(HARNESS)
    exe = EXPORT / 'fall_c3_harness.exe'
    build = subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-O2', '-Wall', '-Wno-unused-function',
                            f'-I{out_dir}', '-o', str(exe), str(harness)], capture_output=True, text=True)
    assert build.returncode == 0, build.stderr
    print('C build:', 'no warnings' if not build.stderr.strip() else build.stderr.strip())
    for name, (EV, ACC, GYR, sign, pa, pb, pc, fsm) in zip(('own watch', 'public'), jobs):
        with open(EXPORT / 'check_in.bin', 'wb') as fh:
            np.array([len(EV)], np.int32).tofile(fh)
            for i in range(len(EV)):
                A, G, first = slice_of(ACC[EV.rec[i]], GYR[EV.rec[i]], int(EV.impact[i]), POST2)
                np.array([first, sign[i]], np.int32).tofile(fh)
                np.array([EV.score[i]], np.float32).tofile(fh)
                A.tofile(fh); G.tofile(fh)
        run = subprocess.run([str(exe), str(EXPORT / 'check_in.bin'), str(EXPORT / 'check_out.bin')],
                             capture_output=True, text=True)
        assert run.returncode == 0, run.stderr
        res = np.fromfile(EXPORT / 'check_out.bin', np.float32).reshape(len(EV), 2 * NF + 4)
        f1, f2, r = res[:, :NF], res[:, NF:2 * NF], res[:, 2 * NF:]
        py = EV[FEATS].to_numpy(np.float32)

        def rel(c, p):
            both = np.isnan(c) & np.isnan(p)
            return np.where(both, 0, np.abs(c - p) / (np.abs(p) + 1e-3))

        e1 = rel(f1[:, T1_FEATS], py[:, T1_FEATS])
        e2 = rel(f2, py)
        worst = np.nanmax(np.vstack([e2, np.pad(e1, ((0, 0), (0, NF - len(T1_FEATS))))]), axis=0)
        bad = [f'{FEATS[j]} {worst[j]:.1e}' for j in np.argsort(-worst)[:4]]
        verdict_py = np.where(fsm['tier1_alarm'], 1, np.where(fsm['tier2_alarm'], 2, np.where(fsm['recovered_log'], 3, 0)))
        verdict_c = r[:, 3].astype(int)
        print(f'C vs Python, {name}, {len(EV)} candidates ({run.stdout.strip()}):')
        print(f'  worst feature error {np.nanmax(worst):.1e} (largest: {", ".join(bad)}); any NaN mismatch: '
              f'{int((np.isnan(f2) != np.isnan(py)).sum())}')
        print(f'  probability gap A {np.abs(r[:, 0] - pa).max():.1e}, B {np.abs(r[:, 1] - pb).max():.1e}, '
              f'C {np.abs(r[:, 2] - pc).max():.1e}; decisions that differ: {int((verdict_c != verdict_py).sum())} '
              f'(Python: {int((verdict_py == 1).sum())} alarms at +5 s, {int((verdict_py == 2).sum())} at +8 s, '
              f'{int((verdict_py == 3).sum())} recovered_fall logs)')


if __name__ == '__main__':
    main()
