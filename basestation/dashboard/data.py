"""Where the dashboard's data comes from: built-in sample data, or the Firestore database.

Both give the same shape (see metrics.py), so the page code doesn't care which one is used.

Firestore layout (written by the ingest service, streaming/server/main.py):
    devices/{device_id}                         live state: state, since, last_seen, boot_id, ...
    devices/{device_id}/transitions/{boot-seq}  one document per activity change (state, received_at)
    events/{boot-seq}                           one document per fall (t, confidence, peak_g, status, ...)
                                                + from the voice server: checkins[], steps[], alerted_at
"""

from __future__ import annotations

from datetime import datetime, timedelta, timezone

import pandas as pd

from basestation.dashboard import sample_data

# Watch activity state → dashboard label (metrics.LABELS). still/moving is the current
# 2-class model; the other names are the 4-level 30 s activity model, for when it streams.
STATE_TO_LABEL = {
    "still": "resting", "moving": "light",
    "sleep": "sleeping", "sedentary": "resting", "light": "light", "mvpa": "active", "active": "active",
}
# When the watch powers off we don't know exactly when; a run that is followed by a reboot
# (or is the last one we have) is only drawn up to this long after the last sign of life.
UNSEEN_TAIL = timedelta(minutes=5)


def _ts(value):
    """Database value (text or datetime) → timezone-aware UTC datetime (or None)."""
    if not value:
        return None
    t = pd.Timestamp(value)
    t = t.tz_localize("UTC") if t.tzinfo is None else t.tz_convert("UTC")
    return t.to_pydatetime()


class SampleSource:
    """Made-up data kept in memory. Buttons change it for this browser session only."""

    is_sample = True

    def __init__(self, offset_h: float):
        self.data = sample_data.build(offset_h=offset_h)

    def load(self) -> dict:
        return self.data

    def _event(self, event_id):
        return next(e for e in self.data["events"] if e["id"] == event_id)

    def acknowledge(self, event_id) -> None:
        e = self._event(event_id)
        e["status"], e["acknowledged_at"] = "acknowledged", datetime.now(timezone.utc)

    def resolve(self, event_id) -> None:
        e = self._event(event_id)
        e["status"], e["resolved_at"] = "resolved", datetime.now(timezone.utc)

    # demo switches, to show the "can't see" states without unplugging anything
    def simulate(self, base_offline: bool, watch_offline: bool) -> None:
        now = datetime.now(timezone.utc)
        st = self.data["status"]
        st["base_station_seen_at"] = now - timedelta(minutes=17) if base_offline else now - timedelta(seconds=8)
        st["watch_last_data_at"] = now - timedelta(minutes=9) if watch_offline else now - timedelta(seconds=32)


# ── Firestore rows → dashboard shape (plain functions, unit-tested) ──────────

def transitions_to_minutes(transitions: list[dict], device: dict, now: datetime) -> pd.DataFrame:
    """Activity changes → one row per minute (minute, label, enmo_mg), like the sample data.

    A state lasts until the next change from the same power-on. If the watch rebooted (new
    boot_id), or this is the newest change, it lasts until the watch was last seen, but never
    more than UNSEEN_TAIL past what we can confirm, so a watch that was off shows as a gap.
    """
    rows = sorted((t for t in transitions if t.get("received_at") and t.get("state") in STATE_TO_LABEL),
                  key=lambda t: t["received_at"])
    last_seen = _ts(device.get("last_seen"))
    minutes: dict[datetime, str] = {}
    for i, tr in enumerate(rows):
        start = _ts(tr["received_at"])
        nxt = rows[i + 1] if i + 1 < len(rows) else None
        if nxt and nxt.get("boot_id") == tr.get("boot_id"):
            end = _ts(nxt["received_at"])
        else:
            # newest change of this power-on: alive at least until last_seen if it's still the same boot
            alive_until = last_seen if (nxt is None and last_seen and device.get("boot_id") == tr.get("boot_id")) else start
            end = max(start, alive_until) + UNSEEN_TAIL
            if nxt:                                   # the next power-on started at received_at - uptime
                boot_at = _ts(nxt["received_at"]) - timedelta(milliseconds=int(nxt.get("uptime_ms") or 0))
                end = min(end, max(start, boot_at))
            end = min(end, now)
        m = start.replace(second=0, microsecond=0)
        label = STATE_TO_LABEL[tr["state"]]
        while m < end:
            minutes[m] = label
            m += timedelta(minutes=1)
    df = pd.DataFrame([(m, lab, None) for m, lab in sorted(minutes.items())],
                      columns=["minute", "label", "enmo_mg"])
    if not df.empty:
        df["minute"] = pd.to_datetime(df["minute"], utc=True)
    return df


def event_from_doc(doc_id: str, d: dict) -> dict:
    """A Firestore events/{id} document → the event dict metrics.py expects."""
    steps = []
    if d.get("type") == "fall":
        bits = [f"score {d['confidence']:.2f}" if d.get("confidence") is not None else None,
                f"peak {d['peak_g']:.1f} g" if d.get("peak_g") is not None else None,
                f"wrist turn {d['turn_deg']:.0f}°" if (d.get("turn_deg") or -1) >= 0 else None]
        detail = " · ".join(b for b in bits if b)
        steps.append({"event_id": doc_id, "t": _ts(d.get("t")),
                      "text": f"Fall detected on the watch{f' ({detail})' if detail else ''}"})
    for s in d.get("steps") or []:                   # added by the dashboard buttons and the voice server
        steps.append({"event_id": doc_id, "t": _ts(s.get("t")), "text": s.get("text", "")})
    checkins = [{"event_id": doc_id, "t": _ts(c.get("t")), "attempt": c.get("attempt"),
                 "transcript": c.get("transcript", ""), "reply": c.get("reply"),
                 "used_fallback": bool(c.get("used_fallback")), "latency_s": c.get("latency_s"),
                 "llm_s": c.get("llm_s")}
                for c in d.get("checkins") or []]     # added by the voice server (basestation/sync/firestore_events.py)
    event = {
        "id": doc_id, "t": _ts(d.get("t") or d.get("received_at")), "type": d.get("type", "fall"),
        "status": d.get("status", "open"), "confidence": d.get("confidence"), "detector": d.get("detector"),
        "duration_min": d.get("duration_min"), "snippet": d.get("snippet"),
        "alerted_at": _ts(d.get("alerted_at")), "acknowledged_at": _ts(d.get("acknowledged_at")),
        "resolved_at": _ts(d.get("resolved_at")),
    }
    return {"event": event, "steps": steps, "checkins": checkins}


class FirestoreSource:
    """Reads one watch's data from Firestore and, for the two buttons, updates events."""

    is_sample = False

    def __init__(self, project: str, device_id: str):
        from google.cloud import firestore      # imported here so sample mode and tests don't need it
        self._fs = firestore
        self.db = firestore.Client(project=project)
        self.device_id = device_id

    def load(self) -> dict:
        now = datetime.now(timezone.utc)
        dev_ref = self.db.collection("devices").document(self.device_id)
        snap = dev_ref.get(timeout=8)
        device = snap.to_dict() if snap.exists else {}

        # The cloud side is always on, and we just reached it, so "base station" = now.
        status = {"base_station_seen_at": now, "watch_last_data_at": _ts(device.get("last_seen")),
                  "battery_pct": device.get("battery_pct")}

        q = self.db.collection("events").order_by("t", direction=self._fs.Query.DESCENDING).limit(100)
        events, steps, checkins = [], [], []
        for doc in q.stream(timeout=8):
            d = doc.to_dict()
            if d.get("device_id", self.device_id) != self.device_id:
                continue
            parsed = event_from_doc(doc.id, d)
            events.append(parsed["event"])
            steps += parsed["steps"]
            checkins += parsed["checkins"]

        # 8 days back: the 7-day numbers need the state that was already running at the start.
        tq = (dev_ref.collection("transitions")
              .where(filter=self._fs.FieldFilter("received_at", ">=", now - timedelta(days=8)))
              .order_by("received_at"))
        transitions = [t.to_dict() for t in tq.stream(timeout=8)]

        return {"status": status, "events": events, "checkins": checkins, "steps": steps,
                "activity": transitions_to_minutes(transitions, device, now)}

    def _update(self, event_id, fields: dict, text: str) -> None:
        now = datetime.now(timezone.utc)
        self.db.collection("events").document(event_id).update(
            {**fields, "steps": self._fs.ArrayUnion([{"t": now, "text": text}])})

    def acknowledge(self, event_id) -> None:
        now = datetime.now(timezone.utc)
        self._update(event_id, {"status": "acknowledged", "acknowledged_at": now}, "Caregiver pressed “I'm on it”")

    def resolve(self, event_id) -> None:
        now = datetime.now(timezone.utc)
        self._update(event_id, {"status": "resolved", "resolved_at": now}, "Caregiver marked it resolved")
