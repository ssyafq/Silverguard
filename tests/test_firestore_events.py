"""Tests for the voice server's Firestore writes (basestation/sync/firestore_events.py), with a fake Firestore.

    python -m pytest tests/test_firestore_events.py -v
"""

from datetime import datetime, timezone

from basestation.dashboard import metrics as M
from basestation.dashboard.data import event_from_doc
from basestation.sync.firestore_events import FallLog, valid_event_id

EV = "b4e43a43-7"


class NotFound(Exception):
    """Same class name as google.api_core.exceptions.NotFound."""


class FakeDoc:
    def __init__(self, db, doc_id):
        self.db, self.doc_id = db, doc_id

    def update(self, fields):
        doc = self.db.docs.get(self.doc_id)
        if doc is None:
            self.db.misses += 1
            if self.db.misses <= self.db.appear_after_misses:
                raise NotFound(f"404 No document to update: {self.doc_id}")
            doc = self.db.docs.setdefault(self.doc_id, {"type": "fall", "t": self.db.t, "status": "open"})
        for k, v in fields.items():
            if isinstance(v, Union):
                doc.setdefault(k, []).extend(v.items)
            else:
                doc[k] = v


class Union:
    def __init__(self, items):
        self.items = list(items)


class FakeDB:
    def __init__(self, docs=None, appear_after_misses=10**9):
        self.docs = docs if docs is not None else {}
        self.misses = 0
        self.appear_after_misses = appear_after_misses   # the ingest service stores the fall after N misses
        self.t = datetime(2026, 12, 7, 8, 22, 56, tzinfo=timezone.utc)

    def collection(self, name):
        assert name == "events"
        return self

    def document(self, doc_id):
        return FakeDoc(self, doc_id)

    def array_union(self, items):
        return Union(items)


def fall_doc():
    return {"type": "fall", "t": datetime(2026, 12, 7, 8, 22, 56, tzinfo=timezone.utc), "status": "open",
            "confidence": 0.93, "device_id": "watch-01"}


def log(db, **kw):
    return FallLog(db=db, background=False, **kw)


def test_ok_reply_adds_checkin_and_marks_false_alarm():
    db = FakeDB({EV: fall_doc()})
    log(db).checkin(EV, attempt=1, transcript="I am okay, i'm fine.", reply="ok", used_fallback=False,
                    latency_s=7.53, llm_s=1.4, next_action="done")
    d = db.docs[EV]
    assert d["status"] == "false_alarm" and "resolved_at" in d
    assert d["checkins"][0]["transcript"] == "I am okay, i'm fine." and d["checkins"][0]["latency_s"] == 7.53
    texts = [s["text"] for s in d["steps"]]
    assert texts[0].startswith("Voice check-in 1: heard") and "false alarm" in texts[1]
    assert d["steps"][0]["t"] < d["steps"][1]["t"]          # timeline keeps the order


def test_retry_then_alert_keeps_fall_open():
    db = FakeDB({EV: fall_doc()})
    fl = log(db)
    fl.checkin(EV, attempt=1, transcript="", reply="none", used_fallback=False, latency_s=4.0, llm_s=None,
               next_action="retry")
    fl.checkin(EV, attempt=2, transcript="", reply="none", used_fallback=False, latency_s=4.0, llm_s=None,
               next_action="done")
    fl.alerted(EV, "no reply to check-in", sent=True)
    d = db.docs[EV]
    assert d["status"] == "open" and "alerted_at" in d and len(d["checkins"]) == 2
    texts = [s["text"] for s in d["steps"]]
    assert "Voice check-in 1: heard nothing → none" in texts and "Asking again" in texts
    assert texts[-1] == "Caregiver alerted on Telegram (no reply to check-in)"


def test_alert_not_sent_is_recorded_without_alerted_at():
    db = FakeDB({EV: fall_doc()})
    log(db).alerted(EV, "they tapped NEED HELP on the watch", sent=False, info="Telegram not set up")
    d = db.docs[EV]
    assert "alerted_at" not in d and "NOT sent" in d["steps"][0]["text"]


def test_waits_for_the_fall_then_writes_but_never_creates_too_early():
    db = FakeDB({}, appear_after_misses=2)                   # fall arrives on the 3rd try
    ok = log(db, retry_every_s=0, retry_for_s=5)._write_now(EV, {"alerted_at": 1}, [], None)
    assert ok and db.misses == 3 and db.docs[EV]["alerted_at"] == 1


def test_gives_up_if_the_fall_never_arrives():
    db = FakeDB({})
    assert not log(db, retry_every_s=0, retry_for_s=0)._write_now(EV, {"alerted_at": 1}, [], None)
    assert EV not in db.docs                                  # never created by the voice server


def test_bad_or_missing_event_id_writes_nothing():
    db = FakeDB({EV: fall_doc()})
    fl = log(db)
    for bad in ("", "../events/x", "abc", "a b-1", "x" * 20 + "-1"):
        assert not valid_event_id(bad)
        fl.alerted(bad, "why", sent=True)
    assert "alerted_at" not in db.docs[EV]


def test_dashboard_reads_the_checkins_back():
    db = FakeDB({EV: fall_doc()})
    fl = log(db)
    fl.checkin(EV, attempt=1, transcript="救命", reply="help", used_fallback=True, latency_s=6.1, llm_s=None,
               next_action="done")
    fl.alerted(EV, "asked for help", sent=True)
    parsed = event_from_doc(EV, db.docs[EV])
    e, cs = parsed["event"], parsed["checkins"]
    assert cs[0]["event_id"] == EV and cs[0]["reply"] == "help" and cs[0]["used_fallback"] is True
    assert e["alerted_at"] is not None
    assert M.what_they_said(e, cs).find("救命") >= 0
    assert any("Caregiver alerted" in s["text"] for s in parsed["steps"])
