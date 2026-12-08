"""The real watch detects a fall over USB → voice check-in on the WATCH's speaker + mic → Telegram alert.

    python -m basestation.voice.watch_bridge                 # finds the watch's COM port by itself
    python -m basestation.voice.watch_bridge --port COM5
    python -m basestation.voice.watch_bridge --manual        # press Enter to test a check-in, no fall needed
    python -m basestation.voice.watch_bridge --laptop-audio  # old firmware: laptop speaker + mic instead
    python -m basestation.voice.watch_bridge --host 172.20.10.13   # Waveshare watch over Wi-Fi (firmware/espwatch_prototype)

Test dashboard: opens http://localhost:8765/ by itself (current activity, activity log, fall banner,
every reply the LLM sorted). --no-browser keeps the tab closed, --no-dashboard turns it off.
Without a watch: python -m basestation.bridge_dashboard (made-up data).

Flow:  drop/fall the watch → firmware prints "FALL DETECTED" and pauses
       → watch speaker says "Are you okay?" → watch mic records the reply (streamed to the laptop)
       → Whisper + Claude sort it into ok / help / none
       → help or no reply: Telegram alert to the caregiver (+ dashboard rows if set up in .env)
       → sends 'r' so the watch resumes.
       Tapping I'M OK (or BOOT) on the watch at any point stops the check-in: no more talking, no alert
       (firmware/Esp32Watch_NewModel 0.8+; see esp32_audio.CANCELLED).

Safety: if the watch's audio fails mid check-in, the caregiver is still alerted (demo.handle_event),
and if the watch is unplugged, a Telegram message says so.

Firmware: Melv-Codes/ESP32-SpeakerUSBVer (INMP441 mic + MAX98357A speaker; wiring in its WIRING.md).
With --laptop-audio, firmware/silverguard_logger (v0.4) also works. Close the Arduino Serial Monitor
first — only one program can open the COM port.

This is a LAPTOP STAND-IN for the Railway server: the watch talks over the USB cable here.
On the real system the watch sends the event over Wi-Fi (Obj 1 / Obj 3).
"""

import argparse
import sys
import tempfile
import time
from pathlib import Path

import serial                                   # pip install pyserial
import soundfile as sf

from basestation.alerts import telegram
from basestation.bridge_dashboard import DEFAULT_PORT, Hub
from basestation.bridge_dashboard import start as start_dashboard
from basestation.sync.uploader import Cloud, now_iso
from basestation.voice import esp32_audio, listen, speak
from basestation.voice.demo import handle_event
from basestation.voice.settings import dashboard_config

FALL_MARKERS = ("FALL DETECTED", "# EVENT FALL")
CLOUD_VOICE_MARKER = "# voice: cloud"   # esp32W-models-upgraded 1.2+: the watch runs the check-in itself
DETECTOR_USB = "ESP32-SpeakerUSBVer v0.5 (USB)"
DETECTOR_WIFI = "espwatch_prototype v0.6 (Wi-Fi)"
DETECTOR = DETECTOR_USB


# ---------- route speak / listen through the watch's speaker + mic ----------

def _watch_play_file(path) -> None:
    data, samplerate = sf.read(str(path), dtype="float32")
    if not esp32_audio.play_audio(data, samplerate):
        raise RuntimeError("watch speaker playback failed")


def _watch_speak_offline(text: str, lang: str) -> None:
    """Offline backup voice (pyttsx3) rendered to a WAV, then played on the watch speaker."""
    import pyttsx3

    engine = pyttsx3.init()
    if lang == "zh":
        zh = [v for v in engine.getProperty("voices")
              if "chinese" in v.name.lower() or "zh" in v.id.lower()]
        if not zh:
            engine.stop()
            raise RuntimeError("no offline Chinese voice installed")
        engine.setProperty("voice", zh[0].id)
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tmp:
        tmp_path = Path(tmp.name)
    try:
        engine.save_to_file(text, str(tmp_path))
        engine.runAndWait()
        engine.stop()
        _watch_play_file(tmp_path)
    finally:
        tmp_path.unlink(missing_ok=True)


def _watch_record(seconds: float):
    audio = esp32_audio.record_audio(seconds, samplerate=listen.SAMPLE_RATE)
    if audio is None:
        raise RuntimeError("watch mic recording failed")
    return audio


def use_watch_audio() -> None:
    speak._play_file = _watch_play_file
    speak._speak_offline = _watch_speak_offline
    listen.record = _watch_record


# ---------- main loop ----------

def resume(ser: serial.Serial) -> None:
    ser.reset_input_buffer()                     # drop the alert lines repeated while we were talking
    ser.write(b"r")                              # tell the watch to resume detecting
    ser.flush()


def run_check_in(cloud: Cloud, ser: serial.Serial, source: str, hub: Hub) -> None:
    t0 = time.perf_counter()
    outcome = handle_event("fall", typed=False, cloud=cloud, detector=DETECTOR, source=source, report=hub.publish,
                           user_said_ok=esp32_audio.user_said_ok_on_watch)
    seconds = time.perf_counter() - t0
    print(f"\n[done] outcome={outcome}  (fall -> end of check-in: {seconds:.1f} s)")
    hub.publish("outcome", outcome=outcome, seconds=round(seconds, 2))
    resume(ser)
    hub.publish("resumed")


def main() -> None:
    parser = argparse.ArgumentParser(description="Watch over USB -> voice check-in -> Telegram alert")
    parser.add_argument("--port", default="auto", help="watch COM port, e.g. COM5 (default: auto-detect)")
    parser.add_argument("--host", help="watch IP or espwatch.local: connect over Wi-Fi instead of USB")
    parser.add_argument("--manual", action="store_true", help="press Enter to run a check-in instead of waiting for a fall")
    parser.add_argument("--laptop-audio", action="store_true", help="use the laptop speaker + mic (old v0.4 firmware)")
    parser.add_argument("--quiet", action="store_true", help="don't echo the watch's lines")
    parser.add_argument("--dashboard-port", type=int, default=DEFAULT_PORT,
                        help=f"port of the local test dashboard (default {DEFAULT_PORT})")
    parser.add_argument("--no-dashboard", action="store_true", help="don't start the local test dashboard")
    parser.add_argument("--no-browser", action="store_true", help="start the dashboard but don't open a browser tab")
    args = parser.parse_args()

    global DETECTOR
    if args.host:
        DETECTOR = DETECTOR_WIFI
        ser = esp32_audio.get_serial(f"tcp:{args.host}")
        if ser is None:
            sys.exit(f"Couldn't reach the watch at {args.host} over Wi-Fi.\n"
                     "1. Laptop and watch on the same hotspot.  2. Use the IP the watch prints on USB at boot.")
    else:
        ser = esp32_audio.get_serial(args.port)
        if ser is None:
            sys.exit("Couldn't open the watch's COM port.\n"
                     "1. Plug the watch in.  2. Close the Arduino Serial Monitor.  3. Try --port COMx.")
    if not args.laptop_audio:
        use_watch_audio()

    cloud = Cloud()
    hub = Hub()                                  # test dashboard events, also saved to data/raw/bridge_sessions/
    print("Watch:            ", ser.port, "(laptop speaker + mic)" if args.laptop_audio else "(watch speaker + mic)")
    print("Telegram alerts:  ", "ON" if telegram.is_configured() else "OFF (see basestation/alerts/telegram.py)")
    print("Online dashboard: ", "ON (Supabase)" if cloud.enabled else "OFF")
    if args.no_dashboard:
        print("Test dashboard:    OFF (--no-dashboard)")
    else:
        try:
            url = start_dashboard(hub, port=args.dashboard_port, open_browser=not args.no_browser)
            print("Test dashboard:   ", url, "(this computer only)")
        except OSError as e:                     # e.g. port taken: the bridge itself must still run
            print(f"Test dashboard:    OFF (couldn't use port {args.dashboard_port}: {e}). Try --dashboard-port 8766")
    hub.publish("bridge", link=ser.port, audio="laptop speaker + mic" if args.laptop_audio else "watch speaker + mic",
                telegram=telegram.is_configured(), cloud=cloud.enabled,
                mode="manual" if args.manual else "listening", detector=DETECTOR)
    print("Getting ready: spoken lines + speech-to-text model (first run downloads it)...")
    speak.prepare_all_lines()
    listen.load_model()
    resume(ser)                                  # in case the watch is still paused from an earlier fall

    try:
        if args.manual:
            print("\nManual mode. Press Enter to run a check-in on the watch, or type 'quit'.")
            while input("\n> ").strip().lower() not in ("quit", "exit", "q"):
                run_check_in(cloud, ser, source="triggered manually over USB", hub=hub)
        else:
            print(f"\nListening to the watch on {ser.port}. Make it fall (Ctrl+C to stop).\n")
            # esp32W-models-upgraded 1.2+ runs the check-in itself with the Cloud Run voice server and says
            # so with "# voice: cloud" lines; then this bridge only watches (it must not talk over the watch).
            watch_runs_voice = False
            last_cloud_note = 0.0
            while True:
                line = ser.readline().decode("utf-8", errors="replace").strip()
                if not line:
                    continue
                cloud.watch_last_data_at = now_iso()  # dashboard: watch is connected
                hub.watch_line(line)
                if not args.quiet:
                    print(f"  watch | {line}")
                if line.startswith(CLOUD_VOICE_MARKER) and not watch_runs_voice:
                    watch_runs_voice = True
                    print("\n>>> This watch runs the voice check-in with the cloud voice server: "
                          "the laptop only watches.\n")
                if watch_runs_voice and any(m in line for m in FALL_MARKERS):
                    if time.monotonic() - last_cloud_note > 60:   # the fall line repeats every second
                        last_cloud_note = time.monotonic()
                        print("\n>>> Fall detected: the watch is running the check-in with the cloud voice server\n")
                    continue
                if any(m in line for m in FALL_MARKERS):
                    print("\n>>> Fall detected by the watch - starting the voice check-in\n")
                    run_check_in(cloud, ser, source="detected by the watch", hub=hub)
                    print("Watch resumed. Make it fall again, or Ctrl+C to stop.\n")
    except KeyboardInterrupt:
        pass
    except serial.SerialException as e:
        print(f"\nLost the watch ({e}). " +
              ("Is it switched on and on the hotspot?" if args.host else "Was the cable unplugged?"))
        hub.publish("watch_lost", error=str(e))
        sent, info = telegram.send_alert(
            f"⚠️ SilverGuard: lost connection to {dashboard_config()['elder_name']}'s watch. "
            "Falls are NOT being detected until it is reconnected.")
        hub.publish("telegram", sent=sent, info=info, why="lost the watch")
        print("Caregiver told on Telegram." if sent else f"Telegram NOT sent: {info}.")
    finally:
        esp32_audio.close_serial()
        cloud.close()
        hub.close()


if __name__ == "__main__":
    main()
