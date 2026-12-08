"""Capture-24 for the fall pipeline: real-life spikes (no falls), and the watch's rules run on them.

Capture-24: 151 people, ~20 h each of normal life, wrist accelerometer (no gyro), cached by
notebooks/adl/still-moving-DL as 30 s windows at 50 Hz in g, low-pass filtered at 20 Hz, with a camera activity label per
window (sleep / sedentary / light / moderate-vigorous).

Two ways to run the watch on it:
  candidates_fast()          one stretch at a time, model inside (the copy checked in 06_capture24_false_alarms.ipynb)
  triggered() + decide()     every window past 2.5 g is found and described ONCE (features, spike, turn, stillness);
                             then any stage 2 model is applied by scoring those rows and replaying the 5 s lockout.
                             Same result, much faster when many models are compared (07_capture24_hard_negatives.ipynb).
"""
import sys
from pathlib import Path

import numpy as np
import pandas as pd
from scipy.signal import butter, sosfiltfilt

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'testing for gyro'))
import gyro_common as gc  # noqa: E402

C24 = HERE.parent.parent / 'adl' / 'still-moving-DL' / 'processed'
LEVEL = ['sleep', 'sedentary', 'light', 'moderate-vigorous']
CLIP_G = 4.0
G = 9.81
AFTER = (75, 150)            # physics_features.AFTER: +1.5 to +3.0 s
IMPACT = (-5, 10)            # physics_features.IMPACT
WIN_30S = 1500               # samples in one cached 30 s window
PHYS = ['still_std_g', 'moving_frac', 'impact_dv']


def lowpass(acc, fs=gc.FS, cut_hz=20.0):
    """The Capture-24 cache's filter (4th-order Butterworth at 20 Hz, forwards and backwards), for the fall data.

    WHY: if only the "not a fall" examples are smooth, a model can learn "smooth = not a fall" (a device difference,
    not a fall difference). Re-clipped to +-4 g afterwards, as the fall data was before.
    """
    if len(acc) < 30:                                   # too short to filter (sosfiltfilt's padding)
        return acc
    sos = butter(4, cut_hz, fs=fs, output='sos')
    return np.clip(sosfiltfilt(sos, acc, axis=0), -CLIP_G, CLIP_G).astype(acc.dtype)


def people():
    return sorted(p.stem for p in C24.glob('P*.npz'))


def folds(persons, seed=7, k=5):
    """Each Capture-24 person -> one of k folds (seeded, sizes differ by at most 1). -> dict person -> fold."""
    order = np.random.default_rng(seed).permutation(len(persons))
    return {persons[i]: int(r % k) for r, i in enumerate(order)}


def stretches(pid):
    """One person -> (hours of wear, list of (acc (n, 3) clipped to +-4 g, activity label per 30 s window))."""
    z = np.load(C24 / f'{pid}.npz')
    X, start, y4 = z['X'], z['start'], z['y4']
    cut = np.flatnonzero(np.diff(start) != 30_000_000_000) + 1       # ns; 30 s apart = continuous
    out = [(np.clip(X[a:b].reshape(-1, 3), -CLIP_G, CLIP_G), y4[a:b]) for a, b in zip(np.r_[0, cut], np.r_[cut, len(X)])]
    return len(X) * 30 / 3600, out


def accel_physics(am, imp):
    """still_std_g, moving_frac, impact_dv of one spike from |a| (same as physics_features.features)."""
    f = dict.fromkeys(PHYS, np.nan)
    a, b = imp + IMPACT[0], imp + IMPACT[1]
    if a >= 0 and b <= len(am):
        f['impact_dv'] = float(np.clip(am[a:b] - 1.0, 0, None).sum() * G / gc.FS)
    a, b = imp + AFTER[0], imp + AFTER[1]
    if b <= len(am):
        p = am[a:b]
        f['still_std_g'] = float(p.std())
        f['moving_frac'] = float((np.abs(p - 1.0) > 0.1).mean())
    return f


def _turn(acc, imp, n):
    a0, a1 = max(imp + gc.PRE[0], 0), imp + gc.PRE[1]
    if imp + gc.POST[1] > n:
        return np.nan
    if a1 - a0 < 10:
        return -1.0
    return gc._angle(acc[a0:a1].sum(0), acc[imp + gc.POST[0]:imp + gc.POST[1]].sum(0))


def candidates_fast(acc, model, thr):
    """Stage 1 + 2 + lockout on one continuous stretch (copied unchanged from 06_capture24_false_alarms.ipynb)."""
    n = len(acc)
    ends = np.arange(gc.FIRST_END, n + 1, gc.STEP)
    if len(ends) == 0:
        return pd.DataFrame(columns=['impact', 'score', 'turn'])
    am = np.linalg.norm(acc, axis=1)
    roll = pd.Series(am).rolling(gc.WIN).max().to_numpy()
    k = np.flatnonzero(roll[ends - 1] > gc.TRIGGER_G)
    score = np.full(len(ends), np.nan)
    fire = np.zeros(len(ends), bool)
    if len(k):
        idx = ends[k][:, None] - gc.WIN + np.arange(gc.WIN)[None, :]
        Fk = gc.magnitude_features(acc[idx], np.zeros_like(acc[idx]))[gc.ACCEL].to_numpy()
        score[k] = model.predict_proba(Fk)[:, 1]
        fire[k] = score[k] >= thr
    rows, lock = [], -1
    for j in np.flatnonzero(fire):
        newest = ends[j] - 1
        if newest < lock:
            continue
        lock = newest + gc.LOCKOUT
        imp = int(ends[j] - gc.WIN + am[ends[j] - gc.WIN:ends[j]].argmax())
        rows.append({'impact': imp, 'score': score[j], 'turn': _turn(acc, imp, n)})
    return pd.DataFrame(rows, columns=['impact', 'score', 'turn'])


def triggered_one(acc, y4):
    """Every 0.5 s window of one stretch whose max |a| passes 2.5 g, described once.

    -> DataFrame: end (sample after the window), impact (its max), turn, cut_short (the 3 s after the spike run past
    the stretch end), level, the 8 stage 2 features, still_std_g, moving_frac, impact_dv.
    """
    n = len(acc)
    ends = np.arange(gc.FIRST_END, n + 1, gc.STEP)
    if len(ends) == 0:
        return None
    am = np.linalg.norm(acc, axis=1)
    roll = pd.Series(am).rolling(gc.WIN).max().to_numpy()
    k = np.flatnonzero(roll[ends - 1] > gc.TRIGGER_G)
    if not len(k):
        return None
    e = ends[k]
    idx = e[:, None] - gc.WIN + np.arange(gc.WIN)[None, :]
    F = gc.magnitude_features(acc[idx], np.zeros_like(acc[idx]))[gc.ACCEL].reset_index(drop=True)
    imp = e - gc.WIN + am[idx].argmax(1)
    per_imp = {int(i): {'turn': _turn(acc, int(i), n), **accel_physics(am, int(i))} for i in np.unique(imp)}
    D = pd.DataFrame([per_imp[int(i)] for i in imp])
    out = pd.DataFrame({'end': e, 'impact': imp, 'cut_short': imp + 150 > n,
                        'level': np.array(LEVEL)[y4[np.minimum(imp // WIN_30S, len(y4) - 1)]]})
    return pd.concat([out, D, F], axis=1)


def triggered(cache=None, log_every=25):
    """All people -> (T: one row per window past 2.5 g, with person and stretch ids; hours: dict person -> hours).

    cache: a .pkl path; read if it exists, else written. Light CPU work (numpy), no training.
    """
    if cache is not None and Path(cache).exists():
        T, hours = pd.read_pickle(cache)
        return T, hours
    parts, hours, sid = [], {}, 0
    for i, pid in enumerate(people()):
        h, st = stretches(pid)
        hours[pid] = h
        for acc, y4 in st:
            t = triggered_one(acc, y4)
            if t is not None:
                parts.append(t.assign(person=pid, stretch=sid))
            sid += 1
        if log_every and (i + 1) % log_every == 0:
            print(f'  {i + 1} people')
    T = pd.concat(parts, ignore_index=True)
    if cache is not None:
        Path(cache).parent.mkdir(exist_ok=True)
        pd.to_pickle((T, hours), cache)
    return T, hours


def decide(T, score, thr):
    """Replay stage 2 + the 5 s lockout over precomputed rows.

    score: stage 2 score per row of T; thr: one number or an array per row (each person's fold threshold).
    -> boolean mask of the rows that become candidates (the first firing window after each lockout).
    """
    fire = np.asarray(score) >= np.asarray(thr)
    cand = np.zeros(len(T), bool)
    stretch, end = T.stretch.to_numpy(), T.end.to_numpy()
    last_s, lock = -1, -1
    for j in np.flatnonzero(fire):                      # rows are in stretch order, then time order
        if stretch[j] != last_s:
            last_s, lock = stretch[j], -1
        newest = end[j] - 1
        if newest < lock:
            continue
        lock = newest + gc.LOCKOUT
        cand[j] = True
    return cand
