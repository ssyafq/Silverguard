"""Shared helpers for notebooks/fall/falling-DL (the fall detector, tested the way the activity model was).

The CURRENT watch pipeline is imported from ../fall model/ (fad_utils.py, export_models_to_c.py), not copied,
so what is tested here is exactly what made firmware/silverguard_logger/fall_model.h.

Stages 1-3 (random forests) were run with anaconda's Python, scikit-learn 1.2.2 + emlearn 0.23.2 (the versions
the watch forest was made with). That install was replaced on 2026-11-29 (anaconda4 has scikit-learn 1.9.1, no
emlearn), so re-running them now may give slightly different forests.
Stage 4 on (XGBoost, CNN; GPU only) runs in ../../adl/still-moving-DL/.venv-tf:
    ..\\..\\adl\\still-moving-DL\\.venv-tf\\Scripts\\python.exe -m jupyter nbconvert --to notebook --execute --inplace <file>
"""
import sys
from pathlib import Path

import numpy as np
import pandas as pd

FALL_MODEL_DIR = Path(__file__).resolve().parent.parent / 'fall model'
sys.path.insert(0, str(FALL_MODEL_DIR))
import fad_utils as fu                 # noqa: E402  (loading, windows, features)
try:
    import export_models_to_c as ex    # noqa: E402  (the watch forest settings, threshold rule, vote fraction)
except ModuleNotFoundError as err:     # .venv-tf has no emlearn; it is only used for writing C files, not here
    if err.name != 'emlearn':
        raise
    import types
    sys.modules['emlearn'] = types.ModuleType('emlearn')
    import export_models_to_c as ex    # noqa: E402

DATA_DIR = Path('processed')           # git-ignored
RESULTS_DIR = Path('results')
SEED = ex.SEED
FEATURES = 'accel + gyro (magnitude)'  # the 14 features the watch uses
OLD_TEST_SUBJECTS = ex.TEST_SUBJECTS   # the single split behind the 94% / ~86 per hour in context.md


def load_fallalld():
    """FallAllD wrist (D2) cut into the watch's 2.5 s windows, cached in processed/.

    returns: win (DataFrame: rec, subject, activity, start, y), X (n, 14) float32, cols, trig (n,) bool,
             trials (one row per recording)
    """
    cache = DATA_DIR / 'fallalld_d2_windows.npz'
    if cache.exists():
        z = np.load(cache, allow_pickle=True)
        win = pd.DataFrame({c: z[f'win_{c}'] for c in ('rec', 'subject', 'activity', 'start', 'y')})
        trials = pd.DataFrame({c: z[f'tr_{c}'] for c in ('subject', 'activity', 'trial', 'is_fall')})
        return win, z['X'], list(z['cols']), z['trig'], trials
    trials, ACC, GYR = fu.load_device()
    win, wa, wg = fu.make_windows(ACC, GYR, trials)[:3]
    Xdf = fu.make_features(wa, wg)
    cols = fu.feature_sets(Xdf.columns)[FEATURES]
    X = Xdf[cols].to_numpy(np.float32)
    trig = Xdf['am_max'].to_numpy() > ex.TRIGGER_G
    DATA_DIR.mkdir(exist_ok=True)
    np.savez_compressed(cache, X=X, cols=np.array(cols), trig=trig,
                        **{f'win_{c}': win[c].to_numpy() for c in win},
                        **{f'tr_{c}': trials[c].to_numpy() for c in trials})
    return win, X, cols, trig, trials


def load_fallalld_recordings():
    """Whole FallAllD wrist recordings (for simulating the watch). Cached in processed/.

    returns: trials (subject, activity, trial, is_fall, impact = sample of the biggest |a|), ACC, GYR (n, 1000, 3)
    """
    cache = DATA_DIR / 'fallalld_d2_recordings.npz'
    if cache.exists():
        z = np.load(cache)
        trials = pd.DataFrame({k: z[f'tr_{k}'] for k in ('subject', 'activity', 'trial', 'is_fall', 'impact')})
        return trials, z['ACC'], z['GYR']
    trials, ACC, GYR = fu.load_device()
    trials['impact'] = np.where(trials.is_fall, np.linalg.norm(ACC, axis=2).argmax(1), -1)
    DATA_DIR.mkdir(exist_ok=True)
    np.savez_compressed(cache, ACC=ACC, GYR=GYR, **{f'tr_{k}': trials[k].to_numpy() for k in trials})
    return trials, ACC, GYR


def load_weda_recordings():
    """WEDA-FALL 50 Hz recordings via fad_utils.load_weda, cached in processed/. -> trials, list of acc, list of gyr"""
    cache = DATA_DIR / 'weda_recordings.npz'
    if cache.exists():
        z = np.load(cache, allow_pickle=True)
        trials = pd.DataFrame({k: z[f'tr_{k}'] for k in z['tr_cols']})
        n = trials.n.to_numpy()
        cut = np.cumsum(n)[:-1]
        return trials, np.split(z['ACC'], cut), np.split(z['GYR'], cut)
    trials, accs, gyrs = fu.load_weda()
    DATA_DIR.mkdir(exist_ok=True)
    np.savez_compressed(cache, ACC=np.concatenate(accs), GYR=np.concatenate(gyrs), tr_cols=np.array(trials.columns),
                        **{f'tr_{k}': trials[k].to_numpy() for k in trials})
    return trials, accs, gyrs


def train_watch_forest(X, y, groups, trig, n_jobs=2):
    """The watch recipe on these people: threshold by the 90%-recall rule, forest on triggered windows."""
    thr = pick_threshold(X, y, groups, trig, n_jobs)
    return _fit(X[trig], y[trig], n_jobs), thr


def window_hours(n_windows):
    """Hours of data that n non-fall windows stand for: one window every HOP samples (same as ex.evaluate)."""
    return n_windows * fu.HOP / fu.FS_OUT / 3600


def person_counts(win, pred):
    """One row per person: fall windows caught, fall recordings caught, false alarm windows, hours of non-fall.

    Definitions are the ones behind the current numbers (export_models_to_c.evaluate):
      recall          = fall windows (the window holding the impact) predicted fall / all fall windows
      false alarms/h  = non-fall windows predicted fall / hours those non-fall windows cover
      falls caught    = fall recordings with at least one fall window predicted fall
    """
    d = win.assign(p=np.asarray(pred).astype(int))
    rows = []
    for s, g in d.groupby('subject'):
        f, n = g[g.y == 1], g[g.y == 0]
        rec = f.groupby('rec').p.max()
        rows.append({'subject': int(s), 'fall_windows': len(f), 'tp': int(f.p.sum()),
                     'fall_recs': len(rec), 'recs_caught': int(rec.sum()),
                     'fp': int(n.p.sum()), 'hours': window_hours(len(n))})
    return pd.DataFrame(rows)


def pooled(c):
    """Pooled scores from person_counts rows (sums over people, then ratios)."""
    out = {'recall': c.tp.sum() / c.fall_windows.sum(), 'false_alarms_per_h': c.fp.sum() / c.hours.sum()}
    if 'recs_caught' in c:                     # window tables (Stages 1-2); event tables count recordings in tp
        out['falls_caught'] = f'{int(c.recs_caught.sum())}/{int(c.fall_recs.sum())}'
    return out


def _fit(X, y, n_jobs):
    return ex.new_rf(ex.SMALL).set_params(n_jobs=n_jobs).fit(X, y)


def pick_threshold(X, y, groups, trig, n_jobs=2):
    """export_models_to_c.pick_threshold with a thread limit: strictest vote fraction keeping 90% recall,
    from a 5-fold grouped CV on these (training) people only."""
    from sklearn.model_selection import GroupKFold
    Xs, ys, gs = X[trig], y[trig], groups[trig]
    score = np.zeros(len(ys))
    for a, b in GroupKFold(5).split(Xs, ys, gs):
        score[b] = ex.vote_fraction(_fit(Xs[a], ys[a], n_jobs), Xs[b])
    need = min(ex.MIN_RECALL * y.sum() / ys.sum(), 1.0)
    for t in np.unique(score)[::-1]:
        if (score[ys == 1] >= t).mean() >= need:
            return float(t)
    return 0.0


def leave_one_person_out(X, y, groups, trig, n_jobs=2):
    """The watch recipe (trigger + 30-tree forest + threshold rule), one fold per person.

    returns: pred (0/1 per window), votes (vote fraction, NaN below the trigger), {person: threshold}
    """
    votes = np.full(len(y), np.nan)
    pred = np.zeros(len(y), dtype=int)
    thr = {}
    for p in np.unique(groups):
        te = groups == p
        tr = ~te
        t = pick_threshold(X[tr], y[tr], groups[tr], trig[tr], n_jobs)
        rf = _fit(X[tr & trig], y[tr & trig], n_jobs)
        s = np.full(te.sum(), np.nan)
        s[trig[te]] = ex.vote_fraction(rf, X[te][trig[te]])
        votes[te], thr[int(p)] = s, t
        pred[te] = (np.nan_to_num(s, nan=-1) >= t).astype(int)
    return pred, votes, thr


def paired_bootstrap_people(ca, cb, n=10_000):
    """Pooled (a - b) for recall and false alarms/h, with 95% ranges from resampling the SAME people for both.

    ca, cb: person_counts tables for two models on the same people, same order.
    """
    assert (ca.subject.to_numpy() == cb.subject.to_numpy()).all()
    rng = np.random.default_rng(SEED)
    idx = rng.integers(0, len(ca), (n, len(ca)))

    def draw(c):
        tp, fw, fp, h = (c[k].to_numpy()[idx].sum(1) for k in ('tp', 'fall_windows', 'fp', 'hours'))
        with np.errstate(invalid='ignore'):
            return tp / fw, fp / h
    (ra, fa), (rb, fb) = draw(ca), draw(cb)
    pa, pb = pooled(ca), pooled(cb)
    out = {}
    for name, d, point in (('recall', ra - rb, pa['recall'] - pb['recall']),
                           ('false_alarms_per_h', fa - fb, pa['false_alarms_per_h'] - pb['false_alarms_per_h'])):
        out[name] = (point, np.nanpercentile(d, 2.5), np.nanpercentile(d, 97.5))
    return out


def bootstrap_people(c, n=10_000):
    """95% ranges for pooled recall and false alarms/h, from resampling PEOPLE (with replacement).

    WHY people, not windows: windows from one person are alike, so resampling windows would give ranges
    that are far too narrow. Pooled = sum over the drawn people, then the ratio, like the point estimate.
    """
    rng = np.random.default_rng(SEED)
    idx = rng.integers(0, len(c), (n, len(c)))
    tp, fw, fp, h = (c[k].to_numpy()[idx].sum(1) for k in ('tp', 'fall_windows', 'fp', 'hours'))
    with np.errstate(invalid='ignore'):
        rec = tp / fw                    # NaN in the (rare) draw with no fall person
    fa = fp / h
    return {'recall_lo': np.nanpercentile(rec, 2.5), 'recall_hi': np.nanpercentile(rec, 97.5),
            'fa_lo': np.percentile(fa, 2.5), 'fa_hi': np.percentile(fa, 97.5)}
