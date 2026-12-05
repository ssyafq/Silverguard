"""Shared helpers for notebooks/fall/testing for gyro/.

The merged data comes from 01_match_merge_split.ipynb: FallAllD (wrist) + WEDA-FALL at 50 Hz, accel in g
(clipped to +-4 g), gyro in deg/s (bias removed), split by person (fold 0 = test, 1-4 = cross-validation).

The two datasets' x/y/z axes do NOT line up (01, step 3), so only axis-free features are made here.
"""
import sys
from pathlib import Path

import numpy as np
import pandas as pd

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'fall model'))
import fad_utils as fu  # noqa: E402

FS = fu.FS_OUT              # 50 Hz
WIN, HOP = fu.WIN, fu.HOP   # 2.5 s windows, ~50% overlap (the watch's)
TRIGGER_G = 2.5             # stage 1 on the watch (export_models_to_c.TRIGGER_G)
MIN_RECALL = 0.90           # the watch's threshold rule (export_models_to_c.MIN_RECALL)
SEED = 42
CACHE = HERE / 'processed'

ACCEL = ['am_mean', 'am_std', 'am_min', 'am_max', 'am_range', 'am_jerk_max', 'am_energy', 'am_tail_std']
GYRO = ['gm_mean', 'gm_std', 'gm_min', 'gm_max', 'gm_range', 'gm_jerk_max', 'gm_energy', 'gm_tail_std']
FEATURE_SETS = {'accel only': ACCEL, 'gyro only': GYRO, 'accel + gyro': ACCEL + GYRO}


def load_merged():
    """-> rec (one row per recording), list of accel (n, 3) arrays, list of gyro (n, 3) arrays."""
    z = np.load(CACHE / 'merged_50hz.npz', allow_pickle=True)
    rec = pd.DataFrame({c: z[f'rec_{c}'] for c in z['rec_cols']})
    rec['is_fall'] = rec.is_fall.astype(bool)
    cut = np.cumsum(rec.n.to_numpy())[:-1]
    return rec, np.split(z['ACC'], cut), np.split(z['GYR'], cut)


def magnitude_features(wa, wg, fs=FS):
    """(n, WIN, 3) accel and gyro windows -> DataFrame of the 8 accel + 8 gyro magnitude features.

    The 8 accel features are the watch's (fad_utils.make_features). The gyro gets the same 8, so neither sensor
    has more features than the other: fad_utils has no gm_energy / gm_tail_std, so those two are added here.
    """
    F = fu.make_features(wa, wg, fs)
    gm = np.linalg.norm(wg, axis=2)
    F['gm_energy'] = (gm ** 2).mean(1)
    F['gm_tail_std'] = gm[:, -fs:].std(1)
    return F[ACCEL + GYRO].astype(np.float32)


def make_windows(rec, accs, gyrs):
    """All 2.5 s windows -> (win table, features). A window is a fall (y = 1) if it holds the impact.

    win columns: rec, start, y, person, dataset, group, fold, is_fall_rec, am_max (for the 2.5 g trigger).
    """
    win, wa, wg = fu.windows_from_list(accs, gyrs, rec, WIN, HOP)
    for c in ('person', 'dataset', 'group', 'fold'):
        win[c] = rec[c].to_numpy()[win.rec]
    win['is_fall_rec'] = rec.is_fall.to_numpy()[win.rec]
    F = magnitude_features(wa, wg)
    win['am_max'] = F['am_max'].to_numpy()
    return win, F


def window_hours(n_windows):
    """Hours of recording that n windows stand for (one new window every HOP samples)."""
    return n_windows * HOP / FS / 3600


# ---------------------------------------------------------------- model (XGBoost on the GPU only)
XGB_PARAMS = dict(n_estimators=200, max_depth=4, learning_rate=0.1, subsample=0.8, colsample_bytree=0.8,
                  min_child_weight=1, tree_method='hist', device='cuda', eval_metric='logloss')  # falling-DL models.XGB


def fit_xgb(X, y, seed, params=None):
    """params: XGBoost settings to use instead of XGB_PARAMS (device stays 'cuda')."""
    import xgboost as xgb
    spw = (y == 0).sum() / max((y == 1).sum(), 1)            # falls are rare: weight them up, like stage 4
    p = dict(XGB_PARAMS, **(params or {}), device='cuda')
    return xgb.XGBClassifier(**p, scale_pos_weight=spw, random_state=seed).fit(X, y)


def train_for_fold(X, y, fold, use, k, seed=SEED, params=None):
    """Model + threshold for held-out fold k, from the other folds only (02's view B recipe).

    use: windows the model sees (past the 2.5 g spike). Threshold: inner CV over the training folds, strictest
    score keeping MIN_RECALL of ALL their fall windows (spike misses count, the watch's rule).
    """
    tr_folds = [j for j in sorted(set(fold) - {0}) if j != k]
    inner = np.full(len(y), np.nan)
    for j in tr_folds:
        a = use & np.isin(fold, [i for i in tr_folds if i != j])
        b = use & (fold == j)
        inner[b] = fit_xgb(X[a], y[a], seed + 10 * k + j, params).predict_proba(X[b])[:, 1]
    tr = np.isin(fold, tr_folds)
    need = min(MIN_RECALL * (y[tr] == 1).sum() / max((y[tr & use] == 1).sum(), 1), 1.0)
    thr = strictest_threshold(inner[tr & use], y[tr & use], need)
    return fit_xgb(X[use & tr], y[use & tr], seed + 10 * k, params), thr


# ---------------------------------------------------------------- the watch, stages 1-3, on whole recordings
# Same rules as falling-DL/pipeline.py (a copy of the firmware), but the model also gets the gyro windows.
STEP, FIRST_END = 25, 128                 # run every 0.5 s; the ring holds 128 samples before the first run
LOCKOUT = 5 * FS                          # 5 s after every candidate, even if stage 3 then rejects it
PRE, POST = (-75, -25), (50, 125)         # gravity before (-1.5..-0.5 s) and after (+1.0..+2.5 s) the spike
TURN_DEG = 20.0
MATCH_S = 2.0                             # a fall is caught if an alarm's spike is within 2 s of the impact


def _angle(u, v):
    nu, nv = np.linalg.norm(u), np.linalg.norm(v)
    if nu < 1e-6 or nv < 1e-6:
        return 180.0
    return float(np.degrees(np.arccos(np.clip(np.dot(u, v) / (nu * nv), -1, 1))))


def candidates(acc, gyr, model=None, thr=None, cols=None):
    """One recording -> DataFrame of candidates (impact, score, turn, path_deg).

    model None = stage 1 only. Otherwise stage 2 = model.predict_proba(features[cols]) >= thr.
    turn     = stage 3's angle between gravity before and after the spike (-1 = can't measure -> passes,
               NaN = recording ends too soon -> passes; both as on the watch).
    path_deg = total rotation the gyro saw from 1.5 s before to 2.5 s after the spike (sum of |gyro| / FS).
    """
    n = len(acc)
    ends = np.arange(FIRST_END, n + 1, STEP)
    cols_out = ['impact', 'score', 'turn', 'path_deg']
    if len(ends) == 0:
        return pd.DataFrame(columns=cols_out)
    am, gm = np.linalg.norm(acc, axis=1), np.linalg.norm(gyr, axis=1)
    idx = ends[:, None] - WIN + np.arange(WIN)[None, :]
    wam = am[idx]
    fire = wam.max(1) > TRIGGER_G
    score = np.full(len(ends), np.nan)
    if model is not None and fire.any():
        k = np.where(fire)[0]
        F = magnitude_features(acc[idx[k]], gyr[idx[k]])[cols].to_numpy()
        score[k] = model.predict_proba(F)[:, 1]
        fire &= np.nan_to_num(score, nan=-1) >= thr
    rows, lock = [], -1
    for k in np.where(fire)[0]:
        newest = ends[k] - 1
        if newest < lock:
            continue
        lock = newest + LOCKOUT
        imp = int(ends[k] - WIN + wam[k].argmax())
        a0, a1 = max(imp + PRE[0], 0), imp + PRE[1]
        if imp + POST[1] > n:
            turn = np.nan
        elif a1 - a0 < 10:
            turn = -1.0
        else:
            turn = _angle(acc[a0:a1].sum(0), acc[imp + POST[0]:imp + POST[1]].sum(0))
        path = float(gm[a0:min(imp + POST[1], n)].sum() / FS)
        rows.append({'impact': imp, 'score': score[k], 'turn': turn, 'path_deg': path})
    return pd.DataFrame(rows, columns=cols_out)


def stage3_pass(ev, turn_deg=TURN_DEG):
    """True = the candidate becomes an alarm (turned more than turn_deg, or the turn couldn't be measured)."""
    return ~((ev.turn >= 0) & (ev.turn <= turn_deg)).to_numpy()


def event_counts(ev, alarm, rec):
    """Per-person counts from candidate events. ev needs 'rec' (row of rec). -> DataFrame, one row per person.

    tp / fall_recs = fall recordings with an alarm within 2 s of the impact;
    fp / hours     = alarms in daily-activity recordings / hours of those recordings.
    """
    e = ev[alarm]
    imp, is_fall = rec.impact.to_numpy(), rec.is_fall.to_numpy()
    hit = is_fall[e.rec] & (np.abs(e.impact.to_numpy() - imp[e.rec]) <= MATCH_S * FS)
    caught = np.zeros(len(rec), bool)
    caught[e.rec.to_numpy()[hit]] = True
    alarms = np.bincount(e.rec, minlength=len(rec))
    d = rec.assign(caught=caught, alarms=alarms, hours=rec.n / FS / 3600)
    d['subset'] = np.where(d.dataset == 'FallAllD', 'FallAllD', 'WEDA ' + d.group)
    out = []
    for p, g in d.groupby('person'):
        f, a = g[g.is_fall], g[~g.is_fall]
        out.append({'person': p, 'subset': g.subset.iat[0], 'fall_recs': len(f), 'tp': int(f.caught.sum()),
                    'fp': int(a.alarms.sum()), 'hours': a.hours.sum()})
    return pd.DataFrame(out)


def require_gpu():
    """Stop unless XGBoost trains on the GPU (no CPU training: the laptop overheated)."""
    import xgboost as xgb
    probe = xgb.XGBClassifier(device='cuda', tree_method='hist', n_estimators=2).fit(
        np.random.rand(200, 3), np.arange(200) % 2)
    assert 'cuda' in probe.get_booster().save_config(), 'XGBoost is not on the GPU: stopping (no CPU training)'


def cv_events(cols=None, params=None):
    """The watch pipeline (stages 1-2, CV by person) on every TRAINING recording, as in 03.

    -> rec (training recordings), ACC, GYR, EV (candidates with rec, stage3, label).
    label: 'fall' = candidate at a fall's impact (within MATCH_S), 'adl' = in a daily-activity recording,
           'fall rec, not impact' = elsewhere in a fall recording (left out of most analyses).
    """
    cols = ACCEL if cols is None else cols
    rec_all, A_all, G_all = load_merged()
    keep = (rec_all.split == 'train').to_numpy()
    rec = rec_all[keep].reset_index(drop=True)
    ACC = [a for a, k in zip(A_all, keep) if k]
    GYR = [g for g, k in zip(G_all, keep) if k]
    win, F = make_windows(rec, ACC, GYR)
    y, fold = win.y.to_numpy(), win.fold.to_numpy()
    use = win.am_max.to_numpy() > TRIGGER_G
    X = F[cols].to_numpy()
    models = {k: train_for_fold(X, y, fold, use, k, params=params) for k in (1, 2, 3, 4)}
    evs = []
    for r in range(len(rec)):
        m, thr = models[int(rec.fold.iat[r])]
        ev = candidates(ACC[r], GYR[r], m, thr, cols)
        if len(ev):
            evs.append(ev.assign(rec=r))
    EV = pd.concat(evs, ignore_index=True)
    EV['stage3'] = stage3_pass(EV)
    is_fall, imp = rec.is_fall.to_numpy(), rec.impact.to_numpy()
    at_imp = is_fall[EV.rec] & (np.abs(EV.impact.to_numpy() - imp[EV.rec]) <= MATCH_S * FS)
    EV['label'] = np.where(at_imp, 'fall', np.where(is_fall[EV.rec], 'fall rec, not impact', 'adl'))
    EV['dataset'] = rec.dataset.to_numpy()[EV.rec]
    EV['subset'] = np.where(EV.dataset == 'FallAllD', 'FallAllD', 'WEDA ' + rec.group.to_numpy()[EV.rec])
    EV['person'] = rec.person.to_numpy()[EV.rec]
    return rec, ACC, GYR, EV


def strictest_threshold(scores, y, need):
    """Highest threshold that still flags at least `need` of the fall windows (y == 1)."""
    fall = np.sort(scores[y == 1])[::-1]
    if len(fall) == 0:
        return np.inf
    k = int(np.ceil(need * len(fall))) - 1
    return float(fall[min(max(k, 0), len(fall) - 1)])
