"""I'M OK on the watch stops the voice check-in, with no alert (no watch needed).

    python -m pytest tests/test_watch_ok_cancel.py -v
"""

import numpy as np
import pytest

from basestation.voice import demo, esp32_audio, speak
from basestation.voice.esp32_audio import CANCELLED, STILL_ON, CheckInCancelled

REC = {"attempt": 1, "transcript": "", "language": "en", "reply": "none", "used_fallback": False,
       "fallback_reason": "", "stt_s": 1.0, "llm_s": 1.2, "total_s": 8.0, "mode": "voice"}


class FakeCloud:
    def __init__(self):
        self.steps, self.updates = [], []

    def insert(self, *a): pass
    def update(self, table, row_id, fields): self.updates.append(fields)
    def step(self, event_id, text): self.steps.append(text)


class FakeLink:
    """Answers each command byte the way the watch would; text lines in between are noise."""
    def __init__(self, replies: bytes):
        self.inbox = bytearray(replies)
        self.sent = bytearray()
        self.is_open = True

    def read(self, size=1):
        out = bytes(self.inbox[:size]); del self.inbox[:size]; return out

    def write(self, data): self.sent += data; return len(data)
    def flush(self): pass
    def reset_input_buffer(self): pass


@pytest.fixture
def no_alerts(monkeypatch):
    sent = []
    monkeypatch.setattr(demo.telegram, "send_alert", lambda text: (sent.append(text), (True, "ok"))[1])
    monkeypatch.setattr(demo.speak, "say_line", lambda key: None)
    return sent


# ---------- the flow ----------

def test_tap_while_watch_talks_stops_without_alert(monkeypatch, no_alerts):
    def check_in(reason, attempt, typed):
        raise CheckInCancelled("tapped")         # what play_audio raises on the watch's cancel byte
    monkeypatch.setattr(demo, "check_in", check_in)
    cloud, seen = FakeCloud(), []
    out = demo.handle_event("fall", typed=False, cloud=cloud, report=lambda k, **d: seen.append(k))
    assert out == "no_alert_watch_ok"
    assert no_alerts == []
    assert cloud.updates[-1]["status"] == "false_alarm"
    assert "tapped I'M OK" in cloud.steps[-1]
    assert seen[-1] == "watch_ok"


def test_tap_while_thinking_is_checked_before_the_alert(monkeypatch, no_alerts):
    monkeypatch.setattr(demo, "check_in", lambda reason, attempt, typed: dict(REC, attempt=attempt))
    out = demo.handle_event("fall", typed=False, cloud=FakeCloud(), user_said_ok=lambda: True)
    assert out == "no_alert_watch_ok" and no_alerts == []


def test_no_tap_still_alerts(monkeypatch, no_alerts):
    monkeypatch.setattr(demo, "check_in", lambda reason, attempt, typed: dict(REC, attempt=attempt))
    out = demo.handle_event("fall", typed=False, cloud=FakeCloud(), user_said_ok=lambda: False)
    assert out == "alert_no_reply" and len(no_alerts) == 1


def test_audio_failure_still_alerts(monkeypatch, no_alerts):
    def check_in(reason, attempt, typed):
        raise RuntimeError("watch mic recording failed")
    monkeypatch.setattr(demo, "check_in", check_in)
    assert demo.handle_event("fall", typed=False, cloud=FakeCloud()) == "alert_checkin_failed"
    assert len(no_alerts) == 1


def test_tap_during_the_alert_line_keeps_the_alert(monkeypatch):
    sent = []
    monkeypatch.setattr(demo.telegram, "send_alert", lambda text: (sent.append(text), (True, "ok"))[1])
    monkeypatch.setattr(demo, "check_in", lambda reason, attempt, typed: dict(REC, attempt=attempt, reply="help"))

    def say_line(key):
        raise CheckInCancelled("tapped")
    monkeypatch.setattr(demo.speak, "say_line", say_line)
    cloud = FakeCloud()
    assert demo.handle_event("fall", typed=False, cloud=cloud) == "alert_help"
    assert len(sent) == 1 and any("after the alert was sent" in s for s in cloud.steps)


# ---------- the bytes on the link ----------

def test_play_raises_on_cancel_byte_and_speak_lets_it_through(monkeypatch):
    link = FakeLink(b"# some text line OK\n" + CANCELLED)
    monkeypatch.setattr(esp32_audio, "_ser", link)
    with pytest.raises(CheckInCancelled):
        esp32_audio.play_audio(np.zeros(1600, dtype=np.float32), 16000)

    monkeypatch.setattr(speak, "_play_file", lambda path: esp32_audio.play_audio(np.zeros(10), 16000))
    monkeypatch.setattr(speak, "_cache_path", lambda text, voice: type("P", (), {"exists": lambda self: True})())
    link.inbox += CANCELLED
    with pytest.raises(CheckInCancelled):
        speak.speak("Are you okay?", "en")


def test_record_raises_on_cancel_byte(monkeypatch):
    monkeypatch.setattr(esp32_audio, "_ser", FakeLink(CANCELLED))
    with pytest.raises(CheckInCancelled):
        esp32_audio.record_audio(0.1)


def test_play_and_record_still_work(monkeypatch):
    monkeypatch.setattr(esp32_audio, "_ser", FakeLink(b"K" * 8))
    assert esp32_audio.play_audio(np.zeros(1600, dtype=np.float32), 16000) is True
    n = 1600
    monkeypatch.setattr(esp32_audio, "_ser", FakeLink(b"M" + np.ones(n, dtype="<i2").tobytes()))
    assert esp32_audio.record_audio(0.1).shape == (n,)


def test_ask_the_watch(monkeypatch):
    link = FakeLink(b"ALERT ALERT ... X\n" + CANCELLED)     # a printed 'X' is not a cancel
    monkeypatch.setattr(esp32_audio, "_ser", link)
    assert esp32_audio.user_said_ok_on_watch() is True and link.sent == b"Q"
    monkeypatch.setattr(esp32_audio, "_ser", FakeLink(STILL_ON))
    assert esp32_audio.user_said_ok_on_watch() is False
    monkeypatch.setattr(esp32_audio, "_ser", FakeLink(b""))   # older firmware: no answer
    assert esp32_audio.user_said_ok_on_watch(timeout_s=0.05) is False
