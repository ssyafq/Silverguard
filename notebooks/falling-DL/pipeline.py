"""The watch's fall pipeline, simulated sample-for-sample on whole recordings (firmware/FinalPrototype/*.ino).

Every 25 samples (0.5 s) the watch looks at the newest 125 samples (2.5 s):
  stage 1  peak |a| > 2.5 g
  stage 2  forest vote fraction >= threshold                 -> a CANDIDATE (then a 5 s lockout)
  stage 3  wrist turned > 20 deg: gravity direction 1.5-0.5 s before the spike vs 1.0-2.5 s after it
  stage 4  falling motion in the 1 s before the spike: rejected if |a| never dipped below 0.85 g
           AND rotation stayed under 150 deg/s   (the accel-only version keeps only the dip test)

Firmware details kept on purpose:
  - the spike = the first largest |a| sample in the 2.5 s window that fired
  - a candidate sets the 5 s lockout even if stage 3 or 4 then rejects it
  - if the turn can't be measured (under 10 samples before the spike) the watch ALARMS (turn = -1 passes)
  - if the recording ends before the 2.5 s after the spike, the decision is "unresolved"; it is counted as an
    alarm (on the watch a break in the data also alarms: missing a fall is worse than a false alarm)

`candidates()` returns every candidate with its turn / dip / rotation numbers, so the stage 3 and 4 thresholds
can be changed afterwards without re-running the forest.
"""
import numpy as np
import pandas as pd

import common as c

fu, ex = c.fu, c.ex
WIN = fu.WIN                               # 125
STEP = 25                                  # run every 0.5 s
FIRST_END = 128                            # the watch's ring holds 128 samples before the first run
LOCKOUT = 5 * fu.FS_OUT
PRE, POST = (-75, -25), (50, 125)
MOTION_FROM = -50
TURN_DEG, NO_DIP_ABOVE_G, SLOW_TURN_BELOW_DPS = 20.0, 0.85, 150.0
MATCH_S = 2.0                              # a fall counts as caught if an alarm's spike is within 2 s of the impact


def _angle(u, v):
    nu, nv = np.linalg.norm(u), np.linalg.norm(v)
    if nu < 1e-6 or nv < 1e-6:
        return 180.0
    return float(np.degrees(np.arccos(np.clip(np.dot(u, v) / (nu * nv), -1, 1))))


def candidates(acc, gyr, model=None, trigger_g=ex.TRIGGER_G):
    """One recording -> DataFrame of candidates (impact, score, turn, min_g_before, max_dps_before, unresolved).

    model: dict(rf, thr, cols) for the forest, dict(score, thr) for any other model (score takes accel windows),
           or None for stage 1 only (every trigger is a candidate).
    gyr may be None (accel only): then max_dps_before is NaN.
    """
    n = len(acc)
    ends = np.arange(FIRST_END, n + 1, STEP)
    if len(ends) == 0:
        return pd.DataFrame(columns=['impact', 'score', 'turn', 'min_g_before', 'max_dps_before', 'unresolved'])
    am = np.linalg.norm(acc, axis=1)
    gm = None if gyr is None else np.linalg.norm(gyr, axis=1)
    idx = ends[:, None] - WIN + np.arange(WIN)[None, :]
    wam = am[idx]
    fire = wam.max(1) > trigger_g
    score = np.full(len(ends), np.nan)
    if model is not None and fire.any():
        k = np.where(fire)[0]
        if 'score' in model:                              # any model with score(acc windows), e.g. models.XGB / CNN
            score[k] = model['score'](acc[idx[k]])
        else:                                             # the watch's forest: dict(rf, thr, cols)
            wg = np.zeros((len(k), WIN, 3), np.float32) if gyr is None else gyr[idx[k]]
            F = fu.make_features(acc[idx[k]], wg)[model['cols']].to_numpy(np.float32)
            score[k] = ex.vote_fraction(model['rf'], F)
        fire = fire & (np.nan_to_num(score, nan=-1) >= model['thr'])
    rows, lock = [], -1
    for k in np.where(fire)[0]:
        newest = ends[k] - 1
        if newest < lock:
            continue
        lock = newest + LOCKOUT
        imp = int(ends[k] - WIN + wam[k].argmax())
        a0, a1 = max(imp + PRE[0], 0), imp + PRE[1]
        unresolved = imp + POST[1] > n
        if unresolved:
            turn = np.nan
        elif a1 - a0 < 10:
            turn = -1.0                                   # can't measure -> passes stage 3, like the watch
        else:
            turn = _angle(acc[a0:a1].sum(0), acc[imp + POST[0]:imp + POST[1]].sum(0))
        m0 = max(imp + MOTION_FROM, 0)
        min_g = float(am[m0:imp].min()) if imp > m0 else 99.0
        max_dps = np.nan if gm is None else float(gm[m0:imp + 1].max())
        rows.append({'impact': imp, 'score': score[k], 'turn': turn, 'min_g_before': min_g,
                     'max_dps_before': max_dps, 'unresolved': unresolved})
    return pd.DataFrame(rows, columns=['impact', 'score', 'turn', 'min_g_before', 'max_dps_before', 'unresolved'])


def confirm(ev, stage3=True, stage4='watch', turn_deg=TURN_DEG, dip_g=NO_DIP_ABOVE_G, rot_dps=SLOW_TURN_BELOW_DPS):
    """Which candidates become alarms. stage4: 'watch' (dip AND rotation), 'dip' (accel only), or None."""
    ok = np.ones(len(ev), bool)
    if stage3:
        no_turn = (ev.turn >= 0) & (ev.turn <= turn_deg)          # NaN (unresolved) -> False -> passes
        ok &= ~no_turn.to_numpy()
    if stage4 == 'watch':
        ok &= ~((ev.min_g_before > dip_g) & (ev.max_dps_before < rot_dps)).to_numpy()
    elif stage4 == 'dip':
        ok &= ~(ev.min_g_before > dip_g).to_numpy()
    return ok


def lockout_losses(ev, alarm, trials):
    """Fall recordings missed at the impact because an EARLIER candidate (2-5 s before) started the lockout.

    -> DataFrame: rec, offset_s of the earlier candidate, whether that earlier candidate became an alarm.
    The earlier candidate's alarm, if any, still alerts the carer; if it was rejected, the fall is lost.
    """
    imp = trials.impact.to_numpy()
    e = ev.assign(alarm=alarm, off=(ev.impact - imp[ev.rec]) / fu.FS_OUT)
    e = e[trials.is_fall.to_numpy()[e.rec]]
    rows = []
    for r, g in e.groupby('rec'):
        if (g.off.abs() <= MATCH_S).any():
            continue                                    # a candidate at the impact: not a lockout loss
        early = g[(g.off < -MATCH_S) & (g.off >= -LOCKOUT / fu.FS_OUT)]
        if len(early):
            k = early.iloc[-1]
            rows.append({'rec': int(r), 'offset_s': float(k.off), 'early_alarm': bool(k.alarm)})
    return pd.DataFrame(rows, columns=['rec', 'offset_s', 'early_alarm'])


def run_recordings(accs, gyrs, models, trigger_g=ex.TRIGGER_G):
    """Candidates for many recordings. models: one model (or None) per recording. -> DataFrame with 'rec'."""
    out = []
    for r, (A, G, m) in enumerate(zip(accs, gyrs, models)):
        ev = candidates(A, G, m, trigger_g)
        if len(ev):
            out.append(ev.assign(rec=r))
    return pd.concat(out, ignore_index=True) if out else pd.DataFrame()


def score_events(ev, alarm, trials, lengths):
    """Per-person counts, with the column names common.bootstrap_people expects.

    tp / fall_windows = fall recordings caught / fall recordings (an alarm within 2 s of the impact)
    tp_any            = fall recordings with any alarm at all (lenient: an early spike in the same fall counts)
    fp / hours        = alarms in daily-activity recordings / hours of daily-activity recording
    Also: extra = alarms in fall recordings away from the impact; adl_recs_alarmed.
    """
    e = ev[alarm].copy()
    imp = trials.impact.to_numpy()
    is_fall = trials.is_fall.to_numpy()
    e['fall_rec'] = is_fall[e.rec]
    e['hit'] = e.fall_rec & (np.abs(e.impact - imp[e.rec]) <= MATCH_S * fu.FS_OUT)
    caught = np.zeros(len(trials), bool)
    caught[e.rec[e.hit].unique()] = True
    any_alarm = np.zeros(len(trials), bool)                   # lenient: any alarm during the fall recording
    any_alarm[e.rec[e.fall_rec].unique()] = True
    n_alarm = np.bincount(e.rec, minlength=len(trials))
    n_hit = np.bincount(e.rec[e.hit], minlength=len(trials))
    d = pd.DataFrame({'subject': trials.subject.to_numpy(), 'fall': is_fall, 'caught': caught, 'any_alarm': any_alarm,
                      'alarms': n_alarm, 'hits': n_hit, 'hours': np.asarray(lengths) / fu.FS_OUT / 3600})
    rows = []
    for s, g in d.groupby('subject'):
        f, a = g[g.fall], g[~g.fall]
        rows.append({'subject': int(s), 'fall_windows': len(f), 'tp': int(f.caught.sum()), 'tp_any': int(f.any_alarm.sum()),
                     'fp': int(a.alarms.sum()), 'hours': a.hours.sum(),
                     'adl_recs': len(a), 'adl_recs_alarmed': int((a.alarms > 0).sum()),
                     'extra': int((f.alarms - f.hits).clip(lower=0).sum())})
    return pd.DataFrame(rows)


def summary_row(name, cnt):
    p, b = c.pooled(cnt), c.bootstrap_people(cnt)
    return {'pipeline': name,
            'falls caught': f"{int(cnt.tp.sum())}/{int(cnt.fall_windows.sum())}",
            'any alarm in fall rec': f"{int(cnt.tp_any.sum())}/{int(cnt.fall_windows.sum())}",
            'recall (95% range)': f"{p['recall']:.1%} ({b['recall_lo']:.1%} to {b['recall_hi']:.1%})",
            'false alarms/h (95% range)': f"{p['false_alarms_per_h']:.1f} ({b['fa_lo']:.1f} to {b['fa_hi']:.1f})",
            'ADL recordings alarmed': f"{int(cnt.adl_recs_alarmed.sum())}/{int(cnt.adl_recs.sum())}",
            'recall': p['recall'], 'fa_per_h': p['false_alarms_per_h']}
