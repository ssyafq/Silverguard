"""Tests for turning Firestore documents into dashboard data (no internet needed).

    python -m pytest tests/test_dashboard_firestore.py -v
"""

from datetime import datetime, timedelta, timezone

from basestation.dashboard import metrics as M
from basestation.dashboard.data import UNSEEN_TAIL, event_from_doc, transitions_to_minutes

T0 = datetime(2026, 12, 4, 2, 0, tzinfo=timezone.utc)


def tr(minutes_after, state, boot="aaaa", uptime_ms=60000):
    return {"received_at": T0 + timedelta(minutes=minutes_after), "state": state, "boot_id": boot,
            "uptime_ms": uptime_ms}


def labels(df):
    return {m.to_pydatetime(): lab for m, lab in zip(df["minute"], df["label"])}


def test_state_runs_until_next_change_then_until_last_seen():
    device = {"boot_id": "aaaa", "last_seen": T0 + timedelta(minutes=30)}
    df = transitions_to_minutes([tr(0, "still"), tr(10, "moving")], device, now=T0 + timedelta(hours=1))
    got = labels(df)
    assert got[T0] == "resting" and got[T0 + timedelta(minutes=9)] == "resting"
    assert got[T0 + timedelta(minutes=10)] == "light"
    # alive until last_seen (30 min) plus the unseen tail, then a gap
    last = T0 + timedelta(minutes=30) + UNSEEN_TAIL
    assert max(got) == last - timedelta(minutes=1)


def test_reboot_ends_run_at_power_on_not_next_change():
    # boot aaaa's last change at 0 min; boot bbbb starts 3 h later -> aaaa is drawn only briefly
    device = {"boot_id": "bbbb", "last_seen": T0 + timedelta(hours=3, minutes=2)}
    trs = [tr(0, "moving"), tr(180, "still", boot="bbbb", uptime_ms=10000)]
    got = labels(transitions_to_minutes(trs, device, now=T0 + timedelta(hours=4)))
    assert T0 + timedelta(minutes=5) not in got            # off: gap, not "light for 3 h"
    assert got[T0] == "light"
    assert got[T0 + timedelta(minutes=180)] == "resting"


def test_never_draws_into_the_future_and_skips_unknown_states():
    device = {"boot_id": "aaaa", "last_seen": T0 + timedelta(minutes=2)}
    trs = [tr(0, "still"), {"received_at": T0, "state": "dancing", "boot_id": "aaaa"}]
    got = labels(transitions_to_minutes(trs, device, now=T0 + timedelta(minutes=3)))
    assert max(got) < T0 + timedelta(minutes=3)
    assert set(got.values()) == {"resting"}


def test_empty_gives_empty_frame_metrics_cope():
    df = transitions_to_minutes([], {}, now=T0)
    assert df.empty and list(df.columns) == ["minute", "label", "enmo_mg"]
    assert M.right_now(df, T0) is None
    assert M.active_24h(df, T0)["has_data"] is False


def test_four_level_states_map_to_dashboard_labels():
    device = {"boot_id": "aaaa", "last_seen": T0 + timedelta(minutes=4)}
    trs = [tr(0, "sleep"), tr(1, "sedentary"), tr(2, "light"), tr(3, "mvpa")]
    got = labels(transitions_to_minutes(trs, device, now=T0 + timedelta(hours=1)))
    assert [got[T0 + timedelta(minutes=i)] for i in range(4)] == ["sleeping", "resting", "light", "active"]


def test_fall_event_doc():
    doc = {"type": "fall", "t": T0, "received_at": T0, "confidence": 0.93, "peak_g": 3.4, "turn_deg": 47,
           "status": "open", "detector": "fall_rf30_v0.5", "device_id": "watch-01",
           "steps": [{"t": T0 + timedelta(minutes=1), "text": "Caregiver pressed “I'm on it”"}]}
    p = event_from_doc("abc-7", doc)
    e = p["event"]
    assert e["id"] == "abc-7" and e["t"] == T0 and e["status"] == "open"
    assert M.event_title(e) == "Possible fall" and M.outcome(e) == ("Open · checking in", "alert")
    assert p["steps"][0]["text"] == "Fall detected on the watch (score 0.93 · peak 3.4 g · wrist turn 47°)"
    assert p["steps"][1]["text"] == "Caregiver pressed “I'm on it”"


def test_fall_without_wrist_turn():
    p = event_from_doc("x-1", {"type": "fall", "t": T0, "confidence": 0.5, "peak_g": 2.0, "turn_deg": -1})
    assert p["steps"][0]["text"] == "Fall detected on the watch (score 0.50 · peak 2.0 g)"
