"""One recording session on the laptop: everything the watch sends, turned into files.

    data/raw/own_recordings/<date>/
        session_<time>.log              every line exactly as received (+ "#rec-laptop" notes). The source of truth:
                                        `python -m evaluation.recorder.split` can rebuild everything below from it.
        trials/<p>_<s>_<trial>_r<rep>_t<tid>.csv          one guided trial, same format as record.py (g, deg/s)
        trials/<...>_events.csv         the watch's model lines inside the trial (# result, # EVENT, # V2 EVENT)
        daily/<p>_daily_<time>.csv      daily wear, streamed as it arrives
        daily/<...>_markers.csv         its activity tags, fall questions and fall events
        log.csv                         one row per trial: checks, both pipelines' verdicts, KEEP / REDO, notes

Session.feed(line) is called for every line (the link thread); snapshot() for the dashboard (HTTP threads).
"""

from __future__ import annotations

import csv
import os
import threading
import time
from collections import deque
from dataclasses import dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Callable

from evaluation.recorder import parse
from evaluation.recorder.make_firmware_files import protocol_hash
from evaluation.recorder.qc import check_trial

LOG_COLUMNS = ["tid", "participant", "wrist", "session", "trial", "rep", "kind", "watch_time", "laptop_time",
               "file", "status", "redo_reason", "qc", "qc_reasons", "n_samples", "missing", "rate_hz", "peak_g",
               "still_before_g", "today", "v2", "outcome_today", "outcome_v2", "events_today", "events_v2",
               "link_ok", "notes"]


def _now() -> str:
    return datetime.now().strftime("%Y-%m-%dT%H:%M:%S")


@dataclass
class TrialRec:
    tid: int
    fields: dict
    start_at: int
    go_at: int
    stop_at: int
    header: list[str]
    rows: list[tuple] = field(default_factory=list)
    events: list[parse.Line] = field(default_factory=list)
    markers: list[str] = field(default_factory=list)
    finished: bool = False
    path: Path | None = None

    def contains(self, idx: int | None) -> bool:
        return idx is not None and self.start_at <= idx < self.stop_at


class TrialLog:
    """log.csv, kept in memory and rewritten whole on every change (it's small)."""

    def __init__(self, path: Path):
        self.path = path
        self.rows: list[dict] = []
        if path.exists():
            with open(path, newline="", encoding="utf-8") as f:
                self.rows = [dict(r) for r in csv.DictReader(f)]

    def get(self, tid) -> dict | None:
        for r in self.rows:
            if r["tid"] == str(tid):
                return r
        return None

    def upsert(self, row: dict) -> None:
        old = self.get(row["tid"])
        if old is None:
            self.rows.append({c: "" for c in LOG_COLUMNS} | {k: str(v) for k, v in row.items()})
        else:
            notes = old.get("notes", "")
            old.update({k: str(v) for k, v in row.items()})
            if notes and not row.get("notes"):
                old["notes"] = notes
        self.save()

    def update(self, tid, **kw) -> dict | None:
        r = self.get(tid)
        if r is not None:
            r.update({k: str(v) for k, v in kw.items()})
            self.save()
        return r

    def save(self) -> None:
        self.path.parent.mkdir(parents=True, exist_ok=True)
        tmp = self.path.with_suffix(".tmp")
        with open(tmp, "w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=LOG_COLUMNS, extrasaction="ignore")
            w.writeheader()
            w.writerows(self.rows)
        for _ in range(5):                              # Excel or Drive can hold the file for a moment
            try:
                os.replace(tmp, self.path)
                return
            except PermissionError:
                time.sleep(0.2)


class Session:
    def __init__(self, out_dir: Path, protocol: dict, send: Callable[[str], None] | None = None,
                 backup: Callable[[Path], None] | None = None, raw_log: bool = True):
        self.out_dir = Path(out_dir)
        self.out_dir.mkdir(parents=True, exist_ok=True)
        self.protocol = protocol
        self.hash = protocol_hash(protocol)
        self.trials = {t["id"]: t | {"session": s["id"]} for s in protocol["sessions"] for t in s["trials"]}
        self.send = send or (lambda cmd: None)
        self.backup = backup or (lambda path: None)
        self.lock = threading.RLock()
        self.raw = None
        self.raw_path = None
        if raw_log:
            self.raw_path = self.out_dir / f"session_{datetime.now():%H%M%S}.log"
            self.raw = open(self.raw_path, "a", encoding="utf-8", buffering=1)
        self.log = TrialLog(self.out_dir / "log.csv")
        self.header: list[str] = []
        self.header_done = False
        self.current: TrialRec | None = None
        self.recent: deque[TrialRec] = deque(maxlen=6)   # finished trials still collecting late events
        self.daily: dict | None = None
        self.watch_state: dict = {}
        self.status: dict = {}
        self.status_v2: dict = {}
        self.watch_protocol: str | None = None
        self.firmware: str | None = None
        self.mags: deque = deque(maxlen=10 * parse.RATE_HZ)   # (sample_index, |a| g) for the live plot
        self.last_data_t = 0.0
        self.lines_in = 0
        self.alerts: dict[str, str] = {}
        self.events_feed: deque = deque(maxlen=30)       # recent pipeline events for the dashboard
        self.last_index = None
        self.gaps = 0

    # ------------------------------------------------------------------ input
    def note(self, text: str) -> None:
        """A laptop-side note in the raw log (connections, commands)."""
        with self.lock:
            if self.raw:
                self.raw.write(f"#rec-laptop {_now()} {text}\n")

    def feed(self, text: str, write_raw: bool = True) -> None:
        with self.lock:
            if write_raw and self.raw:
                self.raw.write(text.rstrip("\r\n") + "\n")
            self.lines_in += 1
            ln = parse.parse_line(text)
            if ln.kind == "data":
                self._data(ln)
            elif ln.kind == "marker":
                self._marker(ln)
            elif ln.kind == "event":
                self._event(ln)
            elif ln.kind == "status":
                (self.status if ln.name == "status" else self.status_v2).update(ln.fields)
            elif ln.kind == "header":
                self._header(ln.text)

    def _header(self, t: str) -> None:
        if t.startswith("# firmware:"):
            self.header = []
            self.header_done = False
            self.firmware = t.split(":", 1)[1].strip()
        if not self.header_done and len(self.header) < 100:
            self.header.append(t)
        if t.startswith("# columns:"):
            self.header_done = True
        if t.startswith("# protocol:"):
            self.watch_protocol = t.split(":", 1)[1].strip()
            if self.watch_protocol != self.hash:
                self.alerts["protocol"] = (f"The watch's protocol ({self.watch_protocol}) is not this laptop's "
                                           f"({self.hash}). Run make_firmware_files.py and re-flash, or pull the "
                                           "latest protocol.json. Raw data is still saved.")
            else:
                self.alerts.pop("protocol", None)

    def _data(self, ln: parse.Line) -> None:
        row, idx = ln.row, ln.index
        if self.last_index is not None and idx > self.last_index + 1:
            self.gaps += 1
        self.last_index = idx
        self.last_data_t = time.time()
        self.mags.append((idx, round(parse.magnitude_g(row), 3)))
        tr = self.current
        if tr and not tr.finished and tr.start_at <= idx < tr.stop_at:
            tr.rows.append(row)
        if self.daily:
            self.daily["writer"].writerow(self._units(row))
            self.daily["n"] += 1

    @staticmethod
    def _units(row) -> list[str]:
        u = parse.to_units(row)
        return [str(u[0]), str(u[1])] + [f"{v:.5f}" for v in u[2:5]] + [f"{v:.3f}" for v in u[5:8]]

    def _marker(self, ln: parse.Line) -> None:
        f = ln.fields
        if ln.name == "STATE":
            self.watch_state = f
            return
        if ln.name == "TRIAL START":
            if self.current and not self.current.finished:
                self._finish(self.current, status="abort", reason="no_stop_marker")
            tid = int(f.get("tid", 0))
            self.current = TrialRec(tid=tid, fields=f, start_at=int(f.get("at", 0)), go_at=int(f.get("go_at", 0)),
                                    stop_at=int(f.get("stop_at", 0)), header=list(self.header), markers=[ln.text])
            return
        tr = self._trial_for(f.get("tid"))
        if ln.name == "TRIAL GO" and tr:
            tr.markers.append(ln.text)
        elif ln.name == "TRIAL STOP" and tr and not tr.finished:
            tr.markers.append(ln.text)
            self._finish(tr, status="pending", link_ok=f.get("link_ok", "1") == "1")
        elif ln.name == "TRIAL ABORT" and tr and not tr.finished:
            tr.markers.append(ln.text)
            self._finish(tr, status="abort", reason=f.get("reason", ""))
        elif ln.name in ("TRIAL KEEP", "TRIAL REDO"):
            keep = ln.name == "TRIAL KEEP"
            self.log.update(f.get("tid"), status="keep" if keep else "redo",
                            redo_reason="" if keep else f.get("reason", ""))
            self.backup(self.log.path)
        elif ln.name == "DAILY START":
            self._daily_stop()
            self._daily_start(f)
        elif ln.name == "DAILY STOP":
            self._daily_stop()
        elif ln.name in ("TAG",) or ln.name.startswith("LABEL"):
            if self.daily:
                self.daily["markers"].writerow([f.get("at", ""), f.get("time", ""), ln.text.lstrip("# ")])
                if ln.name == "TAG":
                    self.daily["tag"] = f.get("activity", "")
                elif "answer" in f:
                    self.daily["answers"][f["answer"]] = self.daily["answers"].get(f["answer"], 0) + 1

    def _trial_for(self, tid) -> TrialRec | None:
        if tid is None:
            return None
        for tr in [self.current, *self.recent]:
            if tr and str(tr.tid) == str(tid):
                return tr
        return None

    def _event(self, ln: parse.Line) -> None:
        if ln.name in ("FALL", "REJECTED", "V2 FALL", "V2 NOT"):
            self.events_feed.append({"t": _now(), "name": ln.name, "index": ln.index,
                                     "score": ln.fields.get("score"), "confirm": ln.fields.get("confirm")})
            if self.daily:
                self.daily["markers"].writerow([ln.index, _now(), ln.text.lstrip("# ")])
                if ln.name in ("FALL", "V2 FALL"):
                    key = "today" if ln.name == "FALL" else "v2"
                    self.daily["falls"][key] += 1
        for tr in [self.current, *self.recent]:
            if tr and tr.contains(ln.index):
                tr.events.append(ln)
                if tr.finished:
                    self._write_events(tr)
                    if ln.name != "result":
                        self._update_verdicts(tr)

    # ------------------------------------------------------------------ trials
    def _name(self, tr: TrialRec) -> str:
        f = tr.fields
        return f"p{f.get('p', '00')}_{f.get('session', '-')}_{f.get('trial', 'unknown')}_r{f.get('rep', 0)}_t{tr.tid:04d}"

    def _finish(self, tr: TrialRec, status: str, reason: str = "", link_ok: bool = True) -> None:
        tr.finished = True
        if tr is self.current:
            self.current = None
        self.recent.appendleft(tr)
        trial = self.trials.get(tr.fields.get("trial", ""))
        qc = check_trial(tr.rows, tr.start_at, tr.go_at, tr.stop_at, trial, link_ok=link_ok)
        tr.path = self._write_trial(tr)
        self._write_events(tr)
        row = {
            "tid": tr.tid, "participant": tr.fields.get("p", ""), "wrist": tr.fields.get("wrist", ""),
            "session": tr.fields.get("session", ""), "trial": tr.fields.get("trial", ""),
            "rep": tr.fields.get("rep", ""), "kind": tr.fields.get("kind", ""),
            "watch_time": tr.fields.get("time", ""), "laptop_time": _now(),
            "file": tr.path.relative_to(self.out_dir).as_posix(), "status": status, "redo_reason": reason,
            "qc": qc.verdict if status != "abort" else "abort", "qc_reasons": "; ".join(qc.reasons),
            "n_samples": qc.n_samples, "missing": qc.missing, "rate_hz": f"{qc.rate_hz:.2f}",
            "peak_g": f"{qc.peak_g:.2f}",
            "still_before_g": "" if qc.still_before_g is None else f"{qc.still_before_g:.3f}",
            "link_ok": int(link_ok),
        }
        self.log.upsert(row)
        self._update_verdicts(tr)
        if status == "pending":
            self.send(f"!qc {tr.tid} {qc.verdict} {qc.short()}")
        self.backup(tr.path)
        self.backup(self.log.path)

    def _write_trial(self, tr: TrialRec) -> Path:
        d = self.out_dir / "trials"
        d.mkdir(parents=True, exist_ok=True)
        path = d / f"{self._name(tr)}.csv"
        with open(path, "w", newline="", encoding="utf-8") as f:
            f.write(f"# label: {self._name(tr)}\n")
            for m in tr.markers:
                f.write(m + "\n")
            f.write(f"# trial window: start_at={tr.start_at} go_at={tr.go_at} stop_at={tr.stop_at}\n")
            f.write(f"# converted with accel_lsb_per_g={parse.ACC_LSB_PER_G}, gyro_lsb_per_dps={parse.GYRO_LSB_PER_DPS}\n")
            for h in tr.header:
                f.write(h + "\n")
            f.write("sample_index,micros,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps\n")
            for row in tr.rows:
                f.write(",".join(self._units(row)) + "\n")
        return path

    def _write_events(self, tr: TrialRec) -> None:
        if tr.path is None:
            return
        ev = tr.path.with_name(tr.path.stem + "_events.csv")
        ev.write_text("".join(e.text.lstrip("# ") + "\n" for e in tr.events), encoding="utf-8")

    def _update_verdicts(self, tr: TrialRec) -> None:
        names = [e.name for e in tr.events]
        today = "FALL" if "FALL" in names else "rejected" if "REJECTED" in names else "-"
        v2 = "FALL" if "V2 FALL" in names else "not" if "V2 NOT" in names else "-"
        kind = tr.fields.get("kind", "")

        def outcome(alarm: bool) -> str:
            if kind == "fall":
                return "caught" if alarm else "missed"
            return "false_alarm" if alarm else "ok"

        self.log.update(tr.tid, today=today, v2=v2, outcome_today=outcome(today == "FALL"),
                        outcome_v2=outcome(v2 == "FALL"), events_today=names.count("FALL"),
                        events_v2=names.count("V2 FALL"))

    def set_note(self, tid, text: str) -> bool:
        with self.lock:
            r = self.log.update(tid, notes=text.replace("\n", " ").strip())
            if r is not None:
                self.note(f"note tid={tid}: {text}")
                self.backup(self.log.path)
            return r is not None

    # ------------------------------------------------------------------ daily wear
    def _daily_start(self, f: dict) -> None:
        d = self.out_dir / "daily"
        d.mkdir(parents=True, exist_ok=True)
        stem = f"p{f.get('p', '00')}_daily_{datetime.now():%H%M%S}"
        data_f = open(d / f"{stem}.csv", "w", newline="", encoding="utf-8", buffering=1)
        data_f.write(f"# label: {stem}\n# {' '.join(f'{k}={v}' for k, v in f.items())}\n")
        for h in self.header:
            data_f.write(h + "\n")
        data_f.write("sample_index,micros,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps\n")
        mark_f = open(d / f"{stem}_markers.csv", "w", newline="", encoding="utf-8", buffering=1)
        markers = csv.writer(mark_f)
        markers.writerow(["at", "time", "line"])
        self.daily = {"fields": f, "stem": stem, "path": d / f"{stem}.csv", "file": data_f,
                      "writer": csv.writer(data_f), "mark_file": mark_f, "markers": markers, "n": 0, "tag": "",
                      "answers": {}, "falls": {"today": 0, "v2": 0}, "started": time.time()}

    def _daily_stop(self) -> None:
        if not self.daily:
            return
        self.daily["file"].close()
        self.daily["mark_file"].close()
        self.backup(self.daily["path"])
        self.backup(self.daily["path"].with_name(self.daily["stem"] + "_markers.csv"))
        self.daily = None

    def close(self) -> None:
        with self.lock:
            if self.current and not self.current.finished:
                self._finish(self.current, status="abort", reason="recorder_closed")
            self._daily_stop()
            if self.raw:
                self.raw.close()
                self.raw = None
            if self.raw_path:
                self.backup(self.raw_path)

    # ------------------------------------------------------------------ dashboard
    def progress(self, participant: str) -> list[dict]:
        """Per session and trial: kept / redo counts for one participant (from log.csv)."""
        out = []
        for s in self.protocol["sessions"]:
            if s.get("daily"):
                continue
            items = []
            for t in s["trials"]:
                rows = [r for r in self.log.rows if r["participant"] == participant and r["trial"] == t["id"]]
                items.append({"id": t["id"], "label": t["label"], "repeats": t["repeats"],
                              "keep": sum(r["status"] == "keep" for r in rows),
                              "redo": sum(r["status"] == "redo" for r in rows),
                              "pending": sum(r["status"] == "pending" for r in rows)})
            out.append({"id": s["id"], "name": s["name"], "trials": items})
        return out

    def snapshot(self) -> dict:
        with self.lock:
            mags = list(self.mags)
            if len(mags) > 250:                         # keep peaks: max of each pair
                mags = [max(mags[i:i + 2], key=lambda p: p[1]) for i in range(0, len(mags), 2)]
            cur = None
            if self.current and not self.current.finished:
                tr = self.current
                idx = self.last_index or tr.start_at
                phase = "hold" if idx < tr.go_at else "go"
                left = ((tr.go_at if phase == "hold" else tr.stop_at) - idx) / parse.RATE_HZ
                cur = {"tid": tr.tid, "trial": tr.fields.get("trial"), "rep": tr.fields.get("rep"), "phase": phase,
                       "seconds_left": round(max(left, 0), 1), "samples": len(tr.rows)}
            daily = None
            if self.daily:
                daily = {"stem": self.daily["stem"], "minutes": round((time.time() - self.daily["started"]) / 60, 1),
                         "tag": self.daily["tag"], "answers": self.daily["answers"], "falls": self.daily["falls"],
                         "samples": self.daily["n"]}
            p = self.watch_state.get("p", "")
            return {
                "now": _now(), "lines_in": self.lines_in, "data_age_s": round(time.time() - self.last_data_t, 1)
                if self.last_data_t else None, "gaps": self.gaps,
                "firmware": self.firmware, "watch_protocol": self.watch_protocol, "protocol": self.hash,
                "watch_state": self.watch_state, "status": self.status, "status_v2": self.status_v2,
                "alerts": list(self.alerts.values()), "mags": mags, "current": cur, "daily": daily,
                "events": list(self.events_feed)[-12:],
                "progress": self.progress(p) if p else [],
                "log": self.log.rows[-40:][::-1], "out_dir": str(self.out_dir),
                "raw_log": str(self.raw_path) if self.raw_path else None,
            }
