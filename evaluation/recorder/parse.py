"""Read the recorder firmware's lines (firmware/silverguard-recorder). Pure functions, no I/O.

Line kinds:
  data      "sample_index,micros,ax,ay,az,gx,gy,gz"   (raw int16 counts)
  marker    "# TRIAL START tid=37 p=01 ...", "# TRIAL GO ...", "# DAILY START ...", "# TAG ...", "# LABEL ...", "# STATE ..."
  event     "# EVENT FALL,...", "# EVENT REJECTED,...", "# V2 EVENT FALL|NOT,...", "# EVENT ACTIVITY,...", "# result,..."
  status    "# status: k=v ...", "# status_v2: ..."
  header    any other "# ..." line (firmware, protocol, calibration, ...)
"""

from __future__ import annotations

import re
from dataclasses import dataclass, field

ACC_LSB_PER_G = 2048.0
GYRO_LSB_PER_DPS = 16.0
RATE_HZ = 50

_KV = re.compile(r"(\w+)=(\S*)")
MARKER_HEADS = ("TRIAL", "DAILY", "TAG", "LABEL", "STATE")


@dataclass
class Line:
    kind: str                       # data | marker | event | status | header | laptop | other
    text: str
    row: tuple[int, ...] | None = None
    name: str = ""                  # marker: "TRIAL START", "TAG", ...; event: "FALL", "REJECTED", "V2 FALL", ...
    fields: dict = field(default_factory=dict)
    index: int | None = None        # data: sample_index; marker: at=; event: impact / window sample index


def kv(text: str) -> dict:
    return {k: v for k, v in _KV.findall(text)}


def parse_line(text: str) -> Line:
    t = text.rstrip("\r\n")
    if not t:
        return Line("other", t)
    if t[0].isdigit():
        parts = t.split(",")
        if len(parts) == 8:
            try:
                row = tuple(int(p) for p in parts)
                return Line("data", t, row=row, index=row[0])
            except ValueError:
                pass
        return Line("other", t)
    if t.startswith("#rec-laptop"):
        return Line("laptop", t)
    if not t.startswith("#"):
        return Line("other", t)
    body = t[1:].strip()
    head = body.split(" ", 1)[0]
    if head in MARKER_HEADS:
        words = body.split()
        name = " ".join(words[:2]) if head in ("TRIAL", "DAILY") and len(words) > 1 else head
        if head == "LABEL" and len(words) > 1:
            name = f"LABEL {words[1]}"
        f = kv(body)
        at = int(f["at"]) if f.get("at", "").isdigit() else None
        return Line("marker", t, name=name, fields=f, index=at)
    if body.startswith("EVENT ") or body.startswith("V2 EVENT ") or body.startswith("result,") \
            or body.startswith("V2 UNDECIDED"):
        return _event(t, body)
    if body.startswith("status:") or body.startswith("status_v2:"):
        return Line("status", t, name=body.split(":", 1)[0], fields=kv(body))
    return Line("header", t)


def _event(t: str, body: str) -> Line:
    if body.startswith("result,"):
        p = body.split(",")
        try:
            return Line("event", t, name="result", index=int(p[1]),
                        fields={"har": int(p[2]), "peak_g": float(p[3]), "score": float(p[4]), "fall": p[5] == "1"})
        except (IndexError, ValueError):
            return Line("other", t)
    if body.startswith("V2 UNDECIDED"):
        p = body.split(",")
        idx = int(p[1]) if len(p) > 1 and p[1].isdigit() else None
        return Line("event", t, name="V2 UNDECIDED", index=idx)
    v2 = body.startswith("V2 ")
    rest = body[len("V2 EVENT "):] if v2 else body[len("EVENT "):]
    p = rest.split(",")
    kind = p[0].strip()
    name = ("V2 " if v2 else "") + kind
    try:
        idx = int(p[1])
    except (IndexError, ValueError):
        return Line("event", t, name=name)
    f = kv(rest.replace(",", " "))
    if kind == "ACTIVITY":
        try:
            f = {"label": int(p[2]), "p": [float(x) for x in p[3:7]]}
        except (IndexError, ValueError):
            f = {}
    else:
        try:
            f["score"] = float(p[2])
            if v2:
                f["confirm"] = float(p[3])
        except (IndexError, ValueError):
            pass
    return Line("event", t, name=name, fields=f, index=idx)


def header_value(header: list[str], key: str) -> str | None:
    for h in header:
        m = re.match(rf"#\s*{re.escape(key)}:\s*(.+)$", h)
        if m:
            return m.group(1).strip()
    return None


def to_units(row: tuple[int, ...], acc_lsb: float = ACC_LSB_PER_G, gyr_lsb: float = GYRO_LSB_PER_DPS) -> tuple:
    """(sample_index, micros, ax_g, ay_g, az_g, gx_dps, gy_dps, gz_dps)"""
    return (row[0], row[1], row[2] / acc_lsb, row[3] / acc_lsb, row[4] / acc_lsb,
            row[5] / gyr_lsb, row[6] / gyr_lsb, row[7] / gyr_lsb)


def magnitude_g(row: tuple[int, ...], acc_lsb: float = ACC_LSB_PER_G) -> float:
    return (row[2] * row[2] + row[3] * row[3] + row[4] * row[4]) ** 0.5 / acc_lsb
