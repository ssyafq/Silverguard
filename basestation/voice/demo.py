"""Demo: type an event (e.g. "fall") and the voice check-in runs.

    python -m basestation.voice.demo            # speak your reply into the mic
    python -m basestation.voice.demo --typed    # type your reply instead (no mic needed)

If set up in .env, it also:
  * writes the event, each check-in and each step to the online database → shows on the dashboard
  * sends the caregiver alert to Telegram
Without those keys it still works, locally only.

The retry/alert logic below is a SIMPLE STAND-IN for the real rules engine (Obj 3,
basestation/rules/). The LLM never decides the alert — these fixed rules do:
    ok   → no alert
    help → alert straight away
    none → ask once more; still none → alert
    I'M OK tapped on the watch (any time) → stop talking, no alert
Alerts go to a teammate's phone. Nothing is ever sent to emergency services.
"""

import argparse
import time
from datetime import datetime

from basestation.alerts import telegram
from basestation.sync.uploader import Cloud, new_id, now_iso
from basestation.voice import speak
from basestation.voice.checkin import check_in
from basestation.voice.esp32_audio import CheckInCancelled
from basestation.voice.settings import dashboard_config, voice_config

TITLES = {"fall": "Possible fall", "inactivity": "Long inactivity"}


def _no_report(kind: str, **data) -> None:
    pass


def _never() -> bool:
    return False


def handle_event(reason: str, typed: bool, cloud: Cloud, detector: str = "typed demo",
                 source: str = "typed in the demo", report=_no_report, user_said_ok=_never) -> str:
    """report(kind, **data) is told each step (the watch_bridge test dashboard uses it):
    checkin_start, attempt, llm (one per reply, whatever it was sorted as), checkin_error, telegram,
    watch_ok (I'M OK tapped on the watch).

    user_said_ok() is asked right before any alert: True = the user tapped I'M OK on the watch
    (watch_bridge passes esp32_audio.user_said_ok_on_watch). A tap while the watch is talking or
    listening arrives sooner, as CheckInCancelled from the audio functions."""
    title = TITLES.get(reason, reason.capitalize())
    event_id = new_id()
    cloud.insert("events", {"id": event_id, "t": now_iso(), "type": reason, "detector": detector, "status": "open"})
    cloud.step(event_id, f"{title} reported ({source})")
    report("checkin_start", reason=reason, source=source)
    try:
        return _run_check_in(reason, typed, cloud, event_id, title, report, user_said_ok)
    except CheckInCancelled:
        return watch_ok(cloud, event_id, reason, report)


def watch_ok(cloud: Cloud, event_id: str, reason: str, report=_no_report) -> str:
    cloud.update("events", event_id, {"status": "false_alarm" if reason == "fall" else "resolved",
                                      "resolved_at": now_iso()})
    cloud.step(event_id, "They tapped I'M OK on the watch: check-in stopped, no alert")
    report("watch_ok")
    print("[rules] I'M OK tapped on the watch → check-in stopped, no alert.")
    return "no_alert_watch_ok"


def _run_check_in(reason, typed, cloud, event_id, title, report, user_said_ok) -> str:
    cfg = voice_config()
    max_attempts = 1 + int(cfg["retries"])
    budget_s = float(cfg["check_in_total_timeout_s"])
    start = time.perf_counter()

    def escalate(why: str, heard: str) -> str:
        if user_said_ok():                       # tapped while Whisper / Claude were working
            return watch_ok(cloud, event_id, reason, report)
        return alert(cloud, event_id, title, why, heard, report)

    for attempt in range(1, max_attempts + 1):
        print(f"\n[check-in] reason={reason} attempt={attempt}")
        cloud.step(event_id, "Base station asked “Are you okay?”" if attempt == 1 else "No clear reply, asked again")
        report("attempt", attempt=attempt)
        try:
            rec = check_in(reason, attempt, typed=typed)
        except CheckInCancelled:
            raise
        except Exception as e:                   # e.g. the watch's mic dropped out over USB
            print(f"[check-in] FAILED: {e}")
            report("checkin_error", attempt=attempt, error=str(e))
            return escalate("the voice check-in failed", "")
        report("llm", **{k: rec[k] for k in ("attempt", "transcript", "language", "reply", "used_fallback",
                                             "fallback_reason", "stt_s", "llm_s", "total_s", "mode")})
        cloud.insert("checkins", {
            "id": new_id(), "event_id": event_id, "t": now_iso(), "attempt": attempt,
            "transcript": rec["transcript"], "reply": rec["reply"], "used_fallback": rec["used_fallback"],
            "latency_s": rec["total_s"], "llm_s": rec["llm_s"] or None,
        })
        heard = rec["transcript"]
        cloud.step(event_id, f"Heard “{heard}” → {rec['reply']}" if heard else "No reply heard")

        if rec["reply"] == "ok":
            speak.say_line("ok")
            cloud.update("events", event_id, {"status": "false_alarm" if reason == "fall" else "resolved",
                                              "resolved_at": now_iso()})
            cloud.step(event_id, "No alert: they said they're OK")
            print("[rules] User says they are OK → no alert.")
            return "no_alert"
        if rec["reply"] == "help":
            return escalate("asked for help", heard)

        elapsed = time.perf_counter() - start
        if attempt >= max_attempts or elapsed >= budget_s:
            break
        print(f"[rules] No clear reply ({elapsed:.0f}s used of {budget_s:.0f}s) → asking again.")

    return escalate("no reply to check-in", "")


def alert(cloud: Cloud, event_id: str, title: str, why: str, heard: str, report=_no_report) -> str:
    dash = dashboard_config()
    text = (f"⚠️ SilverGuard: {title.lower()} at {datetime.now():%H:%M}, {why}."
            + (f" They said: “{heard}”." if heard else "")
            + f"\nPlease check on {dash['elder_name']}."
            + (f"\nDashboard: {dash['url']}" if dash.get("url") else ""))
    sent, info = telegram.send_alert(text)       # Telegram first: the spoken line takes seconds
    report("telegram", sent=sent, info=info, why=why)
    try:
        speak.say_line("alert")
    except CheckInCancelled:                     # tapped during the "help is coming" line: already sent
        cloud.step(event_id, "They tapped I'M OK on the watch after the alert was sent")
        print("[rules] I'M OK tapped after the alert was sent; the caregiver was already told.")
    cloud.update("events", event_id, {"alerted_at": now_iso()})
    cloud.step(event_id, "Caregiver alerted on Telegram" if sent else f"Telegram alert not sent ({info}); dashboard only")
    print(f"[rules] {why} → ALERT. " + ("Telegram message sent." if sent else f"Telegram NOT sent: {info}."))
    return {"asked for help": "alert_help", "the voice check-in failed": "alert_checkin_failed"}.get(why, "alert_no_reply")


def main() -> None:
    parser = argparse.ArgumentParser(description="SilverGuard voice check-in demo")
    parser.add_argument("--typed", action="store_true", help="type the reply instead of using the mic")
    args = parser.parse_args()

    cloud = Cloud()
    print("Online dashboard:", "ON (Supabase)" if cloud.enabled else "OFF (add SUPABASE_URL + SUPABASE_SECRET_KEY to .env)")
    print("Telegram alerts: ", "ON" if telegram.is_configured() else "OFF (see basestation/alerts/telegram.py)")

    print("Getting ready: making the spoken lines (needs internet the first time)...")
    speak.prepare_all_lines()
    if not args.typed:
        print("Loading the speech-to-text model (first run downloads it, ~0.5 GB for 'small')...")
        from basestation.voice import listen
        listen.load_model()

    print("\nReady. Press Enter to simulate a fall, type another event (e.g. 'inactivity'), or 'quit'.")
    try:
        while True:
            event = input("\nevent [fall]> ").strip().lower() or "fall"   # empty Enter = fall
            if event in ("quit", "exit", "q"):
                break
            outcome = handle_event(event, typed=args.typed, cloud=cloud)
            print(f"[done] outcome={outcome}")
    finally:
        cloud.close()


if __name__ == "__main__":
    main()
