"""Try the bridge test dashboard without a watch: plays made-up watch lines and check-ins.

    python -m basestation.bridge_dashboard            # demo data, opens http://localhost:8765/
    python -m basestation.bridge_dashboard --fast     # a fall every ~25 s instead of ~60 s

For the real thing, just run the bridge: python -m basestation.voice.watch_bridge
(the dashboard starts with it).
"""

import argparse
import random
import time

from basestation.bridge_dashboard.server import DEFAULT_PORT, Hub, start

# (transcript, label, used_fallback, fallback_reason): what the LLM might pick up
REPLIES = [
    ("Yes I'm okay, just dropped my watch", "ok", False, ""),
    ("我没事", "ok", False, ""),
    ("help me, my leg hurts", "help", False, ""),
    ("", "none", False, ""),
    ("can, can, no need lah", "ok", True, "LLM timed out"),
    ("uh... hmm", "none", False, ""),
]


def main() -> None:
    parser = argparse.ArgumentParser(description="Bridge test dashboard with made-up data")
    parser.add_argument("--port", type=int, default=DEFAULT_PORT)
    parser.add_argument("--fast", action="store_true", help="falls come more often")
    parser.add_argument("--no-browser", action="store_true")
    args = parser.parse_args()

    hub = Hub(log_dir=None)                       # demo data isn't worth keeping
    url = start(hub, port=args.port, open_browser=not args.no_browser)
    print(f"Demo dashboard: {url}  (made-up data, Ctrl+C to stop)")
    hub.publish("bridge", link="DEMO", audio="watch speaker + mic", telegram=False, cloud=False,
                mode="listening", detector="demo")

    rng = random.Random(7)
    t0 = time.time()
    level = 1
    moving = False
    next_fall = 25 if args.fast else 45
    reply_i = 0
    try:
        while True:
            up = time.time() - t0
            # still / moving changes now and then
            if rng.random() < 0.15:
                moving = not moving
                hub.watch_line(f"[{up:8.1f} s]  Activity: {'Moving' if moving else 'Still':<7} | "
                               f"peak {rng.uniform(1.1, 1.9) if moving else rng.uniform(0.98, 1.05):5.2f} g | fall check: -")
            # a 30 s activity level, sped up to every ~6 s
            if int(up) % 6 == 0:
                level = max(1, min(3, level + rng.choice([-1, 0, 0, 1])))   # no Sleeping: like the watch's SHOW_SLEEP 0
                p = [rng.uniform(0, 0.2) for _ in range(4)]
                p[level] += 1.5
                s = sum(p)
                p = [x / s for x in p]
                p[1] += p[0]
                p[0] = 0.0
                names = ["Sleeping", "Resting", "Light activity", "Active"]
                hub.watch_line(f"  Model: {names[level]} {p[level]:.2f} (sleeping {p[0]:.2f}, resting {p[1]:.2f}, "
                               f"light {p[2]:.2f}, active {p[3]:.2f}), 12.3 ms on core 0")
                hub.watch_line(f"# status: sent=100 dropped=0 read_errors=0 falls=0 max_model_us=900 "
                               f"activity_windows=1 activity_skipped=0 activity_max_ms=12.3 batt={max(5, 90 - int(up) // 30)}%")
            # a rejected bump now and then
            if rng.random() < 0.04:
                hub.watch_line(f"[{up:8.1f} s]  Activity: Moving  | peak  3.40 g | fall check: score 0.41 (alarm at 0.23) "
                               "-> possible fall, checking wrist position for 2.5 s...")
                hub.watch_line("             -> NOT a fall: wrist only turned 8 deg (needs > 20). Probably a hit / clap / tap. (lowest 0.93 g before)")
            # a fall and a check-in
            if up >= next_fall:
                next_fall = up + (25 if args.fast else 60)
                demo_fall(hub, REPLIES[reply_i % len(REPLIES)], REPLIES[(reply_i + 1) % len(REPLIES)])
                reply_i += 1
            time.sleep(1)
    except KeyboardInterrupt:
        pass


def demo_fall(hub: Hub, reply, retry_reply) -> None:
    hub.watch_line("[  60.0 s]  Activity: Moving  | peak  4.12 g | fall check: score 0.93 (alarm at 0.23) "
                   "-> possible fall, checking wrist position for 2.5 s...")
    time.sleep(2.5)
    hub.watch_line("ALERT ALERT ALERT ALERT ALERT ALERT ALERT FALL DETECTEDDD!!!")
    hub.watch_line("Fall score 0.93, peak 4.12 g, wrist turned 64 deg, lowest 0.41 g in the 1 s before the impact.")
    t = time.perf_counter()
    hub.publish("checkin_start", reason="fall", source="detected by the watch")
    attempts = [reply] if reply[1] != "none" else [reply, retry_reply]
    for n, (text, label, fb, why) in enumerate(attempts, start=1):
        hub.publish("attempt", attempt=n)
        time.sleep(3)
        hub.publish("llm", attempt=n, transcript=text, language="zh" if text == "我没事" else ("en" if text else ""),
                    reply=label, used_fallback=fb, fallback_reason=why, stt_s=1.2 if text else 0.0,
                    llm_s=0.0 if not text else (0.1 if fb else 1.4), total_s=9.8, mode="voice")
        if label != "none":
            break
    final = attempts[-1][1]
    if final != "ok":
        hub.publish("telegram", sent=False, info="Telegram is off in the demo")
    outcome = {"ok": "no_alert", "help": "alert_help"}.get(final, "alert_no_reply")
    hub.publish("outcome", outcome=outcome, seconds=time.perf_counter() - t)
    hub.publish("resumed")


if __name__ == "__main__":
    main()
