"""Turns the lines the watch prints into small dicts the test dashboard can show.

Covers the readable output of all three watch sketches (silverguard_logger / ESP32-SpeakerUSBVer,
espwatch_prototype, Esp32Watch_NewModel) and the RAW_STREAM `# EVENT ...` lines.
Lines it doesn't know return None; they still show in the dashboard's raw watch console.
"""

import re

# 0.5 s still/moving line: "[  12.5 s]  Activity: Still   | peak  1.02 g | fall check: -"
#                     or "... | fall check: score 0.81 (alarm at 0.23) -> possible fall, checking ..."
_MOTION = re.compile(
    r"Activity:\s*(?P<state>Still|Moving)\s*\|\s*peak\s*(?P<peak>[\d.]+)\s*g\s*\|\s*fall check:\s*(?P<check>.*)$")
_SCORE = re.compile(r"score\s*(?P<score>[\d.]+)\s*\(alarm at\s*(?P<thr>[\d.]+)\)\s*->\s*(?P<verdict>.*)$")

# 30 s activity level, three forms:
#   dashboard print: "  Model: Light activity 0.70 (sleeping 0.01, resting 0.20, light 0.70, active 0.09), 12.3 ms on core 0"
#   one-line print:  "[ 60.0 s]  Activity level (last 30 s): Resting [watch not set up yet]  (sleeping 0.01, resting ...; 12.3 ms)"
#   RAW_STREAM:      "# EVENT ACTIVITY,1499,1,0.0100,0.8000,0.1500,0.0400,12345"
_PROBS = r"\(sleeping\s*(?P<p0>[\d.]+),\s*resting\s*(?P<p1>[\d.]+),\s*light\s*(?P<p2>[\d.]+),\s*active\s*(?P<p3>[\d.]+)"
_LEVEL_MODEL = re.compile(r"^\s*Model:\s*(?P<label>Sleeping|Resting|Light activity|Active)\s+[\d.]+\s*" + _PROBS)
_LEVEL_LINE = re.compile(r"Activity level \(last 30 s\):\s*(?P<label>Sleeping|Resting|Light activity|Active)(?P<untrusted>\s*\[[^\]]*\])?\s*" + _PROBS)
_LEVEL_RAW = re.compile(r"^# EVENT ACTIVITY,\d+,(?P<idx>[0-3]),(?P<p0>[\d.]+),(?P<p1>[\d.]+),(?P<p2>[\d.]+),(?P<p3>[\d.]+)")
LEVELS = ["Sleeping", "Resting", "Light activity", "Active"]

_HEADER = re.compile(r"Watch online \| Battery (?P<batt>\S+) \| Up (?P<up>[\d:]+)")
_STATUS = re.compile(r"^# status:.*?dropped=(?P<dropped>\d+).*?falls=(?P<falls>\d+)(?:.*?batt=(?P<batt>-?\d+)%)?")

_FALL_DETAIL = re.compile(
    r"Fall score\s*(?P<score>[\d.]+),\s*peak\s*(?P<peak>[\d.]+)\s*g,\s*wrist turned\s*(?P<turn>[\d.]+)\s*deg")
_FALL_RAW = re.compile(r"^# EVENT FALL,\d+,(?P<score>[\d.]+),peak_g=(?P<peak>[\d.]+),turn_deg=(?P<turn>-?[\d.]+)")
_REJECT_TURN = re.compile(r"NOT a fall: wrist only turned\s*(?P<turn>[\d.]+)\s*deg")
_REJECT_DROP = re.compile(r"NOT a fall: no drop before the knock")
_REJECT_RAW = re.compile(r"^# EVENT REJECTED,\d+,(?P<score>[\d.]+),peak_g=(?P<peak>[\d.]+),turn_deg=(?P<turn>-?[\d.]+)")

# what happened on the watch's own touch screen
_ESCALATE = re.compile(r"^# ESCALATING FALL ALERT \((?P<why>[^)]*)\)")
_RESOLVED = re.compile(r"^# Check-in resolved \((?P<why>[^)]*)\)")

FALL_MARKERS = ("FALL DETECTED", "# EVENT FALL")


def _probs(m: re.Match) -> list[float]:
    return [float(m.group(f"p{i}")) for i in range(4)]


def parse_watch_line(line: str) -> dict | None:
    """One watch line -> {"kind": ..., ...} or None if it isn't one the dashboard tracks."""
    if m := _MOTION.search(line):
        out = {"kind": "motion", "state": m["state"], "peak_g": float(m["peak"]), "score": None}
        if s := _SCORE.search(m["check"]):
            out.update(score=float(s["score"]), threshold=float(s["thr"]), verdict=s["verdict"].strip())
        return out
    if m := _LEVEL_MODEL.search(line):
        return {"kind": "level", "label": m["label"], "probs": _probs(m)}
    if m := _LEVEL_LINE.search(line):
        return {"kind": "level", "label": m["label"], "probs": _probs(m), "trusted": not m["untrusted"]}
    if m := _LEVEL_RAW.search(line):
        return {"kind": "level", "label": LEVELS[int(m["idx"])], "probs": _probs(m)}
    if m := _HEADER.search(line):
        return {"kind": "watch_status", "battery": m["batt"], "uptime": m["up"]}
    if m := _STATUS.search(line):
        batt = m["batt"]
        return {"kind": "watch_status", "dropped": int(m["dropped"]), "falls": int(m["falls"]),
                "battery": f"{batt}%" if batt is not None and int(batt) >= 0 else None}
    if m := _FALL_DETAIL.search(line) or _FALL_RAW.search(line):
        return {"kind": "fall_detail", "score": float(m["score"]), "peak_g": float(m["peak"]), "turn_deg": float(m["turn"])}
    if any(marker in line for marker in FALL_MARKERS):
        return {"kind": "fall"}
    if m := _REJECT_TURN.search(line):
        return {"kind": "rejected", "why": f"wrist only turned {float(m['turn']):.0f}°, probably a knock or clap"}
    if _REJECT_DROP.search(line):
        return {"kind": "rejected", "why": "no drop before the knock, probably put down"}
    if m := _REJECT_RAW.search(line):
        return {"kind": "rejected", "why": f"score {float(m['score']):.2f}, peak {float(m['peak']):.2f} g, "
                                           f"wrist turned {float(m['turn']):.0f}°"}
    if m := _ESCALATE.search(line):
        return {"kind": "watch_reply", "reply": "help", "why": m["why"]}
    if m := _RESOLVED.search(line):
        return {"kind": "watch_reply", "reply": "ok", "why": m["why"]}
    return None                               # incl. "# app event: ..." (same news as the two lines above)
