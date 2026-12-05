"""Physics features of one fall candidate, measured around its spike (the impact sample).

A fall has three phases; each feature describes one of them:

  DESCENT (the 1 s before the spike)   the wrist goes down and feels lighter than 1 g
  IMPACT  (around the spike)           the floor stops it
  AFTER   (1.5 to 3.0 s after)         the person lies still

All features are axis-free: they use |a|, |gyro|, or directions measured against gravity, so they mean the same on
FallAllD, WEDA-FALL and our watch, whose x/y/z axes differ. Accel in g, gyro in deg/s, 50 Hz.

Physics used (see the lessons in the session notes):
  - the accelerometer reads (motion acceleration) + 1 g pointing UP, so when still it points "up"
  - vertical motion acceleration = (reading . up - 1) * 9.81 m/s^2; adding it up over time gives vertical speed
  - momentum change at the impact = area under (|a| - 1 g), whatever the surface (a mattress spreads the same area
    over a longer time, so the PEAK drops but the AREA doesn't)
"""
import numpy as np

FS = 50
G = 9.81                         # m/s^2 per g
REF = (-100, -50)                # "up" measured from -2.0 to -1.0 s (before the fall starts)
DESCENT = (-50, -2)              # the 1 s before the spike, stopping 40 ms before it
IMPACT = (-5, 10)                # -0.1 to +0.2 s around the spike
AFTER = (75, 150)                # +1.5 to +3.0 s (99% of falls in both datasets have this much recording)
BEFORE_ACTIVITY = (-150, -50)    # -3.0 to -1.0 s: what the person was doing before
NAMES = ['dip_min_g', 'dip_time_s', 'weightless_dv', 'v_down_fixed', 'drop_fixed_m', 'v_down_gyro', 'drop_gyro_m',
         'impact_dv', 'still_std_g', 'moving_frac', 'gyro_after_dps', 'before_std_g']


def _seg(x, imp, span):
    a, b = imp + span[0], imp + span[1]
    if a < 0 or b > len(x):
        return None
    return x[a:b]


def track_up(u0, gyr_seg, sign):
    """Keep track of the "up" direction in the chip's axes while it rotates.

    A direction fixed in the room, seen from a chip turning at w (rad/s), changes as du/dt = -w x u.
    sign (+1 or -1) is the gyro's sign convention, which differs between devices (FallAllD's runs the other way).
    -> (n, 3) unit vectors, one per gyro sample.
    """
    u = np.asarray(u0, float) / np.linalg.norm(u0)
    out = np.empty((len(gyr_seg), 3))
    w = np.radians(gyr_seg) * sign
    for t in range(len(gyr_seg)):
        out[t] = u
        u = u - np.cross(w[t], u) / FS
        u /= np.linalg.norm(u)
    return out


def _vertical(acc_seg, ups):
    """Vertical speed and drop over a segment. ups: (n, 3) or (3,) unit "up" per sample.
    -> (max downward speed m/s, max drop m)."""
    a_up = (np.sum(acc_seg * ups, axis=1) - 1.0) * G           # vertical motion acceleration, up = +
    v_up = np.cumsum(a_up) / FS                                  # speed starts at 0 at the start of the segment
    h = np.cumsum(v_up) / FS
    return float(max(0.0, -v_up.min())), float(max(0.0, -h.min()))


def features(acc, gyr, imp, gyro_sign=1):
    """All features of one candidate. acc, gyr: the whole recording (n, 3). imp: spike sample. NaN = not enough data."""
    f = dict.fromkeys(NAMES, np.nan)
    am, gm = np.linalg.norm(acc, axis=1), np.linalg.norm(gyr, axis=1)

    d = _seg(am, imp, DESCENT)
    if d is not None:
        f['dip_min_g'] = float(d.min())
        f['dip_time_s'] = float((d < 0.8).sum() / FS)
        f['weightless_dv'] = float(np.clip(1.0 - d, 0, None).sum() * G / FS)   # speed gained while feeling light

    ref = _seg(acc, imp, REF)
    seg_a = _seg(acc, imp, (REF[1], DESCENT[1]))                 # from the end of the reference to the spike
    seg_g = _seg(gyr, imp, (REF[1], DESCENT[1]))
    if ref is not None and seg_a is not None:
        up0 = ref.mean(0)
        if np.linalg.norm(up0) > 0.5:                            # a sensible gravity reading
            up0 = up0 / np.linalg.norm(up0)
            f['v_down_fixed'], f['drop_fixed_m'] = _vertical(seg_a, up0)
            ups = track_up(up0, seg_g, gyro_sign)
            f['v_down_gyro'], f['drop_gyro_m'] = _vertical(seg_a, ups)

    i = _seg(am, imp, IMPACT)
    if i is not None:
        f['impact_dv'] = float(np.clip(i - 1.0, 0, None).sum() * G / FS)       # momentum change per kg, m/s

    p = _seg(am, imp, AFTER)
    if p is not None:
        f['still_std_g'] = float(p.std())
        f['moving_frac'] = float((np.abs(p - 1.0) > 0.1).mean())
        f['gyro_after_dps'] = float(_seg(gm, imp, AFTER).mean())

    b = _seg(am, imp, BEFORE_ACTIVITY)
    if b is not None:
        f['before_std_g'] = float(b.std())
    return f


def tracking_error(acc, gyr, imp, sign):
    """Physics check: start from "up" before the fall, follow it with the gyro through the fall, and compare with
    the "up" the accelerometer measures once the wrist is still afterwards. -> angle error in degrees (NaN if no data).
    The right gyro sign gives a small error; the wrong one sends "up" the wrong way round."""
    ref, after = _seg(acc, imp, REF), _seg(acc, imp, (50, 125))
    seg_g = _seg(gyr, imp, (REF[1], 50))
    if ref is None or after is None or seg_g is None:
        return np.nan
    u0, u1 = ref.mean(0), after.mean(0)
    if sign == 0:                                                # no tracking: "up" assumed not to move
        u_end = u0 / np.linalg.norm(u0)
    else:
        ups = track_up(u0, seg_g, sign)
        u_end = ups[-1]
    c = np.dot(u_end, u1) / np.linalg.norm(u1)
    return float(np.degrees(np.arccos(np.clip(c, -1, 1))))
