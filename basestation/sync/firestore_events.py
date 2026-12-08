"""firestore_events.py: the voice server writes each check-in's result onto the fall's Firestore document.

WHAT THIS FILE DOES
    The ingest service (streaming/server/main.py) creates events/{boot-seq} when the watch reports a fall.
    The watch then runs the voice check-in with the voice server and passes that same id along
    (event_id=<boot>-<seq>). This file adds, to that one document:
        checkins   one entry per attempt: t, attempt, transcript, reply, used_fallback, latency_s, llm_s
                   (the shape basestation/dashboard/metrics.py expects)
        steps      the timeline lines the dashboard shows ("Voice check-in 1: heard ... -> ok", ...)
        alerted_at when the caregiver was sent a Telegram alert
        status     "false_alarm" (+ resolved_at) when the wearer said they're okay

    It only ever UPDATES the document, never creates it: creating is the ingest service's job, and its
    duplicate check relies on create() failing for an id that already exists. If the fall hasn't arrived
    yet (the watch was briefly offline), it retries for about a minute, then gives up with a log line.
    Writes run in a background thread, so the watch's spoken reply is never delayed by Firestore.

    Off when FIRESTORE_LOG=0, or when google-cloud-firestore isn't installed (local tests).
"""
from __future__ import annotations

import os
import re
import threading
import time
from datetime import datetime, timedelta, timezone

EVENT_ID_RE = re.compile(r"^[A-Za-z0-9]{1,16}-\d{1,10}$")   # boot_id-seq, as the ingest service names it
RETRY_EVERY_S = 5
RETRY_FOR_S = 60


def valid_event_id(event_id: str | None) -> bool:
    return bool(event_id) and bool(EVENT_ID_RE.match(event_id))


def _now() -> datetime:
    return datetime.now(timezone.utc)


class FallLog:
    """Adds check-in results to events/{event_id}. db: a firestore.Client (or a fake in tests)."""

    def __init__(self, db=None, background: bool = True, retry_every_s: float = RETRY_EVERY_S,
                 retry_for_s: float = RETRY_FOR_S):
        self._fs = None
        self.db = db
        self.background = background
        self.retry_every_s = retry_every_s
        self.retry_for_s = retry_for_s
        if db is None and os.environ.get("FIRESTORE_LOG", "1") != "0":
            try:
                from google.cloud import firestore   # imported here so tests and the laptop don't need it
                self._fs = firestore
                self.db = firestore.Client()
            except Exception as exc:                  # no package, or no Google credentials (laptop)
                print(f"Firestore log: OFF ({type(exc).__name__}: {exc})")
                self.db = None

    @property
    def enabled(self) -> bool:
        return self.db is not None

    # ------------------------------------------------------------------ what the voice server calls
    def checkin(self, event_id: str, *, attempt: int, transcript: str, reply: str, used_fallback: bool,
                latency_s: float, llm_s: float | None, next_action: str) -> None:
        """One check-in attempt finished. reply ok + done = the wearer is fine: a false alarm."""
        now = _now()
        entry = {"t": now, "attempt": attempt, "transcript": transcript, "reply": reply,
                 "used_fallback": used_fallback, "latency_s": round(latency_s, 2),
                 "llm_s": round(llm_s, 2) if llm_s else None}
        heard = f"heard “{transcript}”" if transcript else "heard nothing"
        steps = [f"Voice check-in {attempt}: {heard} → {reply}"]
        fields: dict = {}
        if reply == "ok" and next_action == "done":
            fields.update(status="false_alarm", resolved_at=now)
            steps.append("They said they're okay: marked as a false alarm")
        elif next_action == "retry":
            steps.append("Asking again")
        self._write(event_id, fields, steps, checkin=entry)

    def alerted(self, event_id: str, why: str, sent: bool, info: str = "") -> None:
        """The voice server tried to send the caregiver a Telegram alert."""
        if sent:
            self._write(event_id, {"alerted_at": _now()}, [f"Caregiver alerted on Telegram ({why})"])
        else:
            self._write(event_id, {}, [f"Telegram alert NOT sent ({why}; {info}): dashboard only"])

    # ------------------------------------------------------------------ writing
    def _write(self, event_id: str, fields: dict, steps: list[str], checkin: dict | None = None) -> None:
        if not self.enabled or not valid_event_id(event_id):
            return
        # Timestamps are taken now, in the caller's order (the writes themselves run in parallel threads);
        # 1 ms apart so lines from one call keep their order on the dashboard's timeline.
        now = _now()
        items = [{"t": now + timedelta(milliseconds=i), "text": s} for i, s in enumerate(steps)]
        if self.background:
            threading.Thread(target=self._write_now, args=(event_id, fields, items, checkin), daemon=True).start()
        else:
            self._write_now(event_id, fields, items, checkin)

    def _write_now(self, event_id: str, fields: dict, steps: list[dict], checkin: dict | None) -> bool:
        update = dict(fields)
        array_union = self._array_union
        update["steps"] = array_union(steps)
        if checkin is not None:
            update["checkins"] = array_union([checkin])
        ref = self.db.collection("events").document(event_id)
        deadline = time.monotonic() + self.retry_for_s
        while True:
            try:
                ref.update(update)                    # fails if the fall isn't there (yet): never creates it
                return True
            except Exception as exc:
                if not _is_not_found(exc) or time.monotonic() >= deadline:
                    print(f"  [firestore] events/{event_id}: not written ({type(exc).__name__}: {exc})")
                    return False
                time.sleep(self.retry_every_s)        # the ingest service hasn't stored the fall yet

    def _array_union(self, items: list):
        if self._fs is not None:
            return self._fs.ArrayUnion(items)
        if hasattr(self.db, "array_union"):            # the fake in tests
            return self.db.array_union(items)
        from google.cloud import firestore
        return firestore.ArrayUnion(items)


def _is_not_found(exc: Exception) -> bool:
    return type(exc).__name__ == "NotFound" or "404" in str(exc) or "No document to update" in str(exc)
