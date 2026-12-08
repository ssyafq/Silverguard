"""Checks on one trial, run the moment it ends, so a bad one is redone while the person is still there.

verdict: ok | warn | bad.  bad = the data can't be used (redo it).  warn = usable, but look at it.
The watch shows the verdict and the first reason on its KEEP / REDO screen.
"""

from __future__ import annotations

import statistics
from dataclasses import dataclass, field

from evaluation.recorder.parse import RATE_HZ, magnitude_g

CLIP_COUNTS = 32760            # +-16 g limit in raw counts
STILL_BEFORE_MAX_G = 0.08      # spread of |a| allowed while "holding still" before GO
STILL_TRIAL_MAX_G = 0.05       # spread allowed in the still_* sensor-check trials
IMPACT_MIN_G = 2.0             # a fall trial with impact=true should pass this after GO
RATE_TOLERANCE = 0.02          # real sample rate within 2% of 50 Hz


@dataclass
class QcResult:
    verdict: str = "ok"
    reasons: list[str] = field(default_factory=list)
    n_samples: int = 0
    expected: int = 0
    missing: int = 0
    rate_hz: float = 0.0
    peak_g: float = 0.0
    still_before_g: float | None = None
    clipped: int = 0

    def add(self, level: str, reason: str) -> None:
        order = {"ok": 0, "warn": 1, "bad": 2}
        if order[level] > order[self.verdict]:
            self.verdict = level
        self.reasons.append(reason)

    def short(self) -> str:
        """For the watch screen (one line, <= 34 characters)."""
        if not self.reasons:
            return f"{self.n_samples} samples, peak {self.peak_g:.1f} g"
        return self.reasons[0][:34]


def check_trial(rows: list[tuple], start_at: int, go_at: int, stop_at: int, trial: dict | None,
                link_ok: bool = True) -> QcResult:
    """rows: raw data rows (sample_index first) with start_at <= index < stop_at.
    trial: the protocol entry (kind, impact, id), or None if unknown."""
    r = QcResult(expected=max(stop_at - start_at, 0), n_samples=len(rows))
    if not link_ok:
        r.add("bad", "link lost during the trial")
    r.missing = max(r.expected - len({row[0] for row in rows}), 0)
    if r.missing > 5:
        r.add("bad", f"{r.missing} samples missing")
    elif r.missing > 0:
        r.add("warn", f"{r.missing} samples missing")
    if len(rows) < 2 * RATE_HZ:
        r.add("bad", "too short")
        return r

    # real rate from the watch's micros(): median step between consecutive samples
    steps = [(b[1] - a[1]) % 2**32 for a, b in zip(rows, rows[1:]) if b[0] - a[0] == 1]
    if steps:
        r.rate_hz = 1e6 / statistics.median(steps)
        if abs(r.rate_hz - RATE_HZ) > RATE_HZ * RATE_TOLERANCE:
            r.add("warn", f"rate {r.rate_hz:.1f} Hz")

    r.clipped = sum(1 for row in rows if max(abs(row[2]), abs(row[3]), abs(row[4])) >= CLIP_COUNTS)
    if r.clipped:
        r.add("warn", f"accel at the 16 g limit ({r.clipped} samples)")

    mags = {row[0]: magnitude_g(row) for row in rows}
    after = [m for i, m in mags.items() if i >= go_at]
    r.peak_g = max(after) if after else 0.0
    kind = (trial or {}).get("kind", "")

    if kind in ("fall", "nonfall"):
        # skip the first second (the START tap and the spoken cue) and the last half second before GO
        before = [m for i, m in mags.items() if start_at + RATE_HZ <= i < go_at - RATE_HZ // 2]
        if len(before) > RATE_HZ:
            r.still_before_g = statistics.pstdev(before)
            if r.still_before_g > STILL_BEFORE_MAX_G:
                r.add("warn", f"moved during HOLD STILL ({r.still_before_g:.2f} g)")
    if (trial or {}).get("impact") and r.peak_g < IMPACT_MIN_G:
        r.add("warn", f"no clear impact (peak {r.peak_g:.1f} g)")
    if (trial or {}).get("id", "").startswith("still_") and len(after) > RATE_HZ:
        spread = statistics.pstdev(after[RATE_HZ:])
        if spread > STILL_TRIAL_MAX_G:
            r.add("warn", f"not still ({spread:.2f} g)")
    return r
