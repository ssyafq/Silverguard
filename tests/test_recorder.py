"""Tests for the laptop recorder (evaluation/recorder) and the recorder firmware's generated / copied files.

A fake watch produces the same lines as firmware/silverguard-recorder: header, STATE, trial markers, 50 Hz raw rows,
model events. Nothing here needs the real watch.
"""

import csv
import hashlib
import json
import socket
import threading
import time
import urllib.request
from pathlib import Path

import pytest

from evaluation.recorder import parse, qc, server
from evaluation.recorder.link import Link
from evaluation.recorder.make_firmware_files import load_protocol, protocol_hash, protocol_header
from evaluation.recorder.session import Session
from evaluation.recorder.split import resplit

ROOT = Path(__file__).resolve().parents[1]
RECORDER = ROOT / "firmware" / "silverguard-recorder"
MAIN = ROOT / "firmware" / "esp32W-models-upgraded"
SHARED = ["fall_features.h", "fall_model.h", "fall_model_trees.h", "fall_v2.h", "fall_v2_model.h",
          "fall_v2_test_vectors.h", "har_model.h", "sg_xgb.h", "sg_xgb_model.h", "sg_xgb_test_vectors.h",
          "test_vectors.h", "voice_prompts.h", "watch_setup.h"]
PROTO = load_protocol()
HASH = protocol_hash(PROTO)


# ---------------------------------------------------------------- firmware files

@pytest.mark.parametrize("name", SHARED)
def test_shared_headers_match_the_product_firmware(name):
    """The recordings are only valid if the recorder runs the same sensor maths and models as the real watch."""
    a, b = (RECORDER / name).read_bytes(), (MAIN / name).read_bytes()
    assert hashlib.sha1(a).hexdigest() == hashlib.sha1(b).hexdigest(), \
        f"{name} differs: copy it from {MAIN.name} to {RECORDER.name}"


def test_sensor_registers_match_the_product_firmware():
    ino_rec = (RECORDER / "silverguard-recorder.ino").read_text(encoding="utf-8")
    ino_main = (MAIN / "esp32W-models-upgraded.ino").read_text(encoding="utf-8")
    for const in ("VAL_CTRL1", "VAL_CTRL2", "VAL_CTRL3", "VAL_CTRL5", "VAL_CTRL7", "PERIOD_US", "CONFIRM_MIN_TURN_DEG",
                  "LOCKOUT_SAMPLES", "ACC_LSB_PER_G", "GYRO_LSB_PER_DPS"):
        def value(src):
            line = next(l for l in src.splitlines() if f" {const} " in l and "=" in l and l.lstrip().startswith("const"))
            return line.split("=", 1)[1].split(";")[0].strip()
        assert value(ino_rec) == value(ino_main), const


def test_protocol_header_is_up_to_date():
    assert (RECORDER / "protocol.h").read_text(encoding="utf-8") == protocol_header(PROTO), \
        "run: python -m evaluation.recorder.make_firmware_files"


def test_protocol_is_sane():
    ids = [t["id"] for s in PROTO["sessions"] for t in s["trials"]]
    assert len(ids) == len(set(ids))
    for s in PROTO["sessions"]:
        for t in s["trials"]:
            assert t["kind"] in ("check", "fall", "nonfall")
            assert t["pre_s"] >= 4 and t["main_s"] >= 5 and t["repeats"] >= 1
            assert len(t["label"]) <= 20 and len(t["hint"]) <= 100        # fits the watch screen


# ---------------------------------------------------------------- a fake watch

class FakeWatch:
    """Makes the recorder firmware's lines. Sample index and micros advance at 50 Hz."""

    def __init__(self):
        self.idx = 1000
        self.us = 5_000_000

    def header(self, protocol=HASH):
        return ["# firmware: silverguard-recorder 1.0 (test)", f"# protocol: {protocol}", "# accel_lsb_per_g: 2048",
                "# columns: sample_index,micros,ax,ay,az,gx,gy,gz",
                f"# STATE screen=trials p=01 wrist=L session=B trial=fall_forward kept=0 redo=0 time=unset at={self.idx}"]

    def rows(self, n, g=1.0, jitter=0.0, peak_at=None, peak_g=4.0, skip=()):
        out = []
        for k in range(n):
            z = g + (jitter if k % 2 else -jitter)
            if peak_at is not None and k == peak_at:
                z = peak_g
            if k not in skip:
                out.append(f"{self.idx},{self.us},0,0,{int(z * 2048)},10,-5,3")
            self.idx += 1
            self.us += 20000
        return out

    def trial(self, tid, trial="fall_forward", kind="fall", pre_s=10, main_s=20, impact=True, moved=False, skip=(),
              keep=True, late_events=True):
        start, go = self.idx, self.idx + pre_s * 50
        stop = go + main_s * 50
        lines = [f"# TRIAL START tid={tid} p=01 wrist=L session=B trial={trial} rep=1 kind={kind} pre_s={pre_s} "
                 f"main_s={main_s} go_at={go} stop_at={stop} time=2026-12-09T10:00:00 at={start}"]
        lines += self.rows(pre_s * 50, jitter=0.2 if moved else 0.0, skip=skip)
        lines.append(f"# TRIAL GO tid={tid} at={self.idx}")
        impact_idx = self.idx + 50
        lines += self.rows(main_s * 50, peak_at=50 if impact else None)
        lines.append(f"# TRIAL STOP tid={tid} link_ok=1 at={self.idx}")
        if late_events:                                          # confirmation lines arrive after the decision delay
            lines.append(f"# EVENT FALL,{impact_idx},0.812,peak_g=4.00,turn_deg=63.0,min_g_before=0.40")
            lines.append(f"# V2 EVENT FALL,{impact_idx},0.700,0.4120,still_std_g=0.0100,moving_frac=0.100,impact_dv=1.2,"
                         f"v_down_gyro=1.1,drop_gyro_m=0.5,gyro_after_dps=12.0,turn_deg=63.0,gyro_sign=1,today=FALL")
        lines.append(f"# TRIAL {'KEEP' if keep else 'REDO'} tid={tid} at={self.idx}")
        return lines


def feed(session, lines):
    for ln in lines:
        session.feed(ln)


# ---------------------------------------------------------------- parse

def test_parse_lines():
    assert parse.parse_line("12,3456,1,2,2048,4,5,6").row == (12, 3456, 1, 2, 2048, 4, 5, 6)
    m = parse.parse_line("# TRIAL START tid=7 p=01 trial=clap at=500")
    assert (m.kind, m.name, m.fields["trial"], m.index) == ("marker", "TRIAL START", "clap", 500)
    assert parse.parse_line("# LABEL fall_question answer=no_fall event_at=9 at=20").name == "LABEL fall_question"
    e = parse.parse_line("# V2 EVENT NOT,812,0.300,0.0100,still_std_g=0.2,today=no candidate")
    assert (e.kind, e.name, e.index, e.fields["confirm"]) == ("event", "V2 NOT", 812, 0.01)
    assert parse.parse_line("# EVENT ACTIVITY,1499,1,0.1,0.7,0.1,0.1,900").fields["label"] == 1
    assert parse.parse_line("# result,99,0,1.02,-1.000,0").fields["fall"] is False
    assert parse.parse_line("# status: sent=10 dropped=0 batt=80%").fields["batt"] == "80%"
    assert parse.parse_line("12,34,broken").kind == "other"
    assert parse.parse_line("#rec-laptop 2026 connected").kind == "laptop"


# ---------------------------------------------------------------- checks

def _rows(n, start=0, g=1.0, peak_at=None, skip=()):
    return [(start + k, 1000 + 20000 * k, 0, 0, int((4.0 if k == peak_at else g) * 2048), 0, 0, 0)
            for k in range(n) if k not in skip]


FALL = {"id": "fall_forward", "kind": "fall", "impact": True}


def test_qc_ok_trial():
    r = qc.check_trial(_rows(1500, peak_at=600), 0, 500, 1500, FALL)
    assert r.verdict == "ok", r.reasons
    assert r.rate_hz == pytest.approx(50.0) and r.peak_g == pytest.approx(4.0)


def test_qc_missing_samples_is_bad_and_link_lost_is_bad():
    assert qc.check_trial(_rows(1500, peak_at=600, skip=range(700, 720)), 0, 500, 1500, FALL).verdict == "bad"
    assert qc.check_trial(_rows(1500, peak_at=600, skip=(800,)), 0, 500, 1500, FALL).verdict == "warn"
    assert qc.check_trial(_rows(1500, peak_at=600), 0, 500, 1500, FALL, link_ok=False).verdict == "bad"


def test_qc_no_impact_and_clipping_warn():
    r = qc.check_trial(_rows(1500), 0, 500, 1500, FALL)
    assert r.verdict == "warn" and "no clear impact" in r.reasons[0]
    rows = _rows(1500, peak_at=600)
    rows[700] = (700, rows[700][1], 32767, 0, 0, 0, 0, 0)
    assert any("16 g limit" in x for x in qc.check_trial(rows, 0, 500, 1500, FALL).reasons)


def test_qc_moved_during_hold_still():
    rows = [(k, 20000 * k, 0, 0, int((1.0 + (0.3 if k % 2 and k < 500 else 0)) * 2048), 0, 0, 0) for k in range(1500)]
    rows[600] = (600, rows[600][1], 0, 0, 4 * 2048, 0, 0, 0)
    r = qc.check_trial(rows, 0, 500, 1500, FALL)
    assert any("HOLD STILL" in x for x in r.reasons) and r.still_before_g > 0.08


# ---------------------------------------------------------------- session

def test_session_trial_end_to_end(tmp_path):
    sent = []
    s = Session(tmp_path, PROTO, send=sent.append)
    w = FakeWatch()
    feed(s, w.header() + w.rows(100) + w.trial(37))
    row = s.log.get(37)
    assert row["status"] == "keep" and row["qc"] == "ok", row
    assert (row["today"], row["v2"], row["outcome_today"], row["outcome_v2"]) == ("FALL", "FALL", "caught", "caught")
    assert sent and sent[0].startswith("!qc 37 ok")
    f = tmp_path / row["file"]
    lines = f.read_text().splitlines()
    data = [l for l in lines if l and l[0].isdigit()]
    assert len(data) == 1500 and lines[0] == "# label: p01_B_fall_forward_r1_t0037"
    assert "sample_index,micros,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps" in lines
    assert data[0].split(",")[4] == "1.00000"                   # az in g
    ev = f.with_name(f.stem + "_events.csv").read_text()
    assert "EVENT FALL" in ev and "V2 EVENT FALL" in ev          # late events still reached the file
    with open(tmp_path / "log.csv", newline="") as fh:
        assert list(csv.DictReader(fh))[0]["tid"] == "37"
    s.close()
    assert "TRIAL START tid=37" in s.raw_path.read_text()


def test_session_redo_missing_data_and_false_alarm(tmp_path):
    sent = []
    s = Session(tmp_path, PROTO, send=sent.append)
    w = FakeWatch()
    feed(s, w.header() + w.trial(5, skip=range(100, 130), keep=False))
    feed(s, w.trial(6, trial="clap", kind="nonfall", main_s=15, impact=True))
    r5, r6 = s.log.get(5), s.log.get(6)
    assert r5["qc"] == "bad" and r5["status"] == "redo" and "missing" in r5["qc_reasons"]
    assert sent[0].startswith("!qc 5 bad 30 samples missing")
    assert r6["outcome_today"] == "false_alarm" and r6["kind"] == "nonfall"


def test_session_abort_and_unfinished_trial(tmp_path):
    s = Session(tmp_path, PROTO)
    w = FakeWatch()
    start = w.trial(8)[:300]                                      # START + some rows, then an ABORT
    feed(s, w.header() + start + [f"# TRIAL ABORT tid=8 reason=boot_button at={w.idx}"])
    assert s.log.get(8)["status"] == "abort"
    feed(s, w.trial(9)[:50])                                     # started, never stopped
    s.close()
    assert s.log.get(9)["status"] == "abort" and s.log.get(9)["redo_reason"] == "recorder_closed"


def test_session_protocol_mismatch_alert(tmp_path):
    s = Session(tmp_path, PROTO)
    feed(s, FakeWatch().header(protocol="deadbeef"))
    assert s.snapshot()["alerts"] and "deadbeef" in s.snapshot()["alerts"][0]


def test_session_daily_wear(tmp_path):
    s = Session(tmp_path, PROTO)
    w = FakeWatch()
    lines = w.header() + [f"# DAILY START p=02 wrist=R time=2026-12-09T12:00:00 at={w.idx}"]
    lines += w.rows(100) + [f"# TAG activity=walking time=t at={w.idx}"] + w.rows(100)
    lines += [f"# EVENT FALL,{w.idx - 20},0.5,peak_g=3.1,turn_deg=40,min_g_before=0.5",
              f"# LABEL fall_question asked by=today event_at={w.idx - 20} time=t at={w.idx}",
              f"# LABEL fall_question answer=no_fall event_at={w.idx - 20} time=t at={w.idx + 5}"]
    feed(s, lines)
    snap = s.snapshot()["daily"]
    assert snap["tag"] == "walking" and snap["falls"]["today"] == 1 and snap["answers"] == {"no_fall": 1}
    feed(s, w.rows(50) + [f"# DAILY STOP time=t at={w.idx}"])
    files = sorted((tmp_path / "daily").iterdir())
    data = next(f for f in files if not f.name.endswith("_markers.csv"))
    assert sum(1 for l in data.read_text().splitlines() if l[:1].isdigit()) == 250
    marks = next(f for f in files if f.name.endswith("_markers.csv")).read_text()
    assert "activity=walking" in marks and "answer=no_fall" in marks and "EVENT FALL" in marks


def test_session_progress_and_notes(tmp_path):
    s = Session(tmp_path, PROTO)
    w = FakeWatch()
    feed(s, w.header() + w.trial(1) + w.trial(2, keep=False))
    fb = next(t for t in s.progress("01")[1]["trials"] if t["id"] == "fall_forward")
    want = next(t["repeats"] for s_ in PROTO["sessions"] for t in s_["trials"] if t["id"] == "fall_forward")
    assert (fb["keep"], fb["redo"], fb["repeats"]) == (1, 1, want)
    assert s.set_note(2, "slipped on the mat")
    assert Session(tmp_path, PROTO, raw_log=False).log.get(2)["notes"] == "slipped on the mat"   # reloaded from disk


def test_resplit_rebuilds_the_same_log(tmp_path):
    s = Session(tmp_path / "live", PROTO)
    w = FakeWatch()
    feed(s, w.header() + w.trial(11) + w.trial(12, keep=False))
    s.close()
    r = resplit(s.raw_path, tmp_path / "again")
    for tid in ("11", "12"):
        a, b = s.log.get(tid), r.log.get(tid)
        for col in ("status", "qc", "today", "v2", "n_samples", "file"):
            assert a[col] == b[col], col


# ---------------------------------------------------------------- link + dashboard

def _fake_watch_server(lines_per_conn, got):
    srv = socket.socket()
    srv.bind(("127.0.0.1", 0))
    srv.listen()
    port = srv.getsockname()[1]

    def run():
        for lines in lines_per_conn:
            c, _ = srv.accept()
            c.settimeout(2)
            try:
                got.append(c.recv(100).decode())                 # the recorder's "!hello"
            except socket.timeout:
                got.append("")
            c.sendall(("\n".join(lines) + "\n").encode())
            time.sleep(0.2)
            c.close()                                            # drop the link: the recorder must reconnect
        srv.close()

    threading.Thread(target=run, daemon=True).start()
    return port


def test_link_hello_lines_and_reconnect(tmp_path):
    w = FakeWatch()
    got_hello, received = [], []
    port = _fake_watch_server([w.header() + w.rows(20), w.rows(20)], got_hello)
    link = Link("127.0.0.1", port, on_line=received.append)
    link.start()
    t0 = time.time()
    while len([l for l in received if l[:1].isdigit()]) < 40 and time.time() - t0 < 10:
        time.sleep(0.05)
    link.stop()
    assert got_hello[:2] == ["!hello\n", "!hello\n"]
    assert len([l for l in received if l[:1].isdigit()]) == 40 and link.connections == 2


def test_dashboard_state_command_and_note(tmp_path):
    s = Session(tmp_path, PROTO)
    w = FakeWatch()
    feed(s, w.header() + w.trial(3))
    sent = []
    from http.server import ThreadingHTTPServer                 # port 0: the OS picks a free one
    httpd = ThreadingHTTPServer(("127.0.0.1", 0), server.make_handler(s.snapshot, lambda c: sent.append(c) or True,
                                                                       s.set_note))
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{httpd.server_address[1]}"
    try:
        st = json.loads(urllib.request.urlopen(base + "/state").read())
        assert st["log"][0]["tid"] == "3" and st["watch_state"]["p"] == "01" and st["progress"]
        assert "<title>SilverGuard recorder</title>" in urllib.request.urlopen(base + "/").read().decode()

        def post(path, obj):
            req = urllib.request.Request(base + path, data=json.dumps(obj).encode(), method="POST")
            return json.loads(urllib.request.urlopen(req).read())
        assert post("/cmd", {"cmd": "start"})["ok"] and sent == ["start"]
        assert post("/note", {"tid": 3, "text": "good one"})["ok"] and s.log.get(3)["notes"] == "good one"
        with pytest.raises(urllib.error.HTTPError):
            post("/cmd", {"cmd": "format_disk"})
    finally:
        httpd.shutdown()
