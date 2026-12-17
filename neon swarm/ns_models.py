"""Neon Swarm shared ML models, rich causal physics features, 2-tier FSM, and ESP32-S3 resource estimators.

Scope:
    Shared between `02_feature_engineering_experiments.ipynb` and `03_esp32_candidate_benchmark.ipynb`.
    All XGBoost and PyTorch training runs strictly on CUDA GPU (`ns_data.require_gpu()`).
    All features are 100% axis-free (SO(3)-invariant) and strictly causal up to their declared horizon.
"""
from __future__ import annotations

import math
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple

import numpy as np
import pandas as pd
import xgboost as xgb

import ns_data as nsd

NEON_DIR = nsd.NEON_DIR
CACHE_DIR = NEON_DIR / "cache"
CACHE_DIR.mkdir(exist_ok=True)
C24_RICH_CACHE = CACHE_DIR / "c24_rich_impacts.pkl"

FS = nsd.FS
G = nsd.G


# --------------------------------------------------------------------------- Exact Rodrigues & Adaptive Mahony AHRS
def track_up_rodrigues(u0: np.ndarray, gyr_seg: np.ndarray, sign: int, fs: int = FS) -> np.ndarray:
    """Exact SO(3) Rodrigues rotation of room-fixed 'up' vector through rapid wrist turns.

    Replaces first-order Euler `u = u - (w x u)/fs` in `fall_v2.h` with exact axis-angle rotation:
        du/dt = -w x u  =>  rotate u by angle theta = |w|*dt around axis k = -w/|w|.
    Eliminates Euler coning drift during 500-1500 dps arm flails (~18 FLOPs/sample on ESP32-S3 FPU).
    """
    u = np.asarray(u0, dtype=np.float64)
    n0 = np.linalg.norm(u)
    if n0 < 1e-9:
        return np.zeros((len(gyr_seg), 3), dtype=np.float64)
    u = u / n0
    out = np.empty((len(gyr_seg), 3), dtype=np.float64)
    k_rad = (math.pi / 180.0) * float(sign) / float(fs)

    for t in range(len(gyr_seg)):
        out[t] = u
        # Rotation vector r = -sign * w * dt
        rx = -float(gyr_seg[t, 0]) * k_rad
        ry = -float(gyr_seg[t, 1]) * k_rad
        rz = -float(gyr_seg[t, 2]) * k_rad
        theta = math.sqrt(rx * rx + ry * ry + rz * rz)
        if theta > 1e-7:
            inv_th = 1.0 / theta
            kx, ky, kz = rx * inv_th, ry * inv_th, rz * inv_th
            ct, st = math.cos(theta), math.sin(theta)
            # k x u
            cx = ky * u[2] - kz * u[1]
            cy = kz * u[0] - kx * u[2]
            cz = kx * u[1] - ky * u[0]
            dot = kx * u[0] + ky * u[1] + kz * u[2]
            omc = 1.0 - ct
            u = np.array(
                [
                    u[0] * ct + cx * st + kx * dot * omc,
                    u[1] * ct + cy * st + ky * dot * omc,
                    u[2] * ct + cz * st + kz * dot * omc,
                ],
                dtype=np.float64,
            )
            un = math.sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2])
            if un > 1e-9:
                u /= un
    return out


def track_up_mahony(
    acc_seg: np.ndarray,
    gyr_seg: np.ndarray,
    sign: int,
    kp: float = 1.5,
    gate_g: float = 0.15,
    fs: int = FS,
) -> np.ndarray:
    """Adaptive-gain short-window Mahony complementary gravity tracker (axis-free, causal).

    Starts from the mean accel direction of the first 25 samples (0.5 s), then fuses accel gravity
    correction (Kp=1.5) ONLY when ||a| - 1.0 g| < gate_g (near-static), and runs pure Rodrigues
    gyro integration when dynamic (free-fall / impact / brisk arm swing).
    """
    n = len(acc_seg)
    out = np.empty((n, 3), dtype=np.float64)
    init_n = min(25, n)
    u = acc_seg[:init_n].mean(axis=0).astype(np.float64)
    un = np.linalg.norm(u)
    if un < 1e-6:
        u = np.array([0.0, 0.0, 1.0], dtype=np.float64)
    else:
        u = u / un

    dt = 1.0 / float(fs)
    k_rad = (math.pi / 180.0) * float(sign)

    for t in range(n):
        out[t] = u
        ax, ay, az = float(acc_seg[t, 0]), float(acc_seg[t, 1]), float(acc_seg[t, 2])
        am = math.sqrt(ax * ax + ay * ay + az * az)
        wx = float(gyr_seg[t, 0]) * k_rad
        wy = float(gyr_seg[t, 1]) * k_rad
        wz = float(gyr_seg[t, 2]) * k_rad

        # Adaptive accelerometer gravity correction when near 1 g
        if abs(am - 1.0) < gate_g and am > 0.5:
            anx, any_, anz = ax / am, ay / am, az / am
            # Error e = a_norm x u (pushes u toward measured gravity direction)
            ex = any_ * u[2] - anz * u[1]
            ey = anz * u[0] - anx * u[2]
            ez = anx * u[1] - any_ * u[0]
            wx += kp * ex
            wy += kp * ey
            wz += kp * ez

        # Exact Rodrigues step with r = -w * dt
        rx, ry, rz = -wx * dt, -wy * dt, -wz * dt
        theta = math.sqrt(rx * rx + ry * ry + rz * rz)
        if theta > 1e-7:
            inv_th = 1.0 / theta
            kx, ky, kz = rx * inv_th, ry * inv_th, rz * inv_th
            ct, st = math.cos(theta), math.sin(theta)
            cx = ky * u[2] - kz * u[1]
            cy = kz * u[0] - kx * u[2]
            cz = kx * u[1] - ky * u[0]
            dot = kx * u[0] + ky * u[1] + kz * u[2]
            omc = 1.0 - ct
            u = np.array(
                [
                    u[0] * ct + cx * st + kx * dot * omc,
                    u[1] * ct + cy * st + ky * dot * omc,
                    u[2] * ct + cz * st + kz * dot * omc,
                ],
                dtype=np.float64,
            )
            un = math.sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2])
            if un > 1e-9:
                u /= un
    return out


# --------------------------------------------------------------------------- Periodicity & Gait Resumption Helpers
def max_norm_acf(x: np.ndarray, min_lag: int, max_lag: int) -> float:
    """Max normalized autocorrelation over lags [min_lag, max_lag]. Axis-free, strictly causal."""
    n = len(x)
    if n <= min_lag + 4:
        return np.nan
    xc = x.astype(np.float64) - float(np.mean(x))
    denom = float(np.dot(xc, xc))
    if denom < 1e-6:
        return 0.0
    hi = min(max_lag, n - 2)
    best = 0.0
    for lag in range(min_lag, hi + 1):
        val = float(np.dot(xc[:-lag], xc[lag:])) / denom
        if val > best:
            best = val
    return best


def goertzel_gait_power(x: np.ndarray, freqs_hz: Sequence[float] = (1.2, 1.6, 2.0, 2.4), fs: int = FS) -> float:
    """Normalized Goertzel band power in human walking cadence (1.2-2.4 Hz).

    Runs in O(N * 4) = ~1,000 FLOPs (<0.05 ms on ESP32-S3 FPU). Returns total power in gait bins
    divided by N (scale-consistent with variance of |a|; ~0 when still, >0.01-0.2 when walking).
    """
    n = len(x)
    if n < 25:
        return np.nan
    xc = x.astype(np.float64) - float(np.mean(x))
    total_p = 0.0
    for f_hz in freqs_hz:
        w = 2.0 * math.pi * f_hz / float(fs)
        coeff = 2.0 * math.cos(w)
        s1 = 0.0
        s2 = 0.0
        for v in xc:
            s0 = float(v) + coeff * s1 - s2
            s2 = s1
            s1 = s0
        power = s1 * s1 + s2 * s2 - coeff * s1 * s2
        total_p += max(0.0, power) / (n * n)
    return float(total_p)


# --------------------------------------------------------------------------- Rich Causal Feature Extractor
def extract_rich_features(
    acc_clip: np.ndarray,
    gyr: Optional[np.ndarray],
    imp: int,
    gyro_sign: int = 1,
    acc_unclip: Optional[np.ndarray] = None,
) -> Dict[str, float]:
    """Extract all causal, axis-free features (V2 baseline + bursts + periodicity + morphology + Rodrigues/Mahony + multi-horizon stillness).

    When `gyr is None` (Capture-24 accel-only), skips gyro computation cleanly (~50x faster).
    """
    # Slice locally around imp with [-300, +520] samples (-6.0 s to +10.4 s)
    pad_pre, pad_post = 300, 520
    s0 = max(0, imp - pad_pre)
    s1 = min(len(acc_clip), imp + pad_post)
    ac = acc_clip[s0:s1]
    gy = gyr[s0:s1] if gyr is not None else None
    au = acc_unclip[s0:s1] if acc_unclip is not None else None
    loc = imp - s0
    n = len(ac)

    # Start from data-scientist's parity-checked extended physics features
    f = nsd.extract_extended_physics(ac, gy, loc, gyro_sign=gyro_sign, acc_unclip=au)
    am = np.linalg.norm(ac, axis=1)
    gm = np.linalg.norm(gy, axis=1) if gy is not None else None
    # Explicit NaN-guard on bursts_after_3s when recording ends before +3.0 s (verifier guardrail #19)
    if loc + 150 > n:
        f["bursts_after_3s"] = np.nan
        f["bursts_total_3s"] = np.nan

    # --- 1. Multi-threshold burst counts & macro-isolation (100% accel-only, Capture-24 compatible)
    f["bursts_18g_pre5s"] = float(nsd.count_bursts(am, loc - 250, loc - 10, thr=1.8, min_gap=10))
    f["bursts_25g_pre5s"] = float(nsd.count_bursts(am, loc - 250, loc - 10, thr=2.5, min_gap=10))
    f["bursts_18g_post3s"] = (
        float(nsd.count_bursts(am, loc + 15, loc + 150, thr=1.8, min_gap=10)) if loc + 150 <= n else np.nan
    )
    f["bursts_18g_post5s"] = (
        float(nsd.count_bursts(am, loc + 15, loc + 250, thr=1.8, min_gap=10)) if loc + 250 <= n else np.nan
    )
    f["bursts_25g_post5s"] = (
        float(nsd.count_bursts(am, loc + 15, loc + 250, thr=2.5, min_gap=10)) if loc + 250 <= n else np.nan
    )
    if np.isfinite(f["bursts_18g_post5s"]):
        f["bursts_18g_total_5s"] = f["bursts_18g_pre5s"] + f["bursts_18g_post5s"]
    else:
        f["bursts_18g_total_5s"] = np.nan

    # Peak dominance (isolation of impact vs surrounding [-3..+3 s] and [-5..+5 s])
    if loc - 150 >= 0 and loc + 150 <= n:
        e_core = float(np.sum((am[loc - 10 : loc + 15] - 1.0) ** 2))
        e_win3 = float(np.sum((am[loc - 150 : loc + 150] - 1.0) ** 2))
        f["peak_dominance_3s"] = e_core / max(e_win3, 1e-6)
        f["acf_max_prepost"] = max_norm_acf(am[loc - 150 : loc + 150], min_lag=8, max_lag=60)
    else:
        f["peak_dominance_3s"] = np.nan
        f["acf_max_prepost"] = np.nan

    # Axis-free pre-fall activity context ([-5.0..-1.0 s])
    if loc - 250 >= 0 and loc - 50 <= n:
        pre_seg = am[loc - 250 : loc - 50]
        f["pre_active_frac_5s"] = float((np.abs(pre_seg - 1.0) > 0.15).mean())
    else:
        f["pre_active_frac_5s"] = np.nan

    # --- 2. Clipped-safe & Unclipped impact morphology
    if loc - 5 >= 0 and loc + 10 <= n:
        pk_c = f["peak_g_clip"]
        dv_c = f["impact_dv"]
        f["eff_impact_dur_s"] = float(dv_c / (G * max(pk_c - 1.0, 0.1))) if np.isfinite(dv_c) else np.nan
    else:
        f["eff_impact_dur_s"] = np.nan

    if loc - 4 >= 0 and loc + 23 <= n:
        imp_core = float(np.clip(am[loc - 4 : loc + 6] - 1.0, 0.0, None).sum())
        imp_reb = float(np.clip(am[loc + 6 : loc + 23] - 1.0, 0.0, None).sum())
        f["rebound_ratio"] = imp_reb / max(imp_core, 0.1)
    else:
        f["rebound_ratio"] = np.nan

    if au is not None and np.isfinite(f.get("impact_dv_unclip", np.nan)):
        pk_u = f["peak_g_unclip"]
        dv_u = f["impact_dv_unclip"]
        f["eff_impact_dur_unclip_s"] = float(dv_u / (G * max(pk_u - 1.0, 0.1)))
    else:
        f["eff_impact_dur_unclip_s"] = np.nan

    # --- 3. Extended post-impact stillness, orientation drift, & gait resumption (+5..+8 s / +5..+10 s)
    if loc + 500 <= n:
        s510 = am[loc + 250 : loc + 500]
        f["still_std_5_10s"] = float(s510.std())
        f["moving_frac_5_10s"] = float((np.abs(s510 - 1.0) > 0.1).mean())
        f["post_step_acf_5_10s"] = max_norm_acf(s510, min_lag=18, max_lag=38)
        f["post_gait_goertzel_5_10s"] = goertzel_gait_power(s510)
        f["gyro_after_5_10s_dps"] = float(gm[loc + 250 : loc + 500].mean()) if gm is not None else np.nan
    else:
        f["still_std_5_10s"] = np.nan
        f["moving_frac_5_10s"] = np.nan
        f["post_step_acf_5_10s"] = np.nan
        f["post_gait_goertzel_5_10s"] = np.nan
        f["gyro_after_5_10s_dps"] = np.nan

    if loc + 400 <= n:
        s38 = am[loc + 150 : loc + 400]
        f["post_step_acf_3_8s"] = max_norm_acf(s38, min_lag=18, max_lag=38)
        f["post_gait_goertzel_3_8s"] = goertzel_gait_power(s38)
        g_e = ac[loc + 75 : loc + 150].sum(0)
        g_l = ac[loc + 250 : loc + 400].sum(0)
        f["post_orient_drift_3_8s_deg"] = nsd.gc._angle(g_e, g_l)
    else:
        f["post_step_acf_3_8s"] = np.nan
        f["post_gait_goertzel_3_8s"] = np.nan
        f["post_orient_drift_3_8s_deg"] = np.nan

    # --- 4. Exact Rodrigues + Adaptive Mahony gravity tracking & rotational chaos (6-DoF)
    if gy is not None and loc - 100 >= 0 and loc - 2 <= n:
        ref = ac[loc - 100 : loc - 50]
        up0 = ref.mean(0)
        if np.linalg.norm(up0) > 0.5:
            up0 = up0 / np.linalg.norm(up0)
            seg_a = ac[loc - 50 : loc - 2]
            seg_g = gy[loc - 50 : loc - 2]
            ups_rod = track_up_rodrigues(up0, seg_g, gyro_sign)
            f["v_down_rod"], f["drop_rod_m"] = nsd.pf._vertical(seg_a, ups_rod)

            # Vertical vs horizontal dynamic accel energy during descent+impact [-0.6..+0.2 s]
            if loc + 10 <= n:
                ups_di = track_up_rodrigues(up0, gy[loc - 50 : loc + 10], gyro_sign)
                a_di = ac[loc - 30 : loc + 10]
                u_di = ups_di[20:60]
                a_par = np.sum(a_di * u_di, axis=1)
                e_vert = float(np.mean((a_par - 1.0) ** 2))
                a_perp = a_di - a_par[:, None] * u_di
                e_horiz = float(np.mean(np.sum(a_perp ** 2, axis=1)))
                f["vert_horiz_energy_ratio"] = e_vert / max(e_horiz, 0.05)
            else:
                f["vert_horiz_energy_ratio"] = np.nan
        else:
            f["v_down_rod"] = np.nan
            f["drop_rod_m"] = np.nan
            f["vert_horiz_energy_ratio"] = np.nan
    else:
        f["v_down_rod"] = np.nan
        f["drop_rod_m"] = np.nan
        f["vert_horiz_energy_ratio"] = np.nan

    # Adaptive Mahony AHRS over [-2.5 s .. +2.5 s]
    if gy is not None and loc - 125 >= 0 and loc + 125 <= n:
        ups_m = track_up_mahony(ac[loc - 125 : loc + 125], gy[loc - 125 : loc + 125], gyro_sign)
        # Descent slice corresponds to indices [75:123] (i.e. -1.0..-0.04 s)
        f["v_down_mahony"], f["drop_mahony_m"] = nsd.pf._vertical(ac[loc - 50 : loc - 2], ups_m[75:123])
        # Gravity-frame turn between -1.5 s (idx 50) and +2.0 s (idx 225)
        f["mahony_turn_deg"] = nsd.gc._angle(ups_m[50], ups_m[225])
    else:
        f["v_down_mahony"] = np.nan
        f["drop_mahony_m"] = np.nan
        f["mahony_turn_deg"] = np.nan

    # Rotational chaos & gyro ratios
    if gm is not None and loc - 40 >= 0 and loc + 15 <= n:
        f["rot_impulse_deg"] = float(gm[loc - 40 : loc + 15].sum() / FS)
    else:
        f["rot_impulse_deg"] = np.nan

    if np.isfinite(f.get("gyro_rms_impact_dps", np.nan)) and np.isfinite(f.get("gyro_after_dps", np.nan)):
        f["gyro_imp_to_post_ratio"] = float(f["gyro_rms_impact_dps"] / (f["gyro_after_dps"] + 5.0))
    else:
        f["gyro_imp_to_post_ratio"] = np.nan

    if np.isfinite(f.get("impact_dv", np.nan)) and np.isfinite(f.get("gyro_rms_impact_dps", np.nan)):
        f["impact_to_gyro_ratio"] = float(f["impact_dv"] / (f["gyro_rms_impact_dps"] / 100.0 + 0.5))
    else:
        f["impact_to_gyro_ratio"] = np.nan

    return f


# --------------------------------------------------------------------------- Feature Groups (Cleanly Named)
ACCEL_ONLY_3S_COLS = [
    "still_std_g",
    "moving_frac",
    "impact_dv",
    "turn",
    "score",
    "bursts_before_3s",
    "bursts_after_3s",
    "bursts_18g_pre5s",
    "bursts_18g_post3s",
    "acf_max_prepost",
    "peak_dominance_3s",
    "eff_impact_dur_s",
    "impact_width_2g_ms",
    "rebound_ratio",
]

ACCEL_ONLY_5S_COLS = [
    "still_std_g",
    "moving_frac",
    "still_std_15_5s",
    "moving_frac_15_5s",
    "impact_dv",
    "turn",
    "score",
    "bursts_before_3s",
    "bursts_after_3s",
    "bursts_18g_pre5s",
    "bursts_18g_post5s",
    "acf_max_prepost",
    "peak_dominance_3s",
    "eff_impact_dur_s",
    "impact_width_2g_ms",
    "rebound_ratio",
]

FULL_6DOF_5S_COLS = ACCEL_ONLY_5S_COLS + [
    "v_down_rod",
    "drop_rod_m",
    "vert_horiz_energy_ratio",
    "gyro_after_dps",
    "gyro_after_15_5s_dps",
    "gyro_path_post3s_deg",
    "rot_impulse_deg",
    "gyro_imp_to_post_ratio",
]

FULL_6DOF_UNCLIP_5S_COLS = FULL_6DOF_5S_COLS + [
    "eff_impact_dur_unclip_s",
    "impact_width_half_unclip_ms",
]

# Tier-2 multi-horizon feature sets (+8 s and +10 s; 100% causal, accel-only sets are 100% Capture-24 native)
T2_ACC_8S_COLS = ACCEL_ONLY_5S_COLS + [
    "still_std_3_8s",
    "moving_frac_3_8s",
    "post_orient_drift_3_8s_deg",
    "post_step_acf_3_8s",
    "post_gait_goertzel_3_8s",
]

T2_ACC_10S_COLS = T2_ACC_8S_COLS + [
    "still_std_3_10s",
    "moving_frac_3_10s",
    "post_step_acf_5_10s",
    "post_gait_goertzel_5_10s",
]

T2_6DOF_8S_COLS = T2_ACC_8S_COLS + [
    "v_down_rod",
    "drop_rod_m",
    "vert_horiz_energy_ratio",
    "gyro_after_dps",
    "gyro_after_15_5s_dps",
    "gyro_after_3_8s_dps",
    "gyro_path_post3s_deg",
    "rot_impulse_deg",
    "gyro_imp_to_post_ratio",
]

T2_6DOF_10S_COLS = T2_ACC_10S_COLS + [
    "v_down_rod",
    "drop_rod_m",
    "vert_horiz_energy_ratio",
    "gyro_after_dps",
    "gyro_after_15_5s_dps",
    "gyro_after_3_8s_dps",
    "gyro_after_5_10s_dps",
    "gyro_path_post3s_deg",
    "rot_impulse_deg",
    "gyro_imp_to_post_ratio",
]

T2_6DOF_UNCLIP_8S_COLS = T2_6DOF_8S_COLS + [
    "eff_impact_dur_unclip_s",
    "impact_width_half_unclip_ms",
]

# Monotonic constraints dictionary (strictly enforcing BME safety rule #13:
# impact_dv = +1, eff_impact_dur = +1, stillness = -1, bursts/acf = -1, drop/v_down = +1, NEVER -1 on peak_g!)
MONO_MAP: Dict[str, int] = {
    "still_std_g": -1,
    "moving_frac": -1,
    "still_std_15_5s": -1,
    "moving_frac_15_5s": -1,
    "still_std_3_6s": -1,
    "moving_frac_3_6s": -1,
    "still_std_3_8s": -1,
    "moving_frac_3_8s": -1,
    "still_std_3_10s": -1,
    "moving_frac_3_10s": -1,
    "impact_dv": +1,
    "v_down_gyro": +1,
    "drop_gyro_m": +1,
    "v_down_rod": +1,
    "drop_rod_m": +1,
    "v_down_mahony": +1,
    "drop_mahony_m": +1,
    "vert_horiz_energy_ratio": +1,
    "gyro_after_dps": -1,
    "gyro_after_15_5s_dps": -1,
    "gyro_after_3_8s_dps": -1,
    "gyro_after_5_10s_dps": -1,
    "gyro_path_post3s_deg": -1,
    "gyro_imp_to_post_ratio": +1,
    "rot_impulse_deg": 0,
    "turn": 0,
    "turn_3_6s": 0,
    "mahony_turn_deg": 0,
    "score": +1,
    "bursts_before_3s": -1,
    "bursts_after_3s": -1,
    "bursts_total_3s": -1,
    "bursts_18g_pre5s": -1,
    "bursts_18g_post3s": -1,
    "bursts_18g_post5s": -1,
    "bursts_25g_post5s": -1,
    "acf_max_prepost": -1,
    "peak_dominance_3s": +1,
    "eff_impact_dur_s": +1,
    "eff_impact_dur_unclip_s": +1,
    "impact_width_2g_ms": +1,
    "impact_width_half_ms": +1,
    "impact_width_half_unclip_ms": +1,
    "rebound_ratio": 0,
    "post_orient_drift_deg": -1,
    "post_orient_drift_3_8s_deg": -1,
    "post_step_acf_3_8s": -1,
    "post_step_acf_5_10s": -1,
    "post_gait_goertzel_3_8s": -1,
    "post_gait_goertzel_5_10s": -1,
}


def mono_tuple(cols: Sequence[str]) -> Tuple[int, ...]:
    return tuple(MONO_MAP.get(c, 0) for c in cols)


# --------------------------------------------------------------------------- Fast Capture-24 Full-151-Person Cache
C24_EXTRA_COLS = [
    "bursts_before_3s",
    "bursts_after_3s",
    "bursts_total_3s",
    "bursts_18g_pre5s",
    "bursts_25g_pre5s",
    "bursts_18g_post3s",
    "bursts_18g_post5s",
    "bursts_25g_post5s",
    "bursts_18g_total_5s",
    "acf_max_prepost",
    "peak_dominance_3s",
    "pre_active_frac_5s",
    "peak_g_clip",
    "eff_impact_dur_s",
    "impact_width_2g_ms",
    "impact_width_half_ms",
    "crest_factor_clip",
    "peak_to_dv_clip",
    "impact_jerk_max_clip",
    "rebound_ratio",
    "still_std_15_5s",
    "moving_frac_15_5s",
    "still_std_3_6s",
    "moving_frac_3_6s",
    "still_std_3_8s",
    "moving_frac_3_8s",
    "still_std_15_8s",
    "moving_frac_15_8s",
    "still_std_3_10s",
    "moving_frac_3_10s",
    "still_std_5_10s",
    "moving_frac_5_10s",
    "post_orient_drift_deg",
    "post_orient_drift_3_8s_deg",
    "turn_3_6s",
    "post_step_acf_3_8s",
    "post_step_acf_5_10s",
    "post_gait_goertzel_3_8s",
    "post_gait_goertzel_5_10s",
    "hour_of_day",
    "is_night",
]


def _extract_c24_one_impact(acc: np.ndarray, am: np.ndarray, imp: int, hour: int) -> List[float]:
    """Fast vectorized accel-only feature extractor for a single Capture-24 impact spike."""
    n = len(am)
    b_pre3 = float(nsd.count_bursts(am, imp - 150, imp - 10, thr=2.5, min_gap=10))
    b_post3 = float(nsd.count_bursts(am, imp + 15, imp + 150, thr=2.5, min_gap=10)) if imp + 150 <= n else np.nan
    b_tot3 = b_pre3 + b_post3 if np.isfinite(b_post3) else np.nan
    b18_pre5 = float(nsd.count_bursts(am, imp - 250, imp - 10, thr=1.8, min_gap=10))
    b25_pre5 = float(nsd.count_bursts(am, imp - 250, imp - 10, thr=2.5, min_gap=10))
    b18_post3 = float(nsd.count_bursts(am, imp + 15, imp + 150, thr=1.8, min_gap=10)) if imp + 150 <= n else np.nan
    b18_post5 = float(nsd.count_bursts(am, imp + 15, imp + 250, thr=1.8, min_gap=10)) if imp + 250 <= n else np.nan
    b25_post5 = float(nsd.count_bursts(am, imp + 15, imp + 250, thr=2.5, min_gap=10)) if imp + 250 <= n else np.nan
    b18_tot5 = b18_pre5 + b18_post5 if np.isfinite(b18_post5) else np.nan

    if imp - 150 >= 0 and imp + 150 <= n:
        w3 = am[imp - 150 : imp + 150]
        e_core = float(np.sum((am[imp - 10 : imp + 15] - 1.0) ** 2))
        e_win3 = float(np.sum((w3 - 1.0) ** 2))
        pk_dom = e_core / max(e_win3, 1e-6)
        acf_pp = max_norm_acf(w3, 8, 60)
    else:
        pk_dom = np.nan
        acf_pp = np.nan

    pre_act = float((np.abs(am[imp - 250 : imp - 50] - 1.0) > 0.15).mean()) if imp - 250 >= 0 else np.nan

    if imp - 5 >= 0 and imp + 10 <= n:
        seg = am[imp - 5 : imp + 10]
        pk_c = float(seg.max())
        rms_c = float(math.sqrt(float(np.mean(seg * seg))))
        dv_c = float(np.clip(seg - 1.0, 0.0, None).sum() * G / FS)
        eff_dur = dv_c / (G * max(pk_c - 1.0, 0.1))
        w2g = nsd._contiguous_width_ms(am, imp, 2.0)
        whalf = nsd._contiguous_width_ms(am, imp, 1.0 + 0.5 * (pk_c - 1.0))
        crest = pk_c / max(rms_c, 1e-6)
        p2dv = (pk_c - 1.0) / max(dv_c, 1e-4)
        jmax = float(np.abs(np.diff(seg)).max() * FS)
    else:
        pk_c = eff_dur = w2g = whalf = crest = p2dv = jmax = np.nan

    if imp - 4 >= 0 and imp + 23 <= n:
        ic = float(np.clip(am[imp - 4 : imp + 6] - 1.0, 0.0, None).sum())
        ir = float(np.clip(am[imp + 6 : imp + 23] - 1.0, 0.0, None).sum())
        reb = ir / max(ic, 0.1)
    else:
        reb = np.nan

    def _st(lo_off: int, hi_off: int) -> Tuple[float, float]:
        if imp + hi_off <= n:
            p = am[imp + lo_off : imp + hi_off]
            return float(p.std()), float((np.abs(p - 1.0) > 0.1).mean())
        return np.nan, np.nan

    s15_5, m15_5 = _st(75, 250)
    s3_6, m3_6 = _st(150, 300)
    s3_8, m3_8 = _st(150, 400)
    s15_8, m15_8 = _st(75, 400)
    s3_10, m3_10 = _st(150, 500)
    s5_10, m5_10 = _st(250, 500)

    if imp + 300 <= n:
        g_e = acc[imp + 50 : imp + 125].sum(0)
        g_l = acc[imp + 150 : imp + 300].sum(0)
        odr = nsd.gc._angle(g_e, g_l)
        a0, a1 = max(imp - 75, 0), imp - 25
        t36 = nsd.gc._angle(acc[a0:a1].sum(0), g_l) if a1 - a0 >= 10 else -1.0
    else:
        odr = np.nan
        t36 = np.nan

    if imp + 400 <= n:
        s38 = am[imp + 150 : imp + 400]
        acf38 = max_norm_acf(s38, 18, 38)
        g38 = goertzel_gait_power(s38)
        odr38 = nsd.gc._angle(acc[imp + 75 : imp + 150].sum(0), acc[imp + 250 : imp + 400].sum(0))
    else:
        acf38 = g38 = odr38 = np.nan

    if imp + 500 <= n:
        s510 = am[imp + 250 : imp + 500]
        acf510 = max_norm_acf(s510, 18, 38)
        g510 = goertzel_gait_power(s510)
    else:
        acf510 = g510 = np.nan

    is_night = 1.0 if (hour >= 23 or hour < 6) else 0.0
    return [
        b_pre3, b_post3, b_tot3, b18_pre5, b25_pre5, b18_post3, b18_post5, b25_post5, b18_tot5,
        acf_pp, pk_dom, pre_act,
        pk_c, eff_dur, w2g, whalf, crest, p2dv, jmax, reb,
        s15_5, m15_5, s3_6, m3_6, s3_8, m3_8, s15_8, m15_8, s3_10, m3_10, s5_10, m5_10,
        odr, odr38, t36, acf38, acf510, g38, g510, float(hour), is_night,
    ]


def build_or_load_c24_rich(
    cache_path: Path = C24_RICH_CACHE,
    verbose: bool = True,
) -> Tuple[pd.DataFrame, Dict[str, float], Dict[str, int], Dict[str, float]]:
    """Build or load rich accel-only causal features for ALL 116,989 unique Capture-24 impacts (151 people, 2,509.7 h).

    Returns:
        (T_rich, hours_dict, fold_map, night_hours_dict)
        where `T_rich` has all columns of `c24_triggered.pkl` PLUS `C24_EXTRA_COLS`.
    """
    T, hours, fold_map = nsd.load_c24_triggered()
    if Path(cache_path).exists():
        uniq_df, night_hours = pd.read_pickle(cache_path)
        T_rich = T.merge(uniq_df, on=["stretch", "impact"], how="left", validate="many_to_one")
        return T_rich, hours, fold_map, night_hours

    t0 = time.time()
    # Map stretch_id -> unique impact indices needed
    uniq = T[["stretch", "impact"]].drop_duplicates().sort_values(["stretch", "impact"])
    by_stretch = uniq.groupby("stretch")["impact"].apply(np.asarray).to_dict()

    persons = nsd.c24_people()
    sid = 0
    rows_key: List[Tuple[int, int]] = []
    rows_val: List[List[float]] = []
    night_hours: Dict[str, float] = {}

    for p_idx, pid in enumerate(persons):
        z = np.load(nsd.C24_PROCESSED_DIR / f"{pid}.npz")
        X, start = z["X"], z["start"]
        # Exact wall-clock hour per 30 s window for night-time (23:00-06:00) audit
        hrs_arr = pd.to_datetime(start, unit="ns").hour.to_numpy()
        night_hours[pid] = float(((hrs_arr >= 23) | (hrs_arr < 6)).sum() * 30.0 / 3600.0)

        cut = np.flatnonzero(np.diff(start) != 30_000_000_000) + 1
        starts_s = np.r_[0, cut]
        ends_s = np.r_[cut, len(X)]
        for a, b in zip(starts_s, ends_s):
            if sid in by_stretch:
                acc = np.clip(X[a:b].reshape(-1, 3).astype(np.float32), -nsd.CLIP_G, nsd.CLIP_G)
                am = np.linalg.norm(acc, axis=1)
                st_hrs = hrs_arr[a:b]
                for imp in by_stretch[sid]:
                    imp_i = int(imp)
                    w_idx = min(imp_i // 1500, len(st_hrs) - 1)
                    rows_key.append((sid, imp_i))
                    rows_val.append(_extract_c24_one_impact(acc, am, imp_i, int(st_hrs[w_idx])))
            sid += 1

        if verbose and (p_idx + 1) % 30 == 0:
            print(f"  Capture-24 rich scan: {p_idx + 1}/{len(persons)} people ({time.time() - t0:.1f}s)")

    keys_arr = np.asarray(rows_key, dtype=np.int64)
    vals_arr = np.asarray(rows_val, dtype=np.float32)
    uniq_df = pd.DataFrame(vals_arr, columns=C24_EXTRA_COLS)
    uniq_df.insert(0, "impact", keys_arr[:, 1])
    uniq_df.insert(0, "stretch", keys_arr[:, 0])

    Path(cache_path).parent.mkdir(parents=True, exist_ok=True)
    pd.to_pickle((uniq_df, night_hours), cache_path)
    if verbose:
        print(f"Saved Capture-24 rich cache ({len(uniq_df):,} unique spikes, {sum(night_hours.values()):.1f} night h) in {time.time() - t0:.1f}s")

    T_rich = T.merge(uniq_df, on=["stretch", "impact"], how="left", validate="many_to_one")
    return T_rich, hours, fold_map, night_hours


# --------------------------------------------------------------------------- Two-Tier Causal Confirmation FSM
@dataclass
class TwoTierConfig:
    """Parameters for the causal Two-Tier Confirmation State Machine."""

    t1_s: float = 5.0
    t2_s: float = 8.0
    thr_reject: float = 0.08          # below this at T1 -> immediate silent reject
    thr_high: float = 0.70            # >= this AND still at T1 -> immediate Tier-1 alert
    t1_still_std_max: float = 0.065   # stillness std gate at T1 (1.5-5 s) for Tier-1 immediate alert
    t1_moving_max: float = 0.15       # moving_frac gate at T1 (1.5-5 s) for Tier-1 immediate alert
    t1_gyro_max: float = 35.0         # gyro_after_15_5s_dps gate (ignored cleanly if NaN)
    t1_bursts_post_max: float = 0.5   # no post-impact >2.5 g bursts for Tier-1 immediate alert
    t2_still_std_max: float = 0.055   # sustained stillness std gate at T2 (3-8 s or 3-10 s)
    t2_moving_max: float = 0.15       # sustained moving_frac gate at T2 (3-8 s or 3-10 s)
    t2_gait_acf_max: float = 0.45     # gait periodicity auto-cancel at T2
    t2_orient_drift_max: float = 35.0 # orientation drift auto-cancel at T2 (deg)
    t2_gyro_max: float = 35.0         # gyro stillness at T2 (ignored cleanly if NaN)
    recover_log_thr: float = 0.80     # Stage-2 score threshold for silent recovered_fall dashboard log
    recover_dv_min: float = 2.4       # min impact_dv (m/s) for silent recovered_fall log
    recover_bursts_max: float = 1.0   # max bursts_before_3s for silent recovered_fall log
    recover_moving_min: float = 0.15  # min post-impact moving_frac confirming active recovery


def apply_two_tier_fsm(
    df: pd.DataFrame,
    scores: np.ndarray,
    cfg: TwoTierConfig,
    scores_t2: Optional[np.ndarray] = None,
    thr_t2: Optional[float] = None,
) -> Dict[str, np.ndarray]:
    """Apply the causal Two-Tier Confirmation State Machine to candidate rows.

    Supports both single-score mode (`scores_t2 is None`) and learned two-stage mode
    (`scores` evaluated at T1=+5 s, `scores_t2` evaluated at T2=+8 s/+10 s with threshold `thr_t2`).
    Works identically on 6-DoF watch/public datasets AND accel-only Capture-24 (when gyro is NaN,
    the gyro check defaults to neutral True so missing gyro NEVER causes a fake false-alarm reduction!).
    """
    n = len(df)
    sc = np.asarray(scores, dtype=np.float64)
    sc2 = np.asarray(scores_t2, dtype=np.float64) if scores_t2 is not None else sc
    t2_thr = float(thr_t2) if thr_t2 is not None else float(cfg.thr_reject)

    # T1 stillness window: +1.5..+5.0 s if t1_s >= 4.5 else +1.5..+3.0 s
    if cfg.t1_s >= 4.5:
        s1 = df["still_std_15_5s"].to_numpy(dtype=np.float64)
        m1 = df["moving_frac_15_5s"].to_numpy(dtype=np.float64)
        g1 = df["gyro_after_15_5s_dps"].to_numpy(dtype=np.float64) if "gyro_after_15_5s_dps" in df else np.full(n, np.nan)
        b_post = df["bursts_25g_post5s"].to_numpy(dtype=np.float64) if "bursts_25g_post5s" in df else df["bursts_after_3s"].to_numpy(dtype=np.float64)
    else:
        s1 = df["still_std_g"].to_numpy(dtype=np.float64)
        m1 = df["moving_frac"].to_numpy(dtype=np.float64)
        g1 = df["gyro_after_dps"].to_numpy(dtype=np.float64) if "gyro_after_dps" in df else np.full(n, np.nan)
        b_post = df["bursts_after_3s"].to_numpy(dtype=np.float64)

    # Fall back to 1.5-3.0 s if recording ended before T1 (short lab clips)
    s1_fb = df["still_std_g"].to_numpy(dtype=np.float64)
    m1_fb = df["moving_frac"].to_numpy(dtype=np.float64)
    s1 = np.where(np.isfinite(s1), s1, s1_fb)
    m1 = np.where(np.isfinite(m1), m1, m1_fb)
    b_post = np.where(np.isfinite(b_post), b_post, 0.0)

    # Gyro check is strictly neutral (True) when NaN -> ZERO NaN-shortcut leakage on Capture-24!
    g1_ok = np.where(np.isfinite(g1), g1 <= cfg.t1_gyro_max, True)
    still_t1 = (s1 <= cfg.t1_still_std_max) & (m1 <= cfg.t1_moving_max) & g1_ok & (b_post <= cfg.t1_bursts_post_max)

    tier1_alarm = (sc >= cfg.thr_high) & still_t1

    # Borderline / moving-at-T1 candidates enter Tier-2 silent observation until T2
    in_tier2 = (~tier1_alarm) & (sc >= cfg.thr_reject)

    # T2 sustained stillness / recovery check (+3..+8 s or +3..+10 s)
    if cfg.t2_s >= 9.5:
        s2 = df["still_std_3_10s"].to_numpy(dtype=np.float64)
        m2 = df["moving_frac_3_10s"].to_numpy(dtype=np.float64)
        acf2 = df["post_step_acf_5_10s"].to_numpy(dtype=np.float64) if "post_step_acf_5_10s" in df else np.full(n, np.nan)
        g2 = df["gyro_after_5_10s_dps"].to_numpy(dtype=np.float64) if "gyro_after_5_10s_dps" in df else np.full(n, np.nan)
    else:
        s2 = df["still_std_3_8s"].to_numpy(dtype=np.float64)
        m2 = df["moving_frac_3_8s"].to_numpy(dtype=np.float64)
        acf2 = df["post_step_acf_3_8s"].to_numpy(dtype=np.float64) if "post_step_acf_3_8s" in df else np.full(n, np.nan)
        g2 = df["gyro_after_3_8s_dps"].to_numpy(dtype=np.float64) if "gyro_after_3_8s_dps" in df else np.full(n, np.nan)

    odr2 = (
        df["post_orient_drift_3_8s_deg"].to_numpy(dtype=np.float64)
        if "post_orient_drift_3_8s_deg" in df
        else np.full(n, np.nan)
    )

    # If a short public lab clip ends before T2, fall back conservatively to T1 stillness
    s2_eff = np.where(np.isfinite(s2), s2, s1)
    m2_eff = np.where(np.isfinite(m2), m2, m1)
    acf2_ok = np.where(np.isfinite(acf2), acf2 <= cfg.t2_gait_acf_max, True)
    odr2_ok = np.where(np.isfinite(odr2), odr2 <= cfg.t2_orient_drift_max, True)
    g2_ok = np.where(np.isfinite(g2), g2 <= cfg.t2_gyro_max, True)

    still_t2 = (s2_eff <= cfg.t2_still_std_max) & (m2_eff <= cfg.t2_moving_max) & acf2_ok & odr2_ok & g2_ok
    tier2_alarm = in_tier2 & still_t2 & (sc2 >= t2_thr)
    alarm = tier1_alarm | tier2_alarm

    # Silent Caregiver Dashboard `recovered_fall` log (Defect #3 fix):
    # Fires ONLY when NOT an emergency alarm, impact itself was strongly fall-like (high Stage-2 score,
    # high impulse, isolated pre-impact — no pre-impact burst train), AND the wearer showed genuine
    # post-impact recovery movement (so missed stay-down falls are NOT mislogged as recovered!).
    s2_score = df["score"].to_numpy(dtype=np.float64) if "score" in df else np.zeros(n)
    imp_dv = df["impact_dv"].to_numpy(dtype=np.float64) if "impact_dv" in df else np.zeros(n)
    b_pre = df["bursts_before_3s"].to_numpy(dtype=np.float64) if "bursts_before_3s" in df else np.zeros(n)
    b18_pre = df["bursts_18g_pre5s"].to_numpy(dtype=np.float64) if "bursts_18g_pre5s" in df else np.zeros(n)
    b_pre = np.where(np.isfinite(b_pre), b_pre, 0.0)
    b18_pre = np.where(np.isfinite(b18_pre), b18_pre, 0.0)
    active_recovery = (m1 >= cfg.recover_moving_min) | (m2_eff >= cfg.recover_moving_min)
    recovered_log = (
        (~alarm)
        & (s2_score >= cfg.recover_log_thr)
        & (imp_dv >= cfg.recover_dv_min)
        & (b_pre <= cfg.recover_bursts_max)
        & (b18_pre <= 2.0)
        & active_recovery
    )
    delay_s = np.where(tier1_alarm, cfg.t1_s, np.where(tier2_alarm, cfg.t2_s, np.nan))

    return {
        "alarm": alarm,
        "tier1_alarm": tier1_alarm,
        "tier2_alarm": tier2_alarm,
        "recovered_log": recovered_log,
        "delay_s": delay_s,
    }


# --------------------------------------------------------------------------- GPU Model Builders & Pruning
def fit_xgb_gpu(
    X: np.ndarray,
    y: np.ndarray,
    seed: int = 42,
    n_estimators: int = 100,
    max_depth: int = 3,
    learning_rate: float = 0.08,
    subsample: float = 0.8,
    colsample_bytree: float = 0.85,
    min_child_weight: float = 3.0,
    reg_lambda: float = 2.0,
    sample_weight: Optional[np.ndarray] = None,
    monotone: Optional[Tuple[int, ...]] = None,
    grow_policy: str = "depthwise",
    max_leaves: int = 0,
    objective: str = "binary:logistic",
    num_class: Optional[int] = None,
    scale_pos_weight: Optional[float] = None,
) -> xgb.XGBClassifier:
    """Train XGBoost strictly on RTX 3060 CUDA GPU."""
    params = dict(
        n_estimators=n_estimators,
        max_depth=max_depth,
        learning_rate=learning_rate,
        subsample=subsample,
        colsample_bytree=colsample_bytree,
        min_child_weight=min_child_weight,
        reg_lambda=reg_lambda,
        tree_method="hist",
        device="cuda",
        grow_policy=grow_policy,
        random_state=seed,
    )
    if max_leaves > 0:
        params["max_leaves"] = max_leaves
    if monotone is not None:
        params["monotone_constraints"] = monotone
    if objective == "multi:softprob":
        params["objective"] = "multi:softprob"
        params["eval_metric"] = "mlogloss"
        if num_class is not None:
            params["num_class"] = num_class
        clf = xgb.XGBClassifier(**params)
        return clf.fit(X, y, sample_weight=sample_weight)
    else:
        params["eval_metric"] = "logloss"
        spw = float(scale_pos_weight) if scale_pos_weight is not None else float((y == 0).sum()) / max(float((y == 1).sum()), 1.0)
        clf = xgb.XGBClassifier(**params, scale_pos_weight=spw)
        return clf.fit(X, y, sample_weight=sample_weight)


def apply_gyro_dropout(X: np.ndarray, gyro_col_indices: Sequence[int], drop_prob: float, seed: int) -> np.ndarray:
    """Randomly mask gyro columns to NaN with probability `drop_prob` (anti-NaN-shortcut regularization)."""
    if drop_prob <= 0.0 or len(gyro_col_indices) == 0:
        return X
    rng = np.random.default_rng(seed)
    X_out = X.copy()
    mask = rng.random(len(X_out)) < drop_prob
    for c in gyro_col_indices:
        X_out[mask, c] = np.nan
    return X_out


# --------------------------------------------------------------------------- ESP32-S3-Touch-AMOLED-2.06 Resource Estimator
def count_xgb_nodes(model: xgb.XGBClassifier) -> Tuple[int, int, float]:
    """Return `(n_trees, n_nodes, max_depth)` from an XGBoost booster (exact worst-case tree depth)."""
    df = model.get_booster().trees_to_dataframe()
    n_trees = int(df["Tree"].nunique())
    n_nodes = int(len(df))
    # Compute exact max depth across all trees by walking parent->child edges
    yes_map = dict(zip(df["ID"], df["Yes"]))
    no_map = dict(zip(df["ID"], df["No"]))
    is_leaf = dict(zip(df["ID"], df["Feature"] == "Leaf"))
    max_d = 0
    for t in range(n_trees):
        stack = [(f"{t}-0", 0)]
        while stack:
            nid, d = stack.pop()
            if d > max_d:
                max_d = d
            if not is_leaf.get(nid, True):
                y_id, n_id = yes_map.get(nid), no_map.get(nid)
                if isinstance(y_id, str):
                    stack.append((y_id, d + 1))
                if isinstance(n_id, str):
                    stack.append((n_id, d + 1))
    return n_trees, n_nodes, float(max_d)


def estimate_esp32_gbdt(
    s2_trees: int,
    s2_nodes: int,
    cf_trees: int,
    cf_nodes: int,
    ring_horizon_s: float = 10.0,
    extra_feat_ms: float = 0.25,
    packed_9b: bool = True,
    s2_max_depth: float = 4.0,
    cf_max_depth: float = 3.0,
) -> Dict[str, float]:
    """Exact ESP32-S3-Touch-AMOLED-2.06 resource estimate following `bme_hardware_spec.md` (#13).

    Formulas:
      - Current `fall_v2.h` flat table: 11 B/node + 2 B/tree
      - Compact packed format (`default_left` bit in `feat`, drop `miss[]`): 9 B/node + 2 B/tree
      - Ring buffer (`VEC_RING`, in-place reading eliminates current 5.9 KiB duplicate A/Gy scratch):
          * <= 5.12 s (baseline +3 s): `VEC_RING=256` (7 ch float32 = 7.0 KiB SRAM, 0 KiB PSRAM)
          * Two-Tier (+5/+8 s or +5/+10 s) with T1 feature caching (~96 B scalar cache at +5 s):
            live ring never needs > 10.0 s simultaneously ([-5..+5 s] at T1 = 500 <= 512 samp;
            [0..+10 s] at T2 = 500 <= 512 samp) -> `VEC_RING=512` (7 ch float32 = 14.0 KiB SRAM,
            +1.1 KiB net vs current 12.9 KiB, 0 KiB PSRAM!).
          * > 10.24 s live uncached ring: `VEC_RING=1024` float32 in OPI PSRAM (0 KiB extra SRAM, 28 KiB PSRAM).
      - Core 1 latency @ 240 MHz: ~40 ns per worst-case tree node comparison (`trees * (max_depth + 1)`),
        plus causal feature extraction compute ms.
    """
    b_per_node = 9 if packed_9b else 11
    s2_bytes = s2_nodes * b_per_node + s2_trees * 2
    cf_bytes = cf_nodes * b_per_node + cf_trees * 2
    code_overhead_bytes = 3500  # ~3.5 KB compiled C physics + FSM logic
    total_flash_kb = (s2_bytes + cf_bytes + code_overhead_bytes) / 1024.0
    flash_11b_kb = (s2_nodes * 11 + s2_trees * 2 + cf_nodes * 11 + cf_trees * 2 + code_overhead_bytes) / 1024.0

    # Ring buffer sizing (strictly no SRAM+PSRAM double counting!)
    if ring_horizon_s <= 5.12:
        ring_sram_kb = 7.0
        psram_kb = 0.0
    elif ring_horizon_s <= 10.24:
        # VEC_RING=512 (10.24 s) + 0.1 KiB T1 feature cache = 14.1 KiB SRAM (net +1.2 KiB vs current 12.9 KiB)
        ring_sram_kb = 14.1
        psram_kb = 0.0
    else:
        # Uncached >10.24 s ring placed exclusively in OPI PSRAM (0 extra internal SRAM!)
        ring_sram_kb = 0.0
        psram_kb = 28.0

    # Worst-case Core 1 tick latency using exact max_depth (handles lossguide trees up to depth 7-9!)
    s2_infer_ms = (s2_trees * (s2_max_depth + 1.0) * 40e-6) + 0.08
    cf_infer_ms = (cf_trees * (cf_max_depth + 1.0) * 40e-6) + extra_feat_ms
    worst_tick_ms = max(s2_infer_ms, cf_infer_ms)

    return {
        "total_nodes": int(s2_nodes + cf_nodes),
        "total_trees": int(s2_trees + cf_trees),
        "s2_max_depth": int(s2_max_depth),
        "cf_max_depth": int(cf_max_depth),
        "flash_kb_9b": round(total_flash_kb, 1),
        "flash_kb_11b": round(flash_11b_kb, 1),
        "sram_ring_kb": round(ring_sram_kb, 1),
        "net_extra_sram_kb": round(max(0.0, ring_sram_kb - 12.9), 1),
        "psram_kb": round(psram_kb, 1),
        "s2_tick_ms": round(s2_infer_ms, 2),
        "cf_tick_ms": round(cf_infer_ms, 2),
        "worst_tick_ms": round(worst_tick_ms, 2),
        "fits_esp32": bool(total_flash_kb <= 180.0 and max(0.0, ring_sram_kb - 12.9) <= 20.0 and worst_tick_ms <= 5.0),
    }


# --------------------------------------------------------------------------- Tiny Axis-Free 1D-CNN (PyTorch CUDA)
def build_tiny_cnn(in_channels: int = 1, n_hidden: int = 16):
    """Build a tiny Depthwise-Separable 1D-CNN (~2.5-4.5K params, <=20 kMACs scalar float32 on ESP32-S3).

    Input shape: (B, C, 125) — e.g. 2.5 s around impact at 50 Hz (axis-free |a| or (|a|, |g|)).
    """
    import torch
    import torch.nn as nn

    class TinyDSConv1D(nn.Module):
        def __init__(self, c_in: int, h: int):
            super().__init__()
            # Downsample stride=2 early to keep MACs <= 20k on ESP32-S3!
            self.stem = nn.Sequential(
                nn.Conv1d(c_in, h, kernel_size=7, stride=2, padding=3, bias=False),  # -> (h, 63)
                nn.BatchNorm1d(h),
                nn.ReLU(inplace=True),
            )
            self.dw1 = nn.Sequential(
                nn.Conv1d(h, h, kernel_size=5, stride=2, padding=2, groups=h, bias=False),  # -> (h, 32)
                nn.Conv1d(h, h, kernel_size=1, bias=False),
                nn.BatchNorm1d(h),
                nn.ReLU(inplace=True),
            )
            self.dw2 = nn.Sequential(
                nn.Conv1d(h, h, kernel_size=5, stride=2, padding=2, groups=h, bias=False),  # -> (h, 16)
                nn.Conv1d(h, h * 2, kernel_size=1, bias=False),
                nn.BatchNorm1d(h * 2),
                nn.ReLU(inplace=True),
            )
            self.head = nn.Sequential(
                nn.AdaptiveAvgPool1d(1),
                nn.Flatten(),
                nn.Dropout(0.25),
                nn.Linear(h * 2, 1),
            )

        def forward(self, x):
            x = self.stem(x)
            x = self.dw1(x)
            x = self.dw2(x)
            return self.head(x).squeeze(-1)

    return TinyDSConv1D(in_channels, n_hidden)


def estimate_esp32_cnn(in_channels: int = 1, n_hidden: int = 16, seq_len: int = 125) -> Dict[str, float]:
    """Exact parameter count, MACs, Flash KB, RAM KB, and ESP32-S3 scalar float32 latency for TinyDSConv1D."""
    # Exact folded Conv+BN params and MACs
    l1 = (seq_len + 1) // 2  # 63
    l2 = (l1 + 1) // 2       # 32
    l3 = (l2 + 1) // 2       # 16

    p_stem = in_channels * n_hidden * 7 + n_hidden
    m_stem = l1 * in_channels * n_hidden * 7

    p_dw1 = n_hidden * 5 + n_hidden * n_hidden + n_hidden
    m_dw1 = l2 * n_hidden * 5 + l2 * n_hidden * n_hidden

    p_dw2 = n_hidden * 5 + n_hidden * (2 * n_hidden) + (2 * n_hidden)
    m_dw2 = l3 * n_hidden * 5 + l3 * n_hidden * (2 * n_hidden)

    p_head = (2 * n_hidden) * 1 + 1
    m_head = 2 * n_hidden

    total_params = p_stem + p_dw1 + p_dw2 + p_head
    total_macs = m_stem + m_dw1 + m_dw2 + m_head

    # Pure C (NO TFLite-Micro bloat): weights float32 (4 B/param) + ~4 KB conv loop code
    flash_fp32_kb = (total_params * 4 + 4096) / 1024.0
    flash_int8_kb = (total_params * 1 + 4096) / 1024.0
    # Peak activation buffer: two ping-pong buffers of max(h*l1, 2h*l3) float32
    arena_kb = (2 * max(n_hidden * l1, 2 * n_hidden * l3) * 4) / 1024.0
    # Realistic ESP32-S3 scalar float32 throughput ~5 MMAC/s (bme_hardware_spec.md §1.3)
    latency_ms = total_macs / 5000.0

    return {
        "params": int(total_params),
        "macs": int(total_macs),
        "flash_fp32_kb": round(flash_fp32_kb, 1),
        "flash_int8_kb": round(flash_int8_kb, 1),
        "arena_sram_kb": round(arena_kb, 1),
        "latency_fp32_ms": round(latency_ms, 2),
        "fits_esp32_fp32": bool(flash_fp32_kb <= 180.0 and latency_ms <= 5.0),
    }


def train_tiny_cnn_gpu(
    X_tr: np.ndarray,
    y_tr: np.ndarray,
    X_val: np.ndarray,
    seed: int = 42,
    epochs: int = 25,
    batch_size: int = 128,
    lr: float = 2e-3,
    n_hidden: int = 16,
    sample_weight: Optional[np.ndarray] = None,
) -> Tuple[np.ndarray, object]:
    """Train TinyDSConv1D strictly on RTX 3060 CUDA GPU and return validation probabilities."""
    import torch
    import torch.nn as nn

    assert torch.cuda.is_available(), "PyTorch CUDA GPU required (no CPU training)"
    torch.manual_seed(seed)
    np.random.seed(seed)
    device = torch.device("cuda")

    in_ch = X_tr.shape[1]
    model = build_tiny_cnn(in_channels=in_ch, n_hidden=n_hidden).to(device)

    pos_n = max(float((y_tr == 1).sum()), 1.0)
    neg_n = max(float((y_tr == 0).sum()), 1.0)
    pos_weight = torch.tensor([neg_n / pos_n], dtype=torch.float32, device=device)

    X_t = torch.tensor(X_tr, dtype=torch.float32, device=device)
    y_t = torch.tensor(y_tr, dtype=torch.float32, device=device)
    w_t = (
        torch.tensor(sample_weight, dtype=torch.float32, device=device)
        if sample_weight is not None
        else torch.ones(len(y_tr), dtype=torch.float32, device=device)
    )

    opt = torch.optim.AdamW(model.parameters(), lr=lr, weight_decay=1e-3)
    sched = torch.optim.lr_scheduler.CosineAnnealingLR(opt, T_max=epochs)
    bce = nn.BCEWithLogitsLoss(pos_weight=pos_weight, reduction="none")

    n = len(X_tr)
    model.train()
    for _ in range(epochs):
        perm = torch.randperm(n, device=device)
        for i in range(0, n, batch_size):
            idx = perm[i : i + batch_size]
            opt.zero_grad(set_to_none=True)
            logits = model(X_t[idx])
            loss = (bce(logits, y_t[idx]) * w_t[idx]).mean()
            loss.backward()
            opt.step()
        sched.step()

    model.eval()
    probs = np.empty(len(X_val), dtype=np.float32)
    with torch.no_grad():
        for i in range(0, len(X_val), 512):
            xb = torch.tensor(X_val[i : i + 512], dtype=torch.float32, device=device)
            probs[i : i + 512] = torch.sigmoid(model(xb)).cpu().numpy()
    return probs, model
