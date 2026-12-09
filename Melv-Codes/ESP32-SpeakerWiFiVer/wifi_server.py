"""HTTP Voice Check-In Server for ESP32-SpeakerWiFiVer (runs locally or on Railway).

Endpoints:
  GET  /health         -> {"status": "ok"}
  GET  /prompt/<name>  -> 16 kHz 16-bit mono PCM for 'question', 'ok', or 'alert' (EN + ZH)
                          ?lang=en|zh|ms|ta: only that language (the watch's setting), so it is shorter
  POST /checkin        -> accepts 16 kHz 16-bit mono PCM body from the ESP32 INMP441 mic,
                          runs Whisper STT -> Claude (or keyword backup) -> fixed rules ->
                          Supabase + Telegram alert if needed, and returns 16 kHz 16-bit mono
                          PCM spoken response with headers:
                              X-Reply: ok | help | none
                              X-Next:  done | retry
                          If the watch cuts the upload off (the wearer tapped I'M OK), the
                          check-in is dropped: no reply, no alert.
  POST /alert?device_id=&reason=&score=
                       -> Telegram alert to the caregiver without a voice reply, for the watch's
                          buttons: reason = help_button | no_answer | checkin_failed.
                          At most one per device every 30 s. Header X-Alert: sent | cooldown | not_sent

Usage (local laptop test, same Wi-Fi as ESP32):
    python Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py --port 8000

Usage (Railway):
    Start command: python Melv-Codes/ESP32-SpeakerWiFiVer/wifi_server.py
    (reads the PORT environment variable automatically)
"""

from __future__ import annotations

import argparse
import json
import os
import sys
import threading
import time
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

import numpy as np
import soundfile as sf

THIS_DIR = Path(__file__).resolve().parent
REPO_ROOT = THIS_DIR.parents[1]
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from basestation.alerts import telegram  # noqa: E402
from basestation.sync.firestore_events import FallLog, valid_event_id  # noqa: E402
from basestation.sync.uploader import Cloud, new_id, now_iso  # noqa: E402
from basestation.voice import listen, speak, understand  # noqa: E402
from basestation.voice.settings import dashboard_config, local_now, voice_config  # noqa: E402

AUDIO_RATE = 16_000
_pcm_cache: dict[str, bytes] = {}
_cloud: Cloud | None = None
_fall_log: FallLog | None = None    # check-in results onto the fall's Firestore document (events/{boot-seq})
_stt_lock = threading.Lock()
_prompt_lock = threading.Lock()

# POST /alert: why the watch is asking for help without a voice reply (text goes in the Telegram message)
ALERT_REASONS = {
    "help_button": "they tapped NEED HELP on the watch",
    "no_answer": "no answer on the watch within 30 s",
    "checkin_failed": "the voice check-in could not finish",
}
ALERT_COOLDOWN_S = 30               # one alert per device per 30 s (the URL is public: limits spam)
_last_alert: dict[str, float] = {}
_alert_lock = threading.Lock()


def _recently_alerted(device_id: str) -> bool:
    """True if this device's caregiver got an alert in the last ALERT_COOLDOWN_S."""
    with _alert_lock:
        return time.monotonic() - _last_alert.get(device_id, float("-inf")) < ALERT_COOLDOWN_S


def _mark_alerted(device_id: str) -> None:
    """Start the cooldown. Only after an alert really went out, so a failed one can be retried."""
    with _alert_lock:
        _last_alert[device_id] = time.monotonic()


def _resample_to_16k_mono_pcm16(data: np.ndarray, samplerate: int) -> bytes:
    audio = np.asarray(data, dtype=np.float32)
    if audio.ndim > 1:
        audio = audio.mean(axis=1)
    if samplerate != AUDIO_RATE and audio.size > 0:
        new_len = int(round((audio.size / float(samplerate)) * AUDIO_RATE))
        if new_len > 0:
            old_idx = np.linspace(0.0, 1.0, num=audio.size, endpoint=False)
            new_idx = np.linspace(0.0, 1.0, num=new_len, endpoint=False)
            audio = np.interp(new_idx, old_idx, audio).astype(np.float32)
    return (np.clip(audio, -1.0, 1.0) * 32767.0).astype("<i2").tobytes()


LANGS = ("en", "zh", "ms", "ta")   # the watch's language setting: English, Mandarin, Malay, Tamil


def request_lang(qs: dict) -> str:
    """The language the watch asked for (?lang=), or "" for none / unknown (then English + Mandarin, as before)."""
    lang = qs.get("lang", [""])[0].strip().lower()
    return lang if lang in LANGS else ""


def get_prompt_pcm(name: str, lang: str = "") -> bytes:
    """Return 16 kHz 16-bit mono PCM bytes for a scripted line: in one language if lang is given,
    otherwise EN + 0.3s pause + ZH."""
    key = f"{name}:{lang}"
    if key in _pcm_cache:
        return _pcm_cache[key]

    with _prompt_lock:
        if key in _pcm_cache:
            return _pcm_cache[key]

        lines = voice_config()["lines"]
        if name not in lines:
            return b""

        parts = []
        pause = np.zeros(int(AUDIO_RATE * 0.3), dtype="<i2").tobytes()
        langs = (lang,) if lang in lines[name] else ("en", "zh")
        for lang in langs:
            text = lines[name][lang]
            speak.prepare(text, lang)
            voice = speak._voice_for(lang)
            mp3_path = speak._cache_path(text, voice)
            if mp3_path.exists():
                data, sr = sf.read(str(mp3_path), dtype="float32")
                parts.append(_resample_to_16k_mono_pcm16(data, sr))
                parts.append(pause)

        pcm = b"".join(parts)
        _pcm_cache[key] = pcm
        return pcm


def _fall_event_id(qs: dict) -> str:
    """The fall's Firestore id (boot-seq) sent by watch firmware 1.2+; "" if missing or malformed."""
    event_id = qs.get("event_id", [""])[0]
    return event_id if valid_event_id(event_id) else ""


def send_caregiver_alert(why: str, heard: str, event_id: str, fall_event_id: str = "") -> bool:
    dash = dashboard_config()
    text = (
        f"⚠️ SilverGuard: possible fall at {local_now():%H:%M}, {why}."
        + (f" They said: “{heard}”." if heard else "")
        + f"\nPlease check on {dash['elder_name']}."
        + (f"\nDashboard: {dash['url']}" if dash.get("url") else "")
    )
    sent, info = telegram.send_alert(text)
    if _cloud is not None:
        _cloud.update("events", event_id, {"alerted_at": now_iso()})
        _cloud.step(
            event_id,
            "Caregiver alerted on Telegram" if sent else f"Telegram not sent ({info}); dashboard only",
        )
    if _fall_log is not None and fall_event_id:
        _fall_log.alerted(fall_event_id, why, sent, info)
    print(f"  [alert] {why} -> Telegram: {'SENT' if sent else info}")
    return sent


class WatchHandler(BaseHTTPRequestHandler):
    timeout = 60   # seconds a read may wait: a watch that vanishes mid-upload can't hold a thread forever

    def log_message(self, fmt: str, *args) -> None:
        print(f"[{datetime.now():%H:%M:%S}] {self.address_string()} {fmt % args}")

    def _send_bytes(self, code: int, body: bytes, content_type: str, extra_headers: dict[str, str] | None = None) -> None:
        self.send_response(code)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        if extra_headers:
            for k, v in extra_headers.items():
                self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self) -> None:
        parsed = urlparse(self.path)
        if parsed.path == "/health":
            self._send_bytes(200, json.dumps({"status": "ok"}).encode(), "application/json")
            return

        if parsed.path.startswith("/prompt/"):
            name = parsed.path.split("/prompt/", 1)[1].strip("/")
            pcm = get_prompt_pcm(name, request_lang(parse_qs(parsed.query)))
            if not pcm:
                self._send_bytes(404, b"unknown prompt", "text/plain")
                return
            self._send_bytes(200, pcm, "application/octet-stream")
            return

        self._send_bytes(404, b"not found", "text/plain")

    def _handle_alert(self, parsed) -> None:
        """POST /alert: the watch's buttons (or a failed check-in) ask for help without a voice reply."""
        qs = parse_qs(parsed.query)
        device_id = qs.get("device_id", ["watch-01"])[0][:40]
        reason = qs.get("reason", [""])[0]
        content_len = int(self.headers.get("Content-Length", "0") or 0)
        if content_len > 0:
            self.rfile.read(content_len)                      # no body expected: just drain it
        if reason not in ALERT_REASONS:
            self._send_bytes(400, f"reason must be one of {', '.join(ALERT_REASONS)}".encode(), "text/plain")
            return
        if _recently_alerted(device_id):
            print(f"  [alert] device={device_id} reason={reason}: skipped, already alerted in the last {ALERT_COOLDOWN_S} s")
            result = "cooldown"
        else:
            sent = send_caregiver_alert(ALERT_REASONS[reason], "", new_id(), _fall_event_id(qs))
            if sent:
                _mark_alerted(device_id)
            result = "sent" if sent else "not_sent"
            print(f"  [alert] device={device_id} reason={reason} -> {result}")
        self._send_bytes(200, json.dumps({"alert": result}).encode(), "application/json",
                         extra_headers={"X-Alert": result})

    def do_POST(self) -> None:
        parsed = urlparse(self.path)
        if parsed.path == "/alert":
            self._handle_alert(parsed)
            return
        if parsed.path != "/checkin":
            self._send_bytes(404, b"not found", "text/plain")
            return

        t0 = time.perf_counter()
        qs = parse_qs(parsed.query)
        device_id = qs.get("device_id", ["watch-01"])[0]
        attempt = int(qs.get("attempt", ["1"])[0])
        score = float(qs.get("score", ["0.0"])[0])
        fall_event_id = _fall_event_id(qs)
        want_lang = request_lang(qs)            # the watch's language: listen for it only, and answer in it

        content_len = int(self.headers.get("Content-Length", "0"))
        try:
            raw = self.rfile.read(content_len) if content_len > 0 else b""
        except OSError:                                       # connection reset or read timeout
            raw = b""
        if content_len > 0 and len(raw) < content_len:
            # The watch closed the upload early: the wearer tapped I'M OK (or the link dropped).
            # Classifying the cut-off audio could raise a false alarm, so drop this check-in.
            print(f"  [checkin] device={device_id} attempt={attempt} cut off by the watch after "
                  f"{len(raw)}/{content_len} bytes: dropped, no alert")
            return
        # Ensure even byte count for int16
        raw = raw[: len(raw) - (len(raw) % 2)]
        audio = np.frombuffer(raw, dtype="<i2").astype(np.float32) / 32768.0
        if audio.size:
            audio = audio - float(np.mean(audio))  # remove INMP441 DC offset so silence/speech RMS is accurate

        rms = float(np.sqrt(np.mean(np.square(audio)))) if audio.size else 0.0
        peak = float(np.max(np.abs(audio))) if audio.size else 0.0
        if listen.is_silent(audio):
            transcript, lang = "", ""
        else:
            cfg = voice_config()
            hint = cfg.get("stt_initial_prompts", {}).get(want_lang) or cfg["stt_initial_prompt"]
            with _stt_lock:
                segments, info = listen.load_model().transcribe(
                    audio,
                    language=want_lang or None,             # None: Whisper works out the language itself
                    vad_filter=True,
                    initial_prompt=hint,
                    condition_on_previous_text=False,
                    beam_size=1,
                    repetition_penalty=1.2,
                    no_repeat_ngram_size=3,
                )
                transcript = "".join(seg.text for seg in segments).strip()
                lang = info.language
            # Guard against Whisper repeating its initial_prompt in a loop on noisy audio
            if (transcript.count("救命, help me") >= 3 or transcript.count("I'm okay") >= 3
                    or (want_lang and len(hint) > 4 and transcript.count(hint[:12]) >= 3)):
                transcript = ""

        result = understand.classify(transcript, reason="fall")
        reply = result.reply
        max_attempts = 1 + int(voice_config()["retries"])

        # Fixed rules engine (LLM never decides the alert)
        if reply == "ok":
            next_action = "done"
            prompt_name = "ok"
        elif reply == "help":
            next_action = "done"
            prompt_name = "alert"
        elif attempt < max_attempts:
            next_action = "retry"
            prompt_name = "question"
        else:
            next_action = "done"
            prompt_name = "alert"

        # Log to Supabase & send Telegram alert if needed
        event_id = new_id()
        if _cloud is not None:
            _cloud.watch_last_data_at = now_iso()
            _cloud.insert("events", {
                "id": event_id, "t": now_iso(), "type": "fall",
                "detector": f"ESP32-SpeakerWiFiVer ({device_id}, score={score:.2f})",
                "status": "false_alarm" if reply == "ok" else "open",
                "resolved_at": now_iso() if reply == "ok" else None,
            })
            _cloud.insert("checkins", {
                "id": new_id(), "event_id": event_id, "t": now_iso(), "attempt": attempt,
                "transcript": transcript, "reply": reply, "used_fallback": result.used_fallback,
                "latency_s": round(time.perf_counter() - t0, 2), "llm_s": round(result.llm_s, 2) or None,
            })
            _cloud.step(event_id, f"Watch Wi-Fi check-in attempt {attempt}: heard “{transcript}” -> {reply}")

        # Firestore: onto the fall the watch reported (before the alert, so the timeline reads in order)
        if _fall_log is not None and fall_event_id:
            _fall_log.checkin(fall_event_id, attempt=attempt, transcript=transcript, reply=reply,
                              used_fallback=result.used_fallback, latency_s=time.perf_counter() - t0,
                              llm_s=result.llm_s, next_action=next_action)

        if prompt_name == "alert":
            why = "asked for help" if reply == "help" else "no reply to check-in"
            if send_caregiver_alert(why, transcript, event_id, fall_event_id):
                _mark_alerted(device_id)                       # a button /alert right after is a repeat

        response_pcm = get_prompt_pcm(prompt_name, want_lang)
        print(
            f"  [checkin] device={device_id} attempt={attempt} lang={want_lang or 'auto'} rms={rms:.4f} "
            f"peak={peak:.3f} heard={transcript!r} ({lang}) -> reply={reply} next={next_action} "
            f"({time.perf_counter() - t0:.1f}s)"
        )
        self._send_bytes(
            200,
            response_pcm,
            "application/octet-stream",
            extra_headers={"X-Reply": reply, "X-Next": next_action},
        )


def _warmup() -> None:
    """Pre-generate the TTS prompts and load Whisper, before the HTTP port is opened."""
    try:
        print("Warming up: pre-generating 16 kHz PCM prompts (question, ok, alert)...")
        speak.prepare_all_lines()
        for name in ("question", "ok", "alert"):
            for lang in ("",) + LANGS:                # "" = English + Mandarin (no ?lang=)
                pcm = get_prompt_pcm(name, lang)
                print(f"  prompt/{name}?lang={lang or '-'}: {len(pcm)} bytes ({len(pcm) / (AUDIO_RATE * 2):.1f} s)")
        print("Warming up: loading Whisper STT model...")
        with _stt_lock:
            listen.load_model()
        print("Warmup complete! Ready for check-ins.")
    except Exception as exc:
        print(f"Warmup warning: {exc}")


def main() -> None:
    global _cloud, _fall_log
    parser = argparse.ArgumentParser(description="SilverGuard Wi-Fi voice check-in server")
    parser.add_argument("--host", default="0.0.0.0", help="Bind address (default 0.0.0.0)")
    parser.add_argument("--port", type=int, default=int(os.environ.get("PORT", "8000")), help="Port (default 8000 or $PORT)")
    args = parser.parse_args()

    _cloud = Cloud()
    print("Online dashboard:", "ON (Supabase)" if _cloud.enabled else "OFF")
    _fall_log = FallLog()
    print("Firestore log:   ", "ON (check-in results onto events/{boot-seq})" if _fall_log.enabled else "OFF")
    print("Telegram alerts: ", "ON" if telegram.is_configured() else "OFF")

    # Warm up BEFORE opening the port. Cloud Run sends no requests until the port is open, and it
    # gives full CPU (startup boost) only until then: a background warm-up after the port opened
    # stalled for lack of CPU, and a check-in arriving mid-warm-up crashed on a half-made prompt.
    # Loading takes seconds; Cloud Run's default startup probe allows 240 s.
    t0 = time.perf_counter()
    _warmup()
    print(f"Warm-up took {time.perf_counter() - t0:.1f}s")

    server = ThreadingHTTPServer((args.host, args.port), WatchHandler)
    print(f"\nSilverGuard Wi-Fi Server listening on http://{args.host}:{args.port}")
    print("Waiting for ESP32-SpeakerWiFiVer check-ins (Ctrl+C to stop)...\n")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
        _cloud.close()


if __name__ == "__main__":
    main()
