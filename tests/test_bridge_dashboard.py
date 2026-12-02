"""Tests for the watch_bridge test dashboard: the watch-line parser, the event hub and the HTTP stream."""

import json
import urllib.request

import pytest

from basestation.bridge_dashboard.parse import parse_watch_line
from basestation.bridge_dashboard.server import Hub, start

# ---------- parser: lines exactly as the firmware prints them ----------


def test_motion_line_without_spike():
    p = parse_watch_line("[   12.5 s]  Activity: Still   | peak  1.02 g | fall check: -")
    assert p == {"kind": "motion", "state": "Still", "peak_g": 1.02, "score": None}


def test_motion_line_with_forest_score():
    p = parse_watch_line("[   60.0 s]  Activity: Moving  | peak  4.12 g | fall check: score 0.93 (alarm at 0.23) "
                         "-> possible fall, checking wrist position for 2.5 s...")
    assert p["kind"] == "motion" and p["state"] == "Moving"
    assert p["score"] == 0.93 and p["threshold"] == 0.23
    assert p["verdict"].startswith("possible fall")


def test_level_from_dashboard_print():
    p = parse_watch_line("  Model: Light activity 0.70 (sleeping 0.01, resting 0.20, light 0.70, active 0.09), 12.3 ms on core 0")
    assert p == {"kind": "level", "label": "Light activity", "probs": [0.01, 0.20, 0.70, 0.09]}


def test_level_from_one_line_print_marks_untrusted():
    p = parse_watch_line("[    60.0 s]  Activity level (last 30 s): Resting [watch not set up yet]  "
                         "(sleeping 0.05, resting 0.80, light 0.10, active 0.05; 12.3 ms)")
    assert p["label"] == "Resting" and p["trusted"] is False


def test_level_from_raw_stream():
    p = parse_watch_line("# EVENT ACTIVITY,1499,3,0.0100,0.0200,0.1700,0.8000,12345")
    assert p["label"] == "Active" and p["probs"] == [0.01, 0.02, 0.17, 0.80]


def test_fall_alert_and_detail():
    assert parse_watch_line("ALERT ALERT ALERT ALERT ALERT ALERT ALERT FALL DETECTEDDD!!!") == {"kind": "fall"}
    p = parse_watch_line("Fall score 0.93, peak 4.12 g, wrist turned 64 deg, lowest 0.41 g in the 1 s before the impact.")
    assert p == {"kind": "fall_detail", "score": 0.93, "peak_g": 4.12, "turn_deg": 64.0}


def test_raw_fall_event_gives_detail():
    p = parse_watch_line("# EVENT FALL,12345,0.930,peak_g=4.12,turn_deg=64.0,min_g_before=0.41")
    assert p["kind"] == "fall_detail" and p["turn_deg"] == 64.0


def test_rejected_bumps():
    p = parse_watch_line("             -> NOT a fall: wrist only turned 8 deg (needs > 20). Probably a hit / clap / tap. (lowest 0.93 g before)")
    assert p["kind"] == "rejected" and "8°" in p["why"]
    assert parse_watch_line("             -> NOT a fall: no drop before the knock (lowest 0.95 g, needs < 0.85). Probably put down.")["kind"] == "rejected"
    assert parse_watch_line("# EVENT REJECTED,999,0.410,peak_g=3.40,turn_deg=8.0,min_g_before=0.93")["kind"] == "rejected"


def test_watch_touch_replies():
    assert parse_watch_line("# ESCALATING FALL ALERT (touchscreen: need help) -> notifying caregiver!") == \
        {"kind": "watch_reply", "reply": "help", "why": "touchscreen: need help"}
    assert parse_watch_line("# Check-in resolved (touchscreen: i'm ok): resuming monitoring.")["reply"] == "ok"
    assert parse_watch_line("# app event: state=still confidence=0.93 reply=ok") is None


def test_status_lines():
    p = parse_watch_line("# status: sent=500 dropped=0 read_errors=0 falls=1 max_model_us=900 activity_windows=3 "
                         "activity_skipped=0 activity_max_ms=12.3 batt=64%")
    assert p == {"kind": "watch_status", "dropped": 0, "falls": 1, "battery": "64%"}
    p = parse_watch_line("  Watch online | Battery 64% | Up 0:42:30 | Laptop connected")
    assert p == {"kind": "watch_status", "battery": "64%", "uptime": "0:42:30"}


@pytest.mark.parametrize("line", ["", "# self-test: all PASS", "Resumed: monitoring again (first result after 2.56 s).",
                                  "  Activity, last 30 min  |....lll..!|"])
def test_other_lines_are_ignored(line):
    assert parse_watch_line(line) is None


# ---------- hub ----------


def test_hub_history_and_live_events(tmp_path):
    hub = Hub(log_dir=tmp_path)
    hub.watch_line("ALERT ALERT ALERT ALERT ALERT ALERT ALERT FALL DETECTEDDD!!!")
    history, q = hub.subscribe()
    assert [e["kind"] for e in history] == ["line", "fall"]
    hub.publish("llm", attempt=1, transcript="我没事", reply="ok")
    live = q.get_nowait()
    assert live["kind"] == "llm" and live["transcript"] == "我没事"
    hub.close()
    saved = [json.loads(x) for x in hub.log_path.read_text(encoding="utf-8").splitlines()]
    assert [e["kind"] for e in saved] == ["line", "fall", "llm"]


def test_hub_keeps_only_recent_lines():
    hub = Hub(log_dir=None, max_lines=3)
    for i in range(10):
        hub.publish("line", text=str(i))
    history, _ = hub.subscribe()
    assert [e["text"] for e in history] == ["7", "8", "9"]


# ---------- HTTP ----------


def test_server_serves_page_and_history():
    hub = Hub(log_dir=None)
    hub.publish("bridge", link="COM5")
    url = start(hub, port=0, open_browser=False)
    page = urllib.request.urlopen(url, timeout=5).read().decode("utf-8")
    assert "Watch bridge test view" in page
    history = json.loads(urllib.request.urlopen(url + "history", timeout=5).read())
    assert history[0]["kind"] == "bridge" and history[0]["link"] == "COM5"
    stream = urllib.request.urlopen(url + "stream", timeout=5)
    assert stream.readline().decode().strip() == "event: history"
    assert json.loads(stream.readline().decode()[len("data: "):])[0]["link"] == "COM5"
    stream.close()


# ---------- the report hook in the check-in flow ----------


def test_handle_event_reports_each_step(monkeypatch):
    from basestation.voice import demo

    rec = {"attempt": 1, "transcript": "help me", "language": "en", "reply": "help", "used_fallback": False,
           "fallback_reason": "", "stt_s": 1.0, "llm_s": 1.2, "total_s": 8.0, "mode": "voice"}
    monkeypatch.setattr(demo, "check_in", lambda reason, attempt, typed: dict(rec, attempt=attempt))
    monkeypatch.setattr(demo.speak, "say_line", lambda key: None)
    monkeypatch.setattr(demo.telegram, "send_alert", lambda text: (False, "off in tests"))

    class FakeCloud:
        def insert(self, *a): pass
        def update(self, *a): pass
        def step(self, *a): pass

    seen = []
    outcome = demo.handle_event("fall", typed=False, cloud=FakeCloud(), report=lambda kind, **d: seen.append((kind, d)))
    assert outcome == "alert_help"
    assert [k for k, _ in seen] == ["checkin_start", "attempt", "llm", "telegram"]
    assert seen[2][1]["transcript"] == "help me" and seen[2][1]["reply"] == "help"
    assert seen[3][1] == {"sent": False, "info": "off in tests", "why": "asked for help"}
