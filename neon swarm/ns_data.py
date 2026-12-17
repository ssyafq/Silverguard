"""Neon Swarm shared data loaders, firmware-parity verification, and zero-leakage evaluation helpers.

Scope:
    Reusable across all Neon Swarm notebooks (`01_data_audit_eda.ipynb`,
    `02_feature_engineering_experiments.ipynb`, `03_esp32_candidate_benchmark.ipynb`).
    Read-only access to existing project data under `data/` and `notebooks/`.

Datasets supported:
    1. Own QMI8658 watch recordings (P01-P03, 14 Dec 2026):
       - Excludes `tid` 50 (wrong trial, EXCLUDE note) and `tid` 81 (`qc=bad`, 8 missing samples).
       - Applies watch flash 6-position calibration: `acc_unclipped = (raw - offset_g) * gain`,
         `acc_clipped = clip(acc_unclipped, -4, +4)`, `gyr = raw_gyr - gyro_bias_dps`.
       - Preserves exact `go_pos` / `stop_pos` indices and verifies numerical parity against
         watch firmware `*_events.csv`.
    2. Public merged FallAllD + WEDA-FALL 50 Hz dataset (`merged_50hz.npz`):
       - 38 people, 3,484 recordings, 873 falls, 5 person-grouped folds (fold 0 = test, 1-4 = train).
    3. Capture-24 real-life daily wear cache (`c24_triggered.pkl` + 151 raw `P*.npz` files):
       - 151 people, ~2,510 h of real daily wear, 5 person-grouped folds (seed=7).
"""
from __future__ import annotations

import re
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, Iterator, List, Optional, Sequence, Tuple

import numpy as np
import pandas as pd
from scipy.signal import butter, sosfiltfilt

# --------------------------------------------------------------------------- paths & imports
NEON_DIR = Path(__file__).resolve().parent
REPO_ROOT = NEON_DIR.parent

OWN_DIR = REPO_ROOT / "data" / "raw" / "own_recordings" / "2026-12-14"
MERGED_PATH = REPO_ROOT / "notebooks" / "fall" / "testing for gyro" / "processed" / "merged_50hz.npz"
C24_TRIGGERED_PATH = REPO_ROOT / "notebooks" / "fall" / "fall physics features" / "processed" / "c24_triggered.pkl"
C24_PROCESSED_DIR = REPO_ROOT / "notebooks" / "adl" / "still-moving-DL" / "processed"

for _p in (
    REPO_ROOT / "notebooks" / "fall" / "testing for gyro",
    REPO_ROOT / "notebooks" / "fall" / "fall physics features",
    REPO_ROOT / "notebooks" / "fall" / "fall model",
):
    _s = str(_p)
    if _s not in sys.path:
        sys.path.insert(0, _s)

import capture24 as c24  # noqa: E402
import gyro_common as gc  # noqa: E402
import physics_features as pf  # noqa: E402

# --------------------------------------------------------------------------- constants
FS = 50
G = 9.81
WIN = gc.WIN                # 125 samples (2.5 s)
HOP = gc.HOP                # 62 samples (~50% overlap)
STEP = gc.STEP              # 25 samples (0.5 s watch tick)
FIRST_END = gc.FIRST_END    # 128 samples
LOCKOUT = gc.LOCKOUT        # 250 samples (5.0 s)
TRIGGER_G = gc.TRIGGER_G    # 2.5 g Stage-1 threshold
CLIP_G = 4.0                # ±4 g clipping used in WEDA-FALL & watch V2
MATCH_S = gc.MATCH_S        # ±2.0 s fall-impact matching tolerance

EXCLUDE_TIDS = frozenset({"50", "81"})
OWN_PEOPLE = ("OWN_P01", "OWN_P02", "OWN_P03")
SIGN_PUB = {"FallAllD": -1, "WEDA": 1}
C24_LEVELS = tuple(c24.LEVEL)  # ('sleep', 'sedentary', 'light', 'moderate-vigorous')

# Fall trial taxonomy on own recordings: stay-down critical falls vs fall_get_up recovery
STAY_DOWN_TRIALS = frozenset({
    "fall_forward",
    "fall_backward",
    "fall_side_left",
    "fall_side_right",
    "fall_trip",
    "fall_from_sitting",
    "fall_slow_collapse",
})
GET_UP_TRIALS = frozenset({"fall_get_up"})

BASE_S2_COLS = list(gc.ACCEL)
BASE_CONF_COLS = [
    "still_std_g",
    "moving_frac",
    "impact_dv",
    "v_down_gyro",
    "drop_gyro_m",
    "gyro_after_dps",
    "turn",
    "score",
]


def require_gpu() -> None:
    """Assert XGBoost trains on CUDA GPU (non-negotiable project rule)."""
    gc.require_gpu()


# --------------------------------------------------------------------------- Own watch recordings (P01-P03)
@dataclass
class OwnTrial:
    """Single calibrated trial loaded from a silverguard-recorder CSV."""

    sample_index: np.ndarray        # (n,) int64 watch sample counter
    micros: np.ndarray              # (n,) int64 watch microseconds
    acc_raw: np.ndarray             # (n, 3) float32 raw accel in g (counts / 2048)
    acc_unclipped: np.ndarray       # (n, 3) float32 calibrated accel in g (±16 g)
    acc_clipped: np.ndarray         # (n, 3) float32 calibrated accel clipped to ±4 g
    gyr: np.ndarray                 # (n, 3) float32 bias-subtracted gyro in deg/s (±2048 dps)
    gyro_sign: int                  # +1 or -1 from watch calibration header
    start_at: int                   # sample_index of TRIAL START
    go_at: int                      # sample_index of TRIAL GO (end of 5 s HOLD STILL)
    stop_at: int                    # sample_index of TRIAL STOP
    go_pos: int                     # 0-based array position of first sample >= go_at
    stop_pos: int                   # 0-based array position of last sample <= stop_at
    offset_g: np.ndarray            # (3,) float64 accel zero-g offset
    gain: np.ndarray                # (3,) float64 accel axis gain
    gyro_bias_dps: np.ndarray       # (3,) float64 gyro bias in deg/s
    missing_gaps: int               # total missing samples inferred from sample_index jumps
    gap_positions: List[Tuple[int, int]]  # list of (array_pos_after_gap, n_missing)


def load_own_log(own_dir: Path = OWN_DIR, include_excluded: bool = False) -> pd.DataFrame:
    """Load `log.csv` for P01-P03.

    By default returns the 110 clean kept trials (`status == 'keep'` and `tid` not in {'50', '81'}).
    When `include_excluded=True`, returns all 126 rows annotated with `is_clean_keep` and `exclude_reason`.
    """
    log_path = Path(own_dir) / "log.csv"
    df = pd.read_csv(log_path, dtype={"participant": str, "tid": str})
    df["person"] = "OWN_P" + df["participant"].astype(str)

    reasons = []
    for _, r in df.iterrows():
        if r["status"] != "keep":
            reasons.append(f"status={r['status']}")
        elif r["tid"] == "50":
            reasons.append("tid=50 EXCLUDE note (wrong trial)")
        elif r["tid"] == "81":
            reasons.append("tid=81 qc=bad (8 missing samples)")
        else:
            reasons.append("")
    df["exclude_reason"] = reasons
    df["is_clean_keep"] = df["exclude_reason"] == ""

    if include_excluded:
        return df.reset_index(drop=True)
    return df[df["is_clean_keep"]].reset_index(drop=True)


def load_own_trial(csv_path: Path) -> OwnTrial:
    """Load and calibrate one silverguard-recorder CSV trial (both ±4 g clipped and ±16 g unclipped)."""
    off = np.zeros(3, dtype=np.float64)
    gain = np.ones(3, dtype=np.float64)
    gbias = np.zeros(3, dtype=np.float64)
    gsign = 1
    meta: Dict[str, int] = {}
    rows: List[List[float]] = []

    with open(csv_path, encoding="utf-8") as f:
        for line in f:
            if line.startswith("#"):
                m = re.search(r"offset_g=([-\d.,]+)\s+gain=([-\d.,]+)", line)
                if m:
                    off = np.array([float(x) for x in m.group(1).split(",")], dtype=np.float64)
                    gain = np.array([float(x) for x in m.group(2).split(",")], dtype=np.float64)
                m = re.search(r"gyro_bias_dps:\s*([-\d.,]+)", line)
                if m:
                    gbias = np.array([float(x) for x in m.group(1).split(",")], dtype=np.float64)
                m = re.search(r"V2 gyro sign:\s*([+-]?\d+)", line)
                if m:
                    gsign = int(m.group(1))
                if "trial window:" in line:
                    for tok in line.split():
                        if "=" in tok:
                            k, v = tok.split("=", 1)
                            try:
                                meta[k] = int(v)
                            except ValueError:
                                pass
                continue
            if line.startswith("sample_index"):
                continue
            parts = line.strip().split(",")
            if len(parts) < 8:
                continue
            rows.append([float(x) for x in parts[:8]])

    arr = np.asarray(rows, dtype=np.float64)
    idxs = arr[:, 0].astype(np.int64)
    micros = arr[:, 1].astype(np.int64)
    acc_raw = arr[:, 2:5]
    acc_cal = (acc_raw - off) * gain
    acc_clip = np.clip(acc_cal, -CLIP_G, CLIP_G).astype(np.float32)
    gyr_cal = (arr[:, 5:8] - gbias).astype(np.float32)

    start_at = meta.get("start_at", int(idxs[0]))
    go_at = meta.get("go_at", int(idxs[0]))
    stop_at = meta.get("stop_at", int(idxs[-1]))

    go_matches = np.flatnonzero(idxs >= go_at)
    go_pos = int(go_matches[0]) if len(go_matches) else 0
    stop_matches = np.flatnonzero(idxs <= stop_at)
    stop_pos = int(stop_matches[-1]) if len(stop_matches) else len(idxs) - 1

    diffs = np.diff(idxs)
    gap_idx = np.flatnonzero(diffs > 1)
    gap_positions = [(int(i + 1), int(diffs[i] - 1)) for i in gap_idx]
    missing_gaps = int(sum(g for _, g in gap_positions))

    return OwnTrial(
        sample_index=idxs,
        micros=micros,
        acc_raw=acc_raw.astype(np.float32),
        acc_unclipped=acc_cal.astype(np.float32),
        acc_clipped=acc_clip,
        gyr=gyr_cal,
        gyro_sign=gsign,
        start_at=start_at,
        go_at=go_at,
        stop_at=stop_at,
        go_pos=go_pos,
        stop_pos=stop_pos,
        offset_g=off,
        gain=gain,
        gyro_bias_dps=gbias,
        missing_gaps=missing_gaps,
        gap_positions=gap_positions,
    )


def load_own_events(ev_path: Path) -> Dict[str, pd.DataFrame]:
    """Parse one `*_events.csv` file into DataFrames: `v2_events`, `legacy_events`, `results`."""
    v2_rows, leg_rows, res_rows = [], [], []
    if not Path(ev_path).exists():
        return {
            "v2_events": pd.DataFrame(),
            "legacy_events": pd.DataFrame(),
            "results": pd.DataFrame(),
        }

    with open(ev_path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            parts = line.split(",")
            tag = parts[0]
            if tag.startswith("V2 EVENT "):
                decision = tag.split()[-1]  # FALL or NOT
                row: Dict[str, object] = {
                    "decision": decision,
                    "impact_idx": int(parts[1]),
                    "stage2_score": float(parts[2]),
                    "confirm_score": float(parts[3]),
                }
                for tok in parts[4:]:
                    if "=" in tok:
                        k, v = tok.split("=", 1)
                        if k == "today":
                            row[k] = v
                        else:
                            row[k] = float(v)
                v2_rows.append(row)
            elif tag.startswith("EVENT FALL") or tag.startswith("EVENT REJECTED"):
                row = {
                    "decision": tag.split()[-1],
                    "impact_idx": int(parts[1]),
                    "score": float(parts[2]),
                }
                for tok in parts[3:]:
                    if "=" in tok:
                        k, v = tok.split("=", 1)
                        row[k] = float(v)
                leg_rows.append(row)
            elif tag == "result" and len(parts) >= 6:
                res_rows.append({
                    "sample_index": int(parts[1]),
                    "har": int(parts[2]),
                    "peak_g": float(parts[3]),
                    "fall_score": float(parts[4]),
                    "fall": int(parts[5]),
                })

    return {
        "v2_events": pd.DataFrame(v2_rows),
        "legacy_events": pd.DataFrame(leg_rows),
        "results": pd.DataFrame(res_rows),
    }


def _last_gap_start(idxs: np.ndarray, pos: int) -> int:
    """Array position of the first contiguous sample in the block containing `pos` (matches firmware `first`)."""
    if pos <= 0:
        return 0
    gaps = np.flatnonzero(np.diff(idxs[: pos + 1]) > 1)
    return int(gaps[-1] + 1) if len(gaps) else 0


def verify_own_parity(
    rec_own: pd.DataFrame,
    acc_clip_list: Sequence[np.ndarray],
    gyr_list: Sequence[np.ndarray],
    idx_list: Sequence[np.ndarray],
    own_dir: Path = OWN_DIR,
    max_events: Optional[int] = None,
    tol: float = 0.05,
    strict: bool = True,
) -> pd.DataFrame:
    """Verify Python physics features match watch firmware `*_events.csv` across clean trials.

    Also verifies `turn_deg` using the exact gap-aware `first` pointer from `fall_v2.h`.
    Raises AssertionError if `strict=True` and any feature exceeds `tol`.
    """
    keys = ["still_std_g", "moving_frac", "impact_dv", "v_down_gyro", "drop_gyro_m", "gyro_after_dps", "turn_deg"]
    records = []
    checked = 0

    for i, r in rec_own.iterrows():
        ev_path = Path(own_dir) / str(r["file"]).replace(".csv", "_events.csv")
        ev_df = load_own_events(ev_path)["v2_events"]
        if len(ev_df) == 0:
            continue
        idxs = idx_list[i]
        acc = acc_clip_list[i]
        gyr = gyr_list[i]
        gsign = int(r["gyro_sign"])

        for _, ev in ev_df.iterrows():
            imp_idx = int(ev["impact_idx"])
            matches = np.flatnonzero(idxs == imp_idx)
            if len(matches) == 0:
                continue
            pos = int(matches[0])
            first = _last_gap_start(idxs, pos)
            feats = pf.features(acc, gyr, pos, gsign)

            # Firmware gap-aware turn_deg (fall_v2.h lines 146-153).
            # Only compare when the full pre/post window is contained inside the CSV
            # (or truncated at an in-CSV gap `first > 0`), since the watch ring buffer
            # retains samples before `start_at` and after `stop_at`.
            a0 = max(pos - 75, first)
            a1 = pos - 25
            if pos + 125 > len(acc) or (first == 0 and pos < 75):
                turn_val = np.nan
            elif a1 - a0 < 10:
                turn_val = -1.0
            else:
                turn_val = gc._angle(acc[a0:a1].sum(0), acc[pos + 50 : pos + 125].sum(0))
            feats["turn_deg"] = turn_val

            row = {"tid": r["tid"], "person": r["person"], "trial": r["trial"], "impact_idx": imp_idx}
            for k in keys:
                if k in ev and pd.notna(ev[k]) and pd.notna(feats.get(k, np.nan)):
                    row[f"diff_{k}"] = abs(float(feats[k]) - float(ev[k]))
                else:
                    row[f"diff_{k}"] = np.nan
            records.append(row)
            checked += 1
            if max_events is not None and checked >= max_events:
                break
        if max_events is not None and checked >= max_events:
            break

    diff_df = pd.DataFrame(records)
    summary_rows = []
    for k in keys:
        col = f"diff_{k}"
        vals = diff_df[col].dropna() if col in diff_df else pd.Series(dtype=float)
        max_d = float(vals.max()) if len(vals) else np.nan
        med_d = float(vals.median()) if len(vals) else np.nan
        summary_rows.append({
            "feature": k,
            "n_compared": int(len(vals)),
            "median_abs_diff": med_d,
            "max_abs_diff": max_d,
            "pass": bool(np.isnan(max_d) or max_d < tol),
        })
    summary_df = pd.DataFrame(summary_rows)

    if strict:
        assert len(diff_df) > 0, "No watch V2 events found for parity check"
        bad = summary_df[~summary_df["pass"]]
        assert len(bad) == 0, f"Watch parity mismatch (> {tol}):\n{bad.to_string(index=False)}"
    return summary_df


def load_own_dataset(
    own_dir: Path = OWN_DIR,
    verify_parity: bool = True,
    include_checks: bool = True,
) -> Tuple[pd.DataFrame, List[np.ndarray], List[np.ndarray], List[np.ndarray], List[np.ndarray]]:
    """Load clean P01-P03 watch dataset with both ±4 g clipped and ±16 g unclipped calibrated accel.

    Returns:
        (rec_own, ACC_clip, ACC_unclip, GYR, IDX)
        - rec_own: DataFrame (110 rows if include_checks else 98 rows)
        - ACC_clip: list of (n, 3) float32 arrays clipped to ±4 g (matches WEDA / watch V2)
        - ACC_unclip: list of (n, 3) float32 arrays calibrated to ±16 g
        - GYR: list of (n, 3) float32 arrays in deg/s (bias subtracted)
        - IDX: list of (n,) int64 watch sample_index arrays
    """
    kept_df = load_own_log(own_dir=own_dir, include_excluded=False)
    if not include_checks:
        kept_df = kept_df[kept_df["kind"].isin(["fall", "nonfall"])].reset_index(drop=True)

    rows = []
    acc_clip_list, acc_unclip_list, gyr_list, idx_list = [], [], [], []

    for _, r in kept_df.iterrows():
        csv_path = Path(own_dir) / str(r["file"])
        tr = load_own_trial(csv_path)
        am_clip = np.linalg.norm(tr.acc_clipped, axis=1)
        am_unclip = np.linalg.norm(tr.acc_unclipped, axis=1)
        is_fall = r["kind"] == "fall"

        # Impact sample strictly post-GO for falls
        post_slice = slice(tr.go_pos, len(am_clip))
        imp_clip = int(tr.go_pos + np.argmax(am_clip[post_slice])) if is_fall else -1
        imp_unclip = int(tr.go_pos + np.argmax(am_unclip[post_slice])) if is_fall else -1

        rows.append({
            "tid": str(r["tid"]),
            "person": f"OWN_P{r['participant']}",
            "participant": str(r["participant"]),
            "wrist": str(r["wrist"]),
            "session": str(r["session"]),
            "trial": str(r["trial"]),
            "rep": int(r["rep"]),
            "kind": str(r["kind"]),
            "is_fall": bool(is_fall),
            "is_stay_down": bool(is_fall and str(r["trial"]) in STAY_DOWN_TRIALS),
            "is_get_up": bool(is_fall and str(r["trial"]) in GET_UP_TRIALS),
            "impact": imp_clip,
            "impact_unclip": imp_unclip,
            "start_at": tr.start_at,
            "go_at": tr.go_at,
            "stop_at": tr.stop_at,
            "go_pos": tr.go_pos,
            "stop_pos": tr.stop_pos,
            "n": len(tr.acc_clipped),
            "duration_s": len(tr.acc_clipped) / FS,
            "missing_log": int(r["missing"]),
            "missing_gaps": tr.missing_gaps,
            "qc": str(r["qc"]),
            "qc_reasons": "" if pd.isna(r["qc_reasons"]) else str(r["qc_reasons"]),
            "still_before_g": float(r["still_before_g"]) if pd.notna(r["still_before_g"]) else np.nan,
            "peak_g_log": float(r["peak_g"]) if pd.notna(r["peak_g"]) else np.nan,
            "peak_g_post_clip": float(am_clip[tr.go_pos :].max()),
            "peak_g_post_unclip": float(am_unclip[tr.go_pos :].max()),
            "gyro_sign": tr.gyro_sign,
            "v2_log": "" if pd.isna(r["v2"]) else str(r["v2"]),
            "outcome_v2": "" if pd.isna(r["outcome_v2"]) else str(r["outcome_v2"]),
            "events_v2": int(r["events_v2"]) if pd.notna(r["events_v2"]) else 0,
            "dataset": "OWN",
            "group": "own",
            "file": str(r["file"]),
        })
        acc_clip_list.append(tr.acc_clipped)
        acc_unclip_list.append(tr.acc_unclipped)
        gyr_list.append(tr.gyr)
        idx_list.append(tr.sample_index)

    rec_own = pd.DataFrame(rows)
    if verify_parity:
        verify_own_parity(rec_own, acc_clip_list, gyr_list, idx_list, own_dir=own_dir, strict=True)

    return rec_own, acc_clip_list, acc_unclip_list, gyr_list, idx_list


def load_own_daily(own_dir: Path = OWN_DIR) -> List[Dict[str, object]]:
    """Load any Session D daily wear CSVs in `own_dir/daily/` (calibrated clipped + unclipped + markers)."""
    daily_dir = Path(own_dir) / "daily"
    if not daily_dir.exists():
        return []
    out = []
    for p in sorted(daily_dir.glob("*.csv")):
        if p.name.endswith("_markers.csv") or p.name.endswith("_events.csv"):
            continue
        tr = load_own_trial(p)
        mp = p.with_name(p.stem + "_markers.csv")
        markers = pd.read_csv(mp) if mp.exists() else pd.DataFrame()
        out.append({
            "name": p.stem,
            "path": p,
            "trial": tr,
            "duration_s": len(tr.acc_clipped) / FS,
            "markers": markers,
        })
    return out


# --------------------------------------------------------------------------- Public merged (FallAllD + WEDA-FALL)
def load_public_merged(
    path: Path = MERGED_PATH,
) -> Tuple[pd.DataFrame, List[np.ndarray], List[np.ndarray]]:
    """Load cached merged 50 Hz FallAllD + WEDA-FALL dataset (38 people, 3,484 recs, 873 falls).

    Note: Accel in `merged_50hz.npz` is already clipped to ±4 g per axis; gyro is bias-removed deg/s.
    Adds `gyro_sign` (-1 FallAllD, +1 WEDA), `subset`, and `duration_s` columns to `rec_pub`.
    """
    z = np.load(path, allow_pickle=True)
    rec = pd.DataFrame({c: z[f"rec_{c}"] for c in z["rec_cols"]})
    rec["is_fall"] = rec["is_fall"].astype(bool)
    rec["n"] = rec["n"].astype(int)
    rec["impact"] = rec["impact"].astype(int)
    rec["fold"] = rec["fold"].astype(int)
    rec["gyro_sign"] = rec["dataset"].map(SIGN_PUB).astype(int)
    rec["subset"] = np.where(rec["dataset"] == "FallAllD", "FallAllD", "WEDA " + rec["group"].astype(str))
    rec["duration_s"] = rec["n"] / FS
    cut = np.cumsum(rec["n"].to_numpy())[:-1]
    accs = [a.astype(np.float32, copy=False) for a in np.split(z["ACC"], cut)]
    gyrs = [g.astype(np.float32, copy=False) for g in np.split(z["GYR"], cut)]
    return rec, accs, gyrs


def lowpass_20hz(
    acc: np.ndarray,
    fs: int = FS,
    cut_hz: float = 20.0,
    clip_g: Optional[float] = CLIP_G,
) -> np.ndarray:
    """Apply Capture-24's 4th-order zero-phase Butterworth 20 Hz LPF (matches `capture24.lowpass`)."""
    if len(acc) < 30:
        return acc.astype(np.float32, copy=False)
    sos = butter(4, cut_hz, fs=fs, output="sos")
    y = sosfiltfilt(sos, acc, axis=0)
    if clip_g is not None:
        y = np.clip(y, -clip_g, clip_g)
    return y.astype(np.float32)


# --------------------------------------------------------------------------- Capture-24 real-life wear
def c24_people(processed_dir: Path = C24_PROCESSED_DIR) -> List[str]:
    """Sorted list of Capture-24 participant IDs (`P001`..`P151`)."""
    return sorted(p.stem for p in Path(processed_dir).glob("P*.npz"))


def c24_person_folds(
    persons: Optional[Sequence[str]] = None,
    seed: int = 7,
    n_folds: int = 5,
) -> Dict[str, int]:
    """Deterministic person-grouped fold map matching `capture24.folds(persons, seed=7, k=5)`."""
    if persons is None:
        persons = c24_people()
    persons = sorted(set(persons))
    order = np.random.default_rng(seed).permutation(len(persons))
    return {persons[i]: int(r % n_folds) for r, i in enumerate(order)}


def load_c24_triggered(
    path: Path = C24_TRIGGERED_PATH,
    seed: int = 7,
    n_folds: int = 5,
) -> Tuple[pd.DataFrame, Dict[str, float], Dict[str, int]]:
    """Load cached Capture-24 >2.5 g triggered windows (151 people, ~2,510 h, 429,478 windows).

    Returns:
        (T, hours_dict, fold_map) with `fold` attached to `T` (strictly person-grouped).
    """
    T, hours = pd.read_pickle(path)
    T = T.copy()
    fold_map = c24_person_folds(list(hours.keys()), seed=seed, n_folds=n_folds)
    T["fold"] = T["person"].map(fold_map).astype(int)
    return T, hours, fold_map


def load_c24_person_stretches(
    pid: str,
    processed_dir: Path = C24_PROCESSED_DIR,
    clip_g: Optional[float] = CLIP_G,
) -> Tuple[float, List[Tuple[np.ndarray, np.ndarray]]]:
    """Load continuous 50 Hz stretches for one Capture-24 participant.

    Set `clip_g=None` to inspect unclipped Axivity AX3 (±8 g) readings; default `clip_g=4.0`
    matches `capture24.stretches()`.
    """
    z = np.load(Path(processed_dir) / f"{pid}.npz")
    X, start, y4 = z["X"], z["start"], z["y4"]
    cut = np.flatnonzero(np.diff(start) != 30_000_000_000) + 1
    out = []
    for a, b in zip(np.r_[0, cut], np.r_[cut, len(X)]):
        seg = X[a:b].reshape(-1, 3).astype(np.float32)
        if clip_g is not None:
            seg = np.clip(seg, -clip_g, clip_g)
        out.append((seg, y4[a:b]))
    return len(X) * 30.0 / 3600.0, out


def c24_decide_lockout(T: pd.DataFrame, scores: np.ndarray, thr) -> np.ndarray:
    """Replay Stage-2 threshold + 5 s lockout on Capture-24 triggered rows (exact firmware rule)."""
    return c24.decide(T, scores, thr)


# --------------------------------------------------------------------------- Physics & waveform morphology helpers
def count_bursts(
    am: np.ndarray,
    lo: int,
    hi: int,
    thr: float = TRIGGER_G,
    min_gap: int = 10,
) -> int:
    """Count distinct spikes > `thr` g separated by at least `min_gap` samples (default 0.2 s)."""
    lo = max(0, int(lo))
    hi = min(len(am), int(hi))
    if hi <= lo:
        return 0
    highs = np.flatnonzero(am[lo:hi] > thr)
    if len(highs) == 0:
        return 0
    bursts = 1
    last = int(highs[0])
    for h in highs[1:]:
        h_int = int(h)
        if h_int - last >= min_gap:
            bursts += 1
            last = h_int
    return bursts


def _contiguous_width_ms(am: np.ndarray, peak_idx: int, threshold: float, max_half_win: int = 25) -> float:
    """Duration (ms) of the contiguous region around `peak_idx` where `am >= threshold`."""
    n = len(am)
    if peak_idx < 0 or peak_idx >= n or am[peak_idx] < threshold:
        return 0.0
    left = peak_idx
    lo_lim = max(0, peak_idx - max_half_win)
    while left > lo_lim and am[left - 1] >= threshold:
        left -= 1
    right = peak_idx
    hi_lim = min(n - 1, peak_idx + max_half_win)
    while right < hi_lim and am[right + 1] >= threshold:
        right += 1
    return float((right - left + 1) * (1000.0 / FS))


def extract_extended_physics(
    acc_clip: np.ndarray,
    gyr: Optional[np.ndarray],
    imp: int,
    gyro_sign: int = 1,
    acc_unclip: Optional[np.ndarray] = None,
) -> Dict[str, float]:
    """Compute baseline V2 physics features PLUS waveform morphology, gyro, burst, and multi-horizon stillness features.

    When `gyr is None` (e.g., Capture-24 accel-only data), skips gyro integration cleanly and sets
    gyro features to NaN (~50x faster on large accel-only scans).

    All features are axis-free and strictly causal up to their declared horizon:
        - Up to +0.2 s: impact morphology (peak, width, crest factor, peak/impulse ratio, jerk)
        - Up to +3.0 s: baseline V2 features, bursts_before/after, 1.5-3.0 s stillness & gyro
        - Up to +5.0 s / +6.0 s / +8.0 s: extended post-impact stillness, gyro, orientation drift, bursts
    """
    # Slice locally around `imp` so long stretches (e.g., Capture-24 multi-hour arrays)
    # don't recompute full-array norms on every event (~500x speedup, exact same math).
    pad_pre, pad_post = 200, 520
    s0 = max(0, imp - pad_pre)
    s1 = min(len(acc_clip), imp + pad_post)
    acc_clip = acc_clip[s0:s1]
    if gyr is not None:
        gyr = gyr[s0:s1]
    if acc_unclip is not None:
        acc_unclip = acc_unclip[s0:s1]
    imp = imp - s0

    am = np.linalg.norm(acc_clip, axis=1)
    n = len(am)
    if gyr is not None:
        f: Dict[str, float] = dict(pf.features(acc_clip, gyr, imp, gyro_sign))
        gm = np.linalg.norm(gyr, axis=1)
    else:
        f = dict.fromkeys(pf.NAMES, np.nan)
        gm = None
        if imp - 50 >= 0 and imp - 2 <= n:
            d = am[imp - 50 : imp - 2]
            f["dip_min_g"] = float(d.min())
            f["dip_time_s"] = float((d < 0.8).sum() / FS)
            f["weightless_dv"] = float(np.clip(1.0 - d, 0.0, None).sum() * G / FS)
        if imp - 100 >= 0 and imp - 2 <= n:
            ref = acc_clip[imp - 100 : imp - 50]
            up0 = ref.mean(0)
            if np.linalg.norm(up0) > 0.5:
                up0 = up0 / np.linalg.norm(up0)
                f["v_down_fixed"], f["drop_fixed_m"] = pf._vertical(acc_clip[imp - 50 : imp - 2], up0)
        if imp - 5 >= 0 and imp + 10 <= n:
            f["impact_dv"] = float(np.clip(am[imp - 5 : imp + 10] - 1.0, 0.0, None).sum() * G / FS)
        if imp + 75 >= 0 and imp + 150 <= n:
            p = am[imp + 75 : imp + 150]
            f["still_std_g"] = float(p.std())
            f["moving_frac"] = float((np.abs(p - 1.0) > 0.1).mean())
        if imp - 150 >= 0 and imp - 50 <= n:
            f["before_std_g"] = float(am[imp - 150 : imp - 50].std())

    # Stage 3 turn (-1.5..-0.5 s vs +1.0..+2.5 s)
    a0, a1 = max(imp - 75, 0), imp - 25
    if imp + 125 > n:
        f["turn"] = np.nan
    elif a1 - a0 < 10:
        f["turn"] = -1.0
    else:
        f["turn"] = gc._angle(acc_clip[a0:a1].sum(0), acc_clip[imp + 50 : imp + 125].sum(0))

    # --- Impact morphology (clipped ±4 g) around [-0.1, +0.2 s]
    i0, i1 = imp - 5, imp + 10
    if i0 >= 0 and i1 <= n:
        seg = am[i0:i1]
        peak_c = float(seg.max())
        rms_c = float(np.sqrt(np.mean(seg ** 2)))
        dv_c = float(np.clip(seg - 1.0, 0.0, None).sum() * G / FS)
        f["peak_g_clip"] = peak_c
        f["impact_rms_clip"] = rms_c
        f["crest_factor_clip"] = peak_c / max(rms_c, 1e-6)
        f["peak_to_dv_clip"] = (peak_c - 1.0) / max(dv_c, 1e-4)
        f["impact_width_2g_ms"] = _contiguous_width_ms(am, imp, 2.0)
        f["impact_width_half_ms"] = _contiguous_width_ms(am, imp, 1.0 + 0.5 * (peak_c - 1.0))
        f["impact_above_15g_ms"] = float((seg > 1.5).sum() * (1000.0 / FS))
        f["impact_jerk_max_clip"] = float(np.abs(np.diff(seg)).max() * FS)
        f["impact_energy_clip"] = float(np.mean((seg - 1.0) ** 2))
    else:
        for k in (
            "peak_g_clip", "impact_rms_clip", "crest_factor_clip", "peak_to_dv_clip",
            "impact_width_2g_ms", "impact_width_half_ms", "impact_above_15g_ms",
            "impact_jerk_max_clip", "impact_energy_clip",
        ):
            f[k] = np.nan

    # --- Unclipped ±16 g impact morphology (when available, e.g., QMI8658 watch)
    if acc_unclip is not None and i0 >= 0 and i1 <= n:
        amu = np.linalg.norm(acc_unclip, axis=1)
        imp_u = int(i0 + np.argmax(amu[i0:i1]))
        segu = amu[i0:i1]
        peak_u = float(segu.max())
        rms_u = float(np.sqrt(np.mean(segu ** 2)))
        dv_u = float(np.clip(segu - 1.0, 0.0, None).sum() * G / FS)
        f["peak_g_unclip"] = peak_u
        f["impact_dv_unclip"] = dv_u
        f["crest_factor_unclip"] = peak_u / max(rms_u, 1e-6)
        f["peak_to_dv_unclip"] = (peak_u - 1.0) / max(dv_u, 1e-4)
        f["impact_width_half_unclip_ms"] = _contiguous_width_ms(amu, imp_u, 1.0 + 0.5 * (peak_u - 1.0))
        f["impact_width_3g_unclip_ms"] = _contiguous_width_ms(amu, imp_u, 3.0)
        f["clipped_fraction"] = float((np.abs(acc_unclip[i0:i1]).max(axis=1) > CLIP_G).mean())
    else:
        for k in (
            "peak_g_unclip", "impact_dv_unclip", "crest_factor_unclip", "peak_to_dv_unclip",
            "impact_width_half_unclip_ms", "impact_width_3g_unclip_ms", "clipped_fraction",
        ):
            f[k] = np.nan

    # --- Pre-impact free-fall / descent extras (-1.0..-0.04 s)
    if imp - 50 >= 0 and imp - 2 <= n:
        dseg = am[imp - 50 : imp - 2]
        f["dip_time_06_s"] = float((dseg < 0.6).sum() / FS)
    else:
        f["dip_time_06_s"] = np.nan

    # --- Gyro energy & angular path across phases
    if gm is not None and imp - 75 >= 0 and imp - 5 <= n:
        f["gyro_path_pre_deg"] = float(gm[imp - 75 : imp - 5].sum() / FS)
    else:
        f["gyro_path_pre_deg"] = np.nan
    if gm is not None and imp - 10 >= 0 and imp + 20 <= n:
        gi = gm[imp - 10 : imp + 20]
        f["gyro_peak_impact_dps"] = float(gi.max())
        f["gyro_rms_impact_dps"] = float(np.sqrt(np.mean(gi ** 2)))
        f["gyro_path_impact_deg"] = float(gi.sum() / FS)
    else:
        f["gyro_peak_impact_dps"] = np.nan
        f["gyro_rms_impact_dps"] = np.nan
        f["gyro_path_impact_deg"] = np.nan
    if gm is not None and imp + 20 >= 0 and imp + 150 <= n:
        f["gyro_path_post3s_deg"] = float(gm[imp + 20 : imp + 150].sum() / FS)
    else:
        f["gyro_path_post3s_deg"] = np.nan

    # --- Multi-burst / repetitive spike counts
    f["bursts_before_3s"] = float(count_bursts(am, imp - 150, imp - 10, thr=TRIGGER_G, min_gap=10))
    f["bursts_after_3s"] = float(count_bursts(am, imp + 15, imp + 150, thr=TRIGGER_G, min_gap=10))
    f["bursts_after_6s"] = (
        float(count_bursts(am, imp + 15, imp + 300, thr=TRIGGER_G, min_gap=10))
        if imp + 300 <= n
        else np.nan
    )
    f["bursts_total_3s"] = f["bursts_before_3s"] + f["bursts_after_3s"]

    # --- Post-impact stillness & gyro across extended horizons (1.5-5 s, 3-6 s, 3-8 s, 1.5-8 s, 3-10 s, 1.5-10 s)
    horizons = [
        ("15_5s", 75, 250),
        ("3_6s", 150, 300),
        ("3_8s", 150, 400),
        ("15_8s", 75, 400),
        ("3_10s", 150, 500),
        ("15_10s", 75, 500),
    ]
    for tag, lo_off, hi_off in horizons:
        if imp + hi_off <= n:
            sa = am[imp + lo_off : imp + hi_off]
            f[f"still_std_{tag}"] = float(sa.std())
            f[f"moving_frac_{tag}"] = float((np.abs(sa - 1.0) > 0.1).mean())
            f[f"gyro_after_{tag}_dps"] = float(gm[imp + lo_off : imp + hi_off].mean()) if gm is not None else np.nan
        else:
            f[f"still_std_{tag}"] = np.nan
            f[f"moving_frac_{tag}"] = np.nan
            f[f"gyro_after_{tag}_dps"] = np.nan

    # --- Post-impact orientation drift (gravity +1.0..+2.5 s vs +3.0..+6.0 s) & turn at 3-6 s
    if imp + 300 <= n:
        g_early = acc_clip[imp + 50 : imp + 125].sum(0)
        g_late = acc_clip[imp + 150 : imp + 300].sum(0)
        f["post_orient_drift_deg"] = gc._angle(g_early, g_late)
        if a1 - a0 >= 10:
            f["turn_3_6s"] = gc._angle(acc_clip[a0:a1].sum(0), g_late)
        else:
            f["turn_3_6s"] = -1.0
    else:
        f["post_orient_drift_deg"] = np.nan
        f["turn_3_6s"] = np.nan

    return f


# --------------------------------------------------------------------------- Zero-leakage person-split iterators
def iter_lopo_splits(
    rec_own: pd.DataFrame,
    people: Sequence[str] = OWN_PEOPLE,
) -> Iterator[Tuple[int, str, List[str], np.ndarray, np.ndarray]]:
    """Yield strict Leave-One-Person-Out splits: `(fold_idx, test_person, train_people, train_mask, test_mask)`."""
    person_arr = rec_own["person"].to_numpy()
    for f_idx, p_test in enumerate(people):
        train_people = [p for p in people if p != p_test]
        test_mask = person_arr == p_test
        train_mask = np.isin(person_arr, train_people)
        assert not np.any(train_mask & test_mask), f"LOPO overlap detected for {p_test}"
        assert set(person_arr[train_mask]).isdisjoint({p_test}), f"LOPO leakage detected for {p_test}"
        yield f_idx, p_test, train_people, train_mask, test_mask


def iter_public_cv_splits(
    rec_pub: pd.DataFrame,
    folds: Sequence[int] = (0, 1, 2, 3, 4),
) -> Iterator[Tuple[int, np.ndarray, np.ndarray]]:
    """Yield strict person-grouped CV splits on FallAllD+WEDA: `(fold_k, train_mask, test_mask)`."""
    fold_arr = rec_pub["fold"].to_numpy()
    person_arr = rec_pub["person"].to_numpy()
    for k in folds:
        test_mask = fold_arr == k
        train_mask = np.isin(fold_arr, [j for j in folds if j != k])
        assert set(person_arr[train_mask]).isdisjoint(set(person_arr[test_mask])), (
            f"Public CV person leakage detected on fold {k}"
        )
        yield int(k), train_mask, test_mask


def iter_c24_cv_splits(
    fold_map: Dict[str, int],
    n_folds: int = 5,
) -> Iterator[Tuple[int, set, set]]:
    """Yield strict person-grouped Capture-24 splits: `(fold_k, train_people_set, test_people_set)`."""
    for k in range(n_folds):
        test_p = {p for p, f in fold_map.items() if f == k}
        train_p = {p for p, f in fold_map.items() if f != k}
        assert train_p.isdisjoint(test_p), f"Capture-24 leakage on fold {k}"
        yield k, train_p, test_p


# --------------------------------------------------------------------------- Evaluation & reporting helpers
def filter_post_go_events(
    ev: pd.DataFrame,
    rec_own: pd.DataFrame,
    enforce_stop: bool = False,
) -> pd.DataFrame:
    """Keep only candidate events whose `impact` occurs at or after `go_pos` (and optionally <= `stop_pos`)."""
    if len(ev) == 0:
        return ev.copy()
    go_arr = rec_own["go_pos"].to_numpy()
    keep = ev["impact"].to_numpy() >= go_arr[ev["rec"].to_numpy()]
    if enforce_stop and "stop_pos" in rec_own.columns:
        stop_arr = rec_own["stop_pos"].to_numpy()
        keep &= ev["impact"].to_numpy() <= stop_arr[ev["rec"].to_numpy()]
    return ev[keep].reset_index(drop=True)


def trial_max_scores(
    ev: pd.DataFrame,
    rec_df: pd.DataFrame,
    score_col: str = "score",
    default: float = -np.inf,
) -> np.ndarray:
    """Aggregate event scores to one score per trial (maximum post-GO event score)."""
    scores = np.full(len(rec_df), default, dtype=np.float64)
    if len(ev) == 0:
        return scores
    for r, grp in ev.groupby("rec"):
        scores[int(r)] = float(grp[score_col].max())
    return scores


def evaluate_own_predictions(
    rec_own: pd.DataFrame,
    trial_alarms: np.ndarray,
    trial_scores: Optional[np.ndarray] = None,
) -> Dict[str, object]:
    """Comprehensive per-trial, per-person, per-activity, and stay-down vs all-falls report on P01-P03."""
    alarms = np.asarray(trial_alarms, dtype=bool)
    assert len(alarms) == len(rec_own), "trial_alarms length mismatch"

    is_fall = (rec_own["kind"] == "fall").to_numpy()
    is_stay = rec_own["is_stay_down"].to_numpy()
    is_getup = rec_own["is_get_up"].to_numpy()
    is_nf = (rec_own["kind"] == "nonfall").to_numpy()
    is_chk = (rec_own["kind"] == "check").to_numpy()

    def _ratio(num: int, den: int) -> float:
        return round(100.0 * num / den, 2) if den > 0 else np.nan

    summary: Dict[str, object] = {
        "all_falls_tp": int((alarms & is_fall).sum()),
        "all_falls_n": int(is_fall.sum()),
        "all_falls_recall_pct": _ratio(int((alarms & is_fall).sum()), int(is_fall.sum())),
        "stay_down_tp": int((alarms & is_stay).sum()),
        "stay_down_n": int(is_stay.sum()),
        "stay_down_recall_pct": _ratio(int((alarms & is_stay).sum()), int(is_stay.sum())),
        "get_up_tp": int((alarms & is_getup).sum()),
        "get_up_n": int(is_getup.sum()),
        "hard_nf_fp": int((alarms & is_nf).sum()),
        "hard_nf_n": int(is_nf.sum()),
        "hard_nf_fa_pct": _ratio(int((alarms & is_nf).sum()), int(is_nf.sum())),
        "check_fp": int((alarms & is_chk).sum()),
        "check_n": int(is_chk.sum()),
    }

    if trial_scores is not None:
        from sklearn.metrics import roc_auc_score

        sc = np.asarray(trial_scores, dtype=np.float64)
        sc_clean = np.where(np.isfinite(sc), sc, -1e9)
        m_all = is_fall | is_nf
        if is_fall[m_all].any() and is_nf[m_all].any():
            summary["auc_all_vs_nf"] = round(float(roc_auc_score(is_fall[m_all], sc_clean[m_all])), 4)
        m_stay = is_stay | is_nf
        if is_stay[m_stay].any() and is_nf[m_stay].any():
            summary["auc_stay_vs_nf"] = round(float(roc_auc_score(is_stay[m_stay], sc_clean[m_stay])), 4)

    # Per-person breakdown
    pp_rows = []
    for p, grp in rec_own.groupby("person", sort=True):
        idx = grp.index.to_numpy()
        pm_a = alarms[idx]
        f_m = is_fall[idx]
        s_m = is_stay[idx]
        nf_m = is_nf[idx]
        c_m = is_chk[idx]
        pp_rows.append({
            "person": p,
            "wrist": grp["wrist"].iat[0],
            "all_falls_tp": int((pm_a & f_m).sum()),
            "all_falls_n": int(f_m.sum()),
            "all_falls_recall_pct": _ratio(int((pm_a & f_m).sum()), int(f_m.sum())),
            "stay_down_tp": int((pm_a & s_m).sum()),
            "stay_down_n": int(s_m.sum()),
            "stay_down_recall_pct": _ratio(int((pm_a & s_m).sum()), int(s_m.sum())),
            "hard_nf_fp": int((pm_a & nf_m).sum()),
            "hard_nf_n": int(nf_m.sum()),
            "hard_nf_fa_pct": _ratio(int((pm_a & nf_m).sum()), int(nf_m.sum())),
            "check_fp": int((pm_a & c_m).sum()),
            "check_n": int(c_m.sum()),
        })
    per_person = pd.DataFrame(pp_rows)

    # Per-trial table
    per_trial = rec_own[["tid", "person", "wrist", "session", "kind", "trial", "rep", "is_stay_down"]].copy()
    per_trial["alarm"] = alarms
    if trial_scores is not None:
        per_trial["score"] = np.asarray(trial_scores, dtype=np.float64)

    # Per-activity breakdown
    act_rows = []
    for (kind, trial), grp in per_trial.groupby(["kind", "trial"], sort=True):
        row = {
            "kind": kind,
            "trial": trial,
            "n_trials": int(len(grp)),
            "alarms": int(grp["alarm"].sum()),
            "alarm_rate_pct": _ratio(int(grp["alarm"].sum()), int(len(grp))),
        }
        if trial_scores is not None:
            finite = grp["score"][np.isfinite(grp["score"])]
            row["median_score"] = round(float(finite.median()), 4) if len(finite) else np.nan
        act_rows.append(row)
    per_activity = pd.DataFrame(act_rows)

    return {
        "summary": summary,
        "per_person": per_person,
        "per_activity": per_activity,
        "per_trial": per_trial,
    }


def evaluate_public_events(
    ev: pd.DataFrame,
    alarm_mask: np.ndarray,
    rec_pub: pd.DataFrame,
) -> Dict[str, object]:
    """Per-person, per-subset (`FallAllD`, `WEDA young`, `WEDA older`), and overall recall + FA/h."""
    pp = gc.event_counts(ev, np.asarray(alarm_mask, dtype=bool), rec_pub)
    pp["recall_pct"] = np.where(pp["fall_recs"] > 0, 100.0 * pp["tp"] / pp["fall_recs"], np.nan)
    pp["fa_per_h"] = np.where(pp["hours"] > 0, pp["fp"] / pp["hours"], np.nan)

    sub_rows = []
    for sub, g in pp.groupby("subset", sort=True):
        tp, fr = int(g["tp"].sum()), int(g["fall_recs"].sum())
        fp, hrs = int(g["fp"].sum()), float(g["hours"].sum())
        sub_rows.append({
            "subset": sub,
            "n_people": int(len(g)),
            "tp": tp,
            "fall_recs": fr,
            "recall_pct": round(100.0 * tp / fr, 2) if fr > 0 else np.nan,
            "fp": fp,
            "adl_hours": round(hrs, 3),
            "fa_per_h": round(fp / hrs, 2) if hrs > 0 else np.nan,
        })
    per_subset = pd.DataFrame(sub_rows)

    tp_tot, fr_tot = int(pp["tp"].sum()), int(pp["fall_recs"].sum())
    fp_tot, hrs_tot = int(pp["fp"].sum()), float(pp["hours"].sum())
    overall = {
        "tp": tp_tot,
        "fall_recs": fr_tot,
        "recall_pct": round(100.0 * tp_tot / fr_tot, 2) if fr_tot > 0 else np.nan,
        "fp": fp_tot,
        "adl_hours": round(hrs_tot, 3),
        "fa_per_h": round(fp_tot / hrs_tot, 2) if hrs_tot > 0 else np.nan,
    }
    return {"overall": overall, "per_subset": per_subset, "per_person": pp}


def evaluate_c24_fa_per_day(
    T: pd.DataFrame,
    alarm_mask: np.ndarray,
    hours_dict: Dict[str, float],
    fold_map: Optional[Dict[str, int]] = None,
) -> Dict[str, object]:
    """Evaluate Capture-24 real-life daily wear false alarms per 24 h (overall, per-person, by level, by fold)."""
    mask = np.asarray(alarm_mask, dtype=bool)
    assert len(mask) == len(T), "alarm_mask length mismatch with T"

    alarms_df = T.loc[mask, ["person", "level"] + (["fold"] if "fold" in T.columns else [])]
    per_p_counts = alarms_df.groupby("person").size().to_dict()

    pp_rows = []
    for pid, hrs in sorted(hours_dict.items()):
        cnt = int(per_p_counts.get(pid, 0))
        fa_day = cnt / hrs * 24.0 if hrs > 0 else np.nan
        row = {"person": pid, "hours": hrs, "alarms": cnt, "fa_per_day": fa_day}
        if fold_map is not None:
            row["fold"] = int(fold_map[pid])
        pp_rows.append(row)
    per_person = pd.DataFrame(pp_rows)

    total_alarms = int(per_person["alarms"].sum())
    total_hours = float(per_person["hours"].sum())
    overall_fa_day = total_alarms / total_hours * 24.0 if total_hours > 0 else np.nan

    # Activity-level breakdown (share of total alarms and triggered windows)
    trig_by_lvl = T["level"].value_counts().reindex(C24_LEVELS, fill_value=0)
    alm_by_lvl = alarms_df["level"].value_counts().reindex(C24_LEVELS, fill_value=0)
    by_level = pd.DataFrame({
        "level": list(C24_LEVELS),
        "triggered_windows": trig_by_lvl.to_numpy(dtype=int),
        "alarms": alm_by_lvl.to_numpy(dtype=int),
        "pct_of_alarms": np.where(
            total_alarms > 0, np.round(100.0 * alm_by_lvl.to_numpy() / total_alarms, 2), 0.0
        ),
        "fa_per_day_contribution": np.round(alm_by_lvl.to_numpy() / total_hours * 24.0, 2),
    })

    by_fold = pd.DataFrame()
    if fold_map is not None:
        f_rows = []
        for k, g in per_person.groupby("fold", sort=True):
            a_sum, h_sum = int(g["alarms"].sum()), float(g["hours"].sum())
            f_rows.append({
                "fold": int(k),
                "n_people": int(len(g)),
                "hours": round(h_sum, 1),
                "alarms": a_sum,
                "fa_per_day": round(a_sum / h_sum * 24.0, 2) if h_sum > 0 else np.nan,
            })
        by_fold = pd.DataFrame(f_rows)

    return {
        "overall_fa_day": round(float(overall_fa_day), 2),
        "median_person_fa_day": round(float(per_person["fa_per_day"].median()), 2),
        "q25_person_fa_day": round(float(per_person["fa_per_day"].quantile(0.25)), 2),
        "q75_person_fa_day": round(float(per_person["fa_per_day"].quantile(0.75)), 2),
        "p90_person_fa_day": round(float(per_person["fa_per_day"].quantile(0.90)), 2),
        "total_alarms": total_alarms,
        "total_hours": round(total_hours, 2),
        "by_level": by_level,
        "by_fold": by_fold,
        "per_person": per_person,
    }
