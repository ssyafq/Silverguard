"""SilverGuard recorder (laptop side). Connects to the watch running firmware/silverguard-recorder over Wi-Fi.

    .venv/Scripts/python.exe -m evaluation.recorder                       (watch at silverguard.local)
    .venv/Scripts/python.exe -m evaluation.recorder --host 192.168.43.12  (the IP shown on the watch's setup screen)

Opens the dashboard at http://localhost:8766/. Saves to data/raw/own_recordings/<today>/ and copies every finished
file to Google Drive (found automatically, or --backup DIR; --no-backup to turn it off). Stops Windows sleeping
while it runs. Ctrl+C to stop.
"""

from __future__ import annotations

import argparse
import time
import webbrowser
from datetime import date
from pathlib import Path

from evaluation.recorder import server, system
from evaluation.recorder.link import Link
from evaluation.recorder.make_firmware_files import load_protocol, protocol_hash
from evaluation.recorder.session import Session

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "data" / "raw" / "own_recordings"


def main() -> None:
    ap = argparse.ArgumentParser(description="SilverGuard recorder: watch -> laptop over Wi-Fi")
    ap.add_argument("--host", default="silverguard.local", help="watch address (default silverguard.local)")
    ap.add_argument("--port", type=int, default=3333)
    ap.add_argument("--out", type=Path, default=DATA, help=f"data folder (default {DATA})")
    ap.add_argument("--backup", type=Path, help="backup folder (default: Google Drive / SilverGuard recordings)")
    ap.add_argument("--no-backup", action="store_true")
    ap.add_argument("--http", type=int, default=8766, help="dashboard port")
    ap.add_argument("--no-browser", action="store_true")
    args = ap.parse_args()

    protocol = load_protocol()
    day_dir = args.out / date.today().isoformat()

    target = None
    if not args.no_backup:
        target = args.backup
        if target is None:
            drive = system.find_drive_folder()
            target = drive / "SilverGuard recordings" if drive else None
    backup = system.Backup(args.out, target)
    backup.start()

    link: Link | None = None
    session = Session(day_dir, protocol, send=lambda cmd: link.send(cmd) if link else False, backup=backup.push)
    link = Link(args.host, args.port, on_line=session.feed, on_note=lambda s: (print(f"[link] {s}"), session.note(s)))

    def state() -> dict:
        snap = session.snapshot()
        snap["link"] = {"connected": link.connected, "host": args.host, "address": link.address,
                        "connections": link.connections, "last_error": link.last_error, "bytes_in": link.bytes_in}
        snap["backup"] = {"target": str(target) if target else None, "copied": backup.copied,
                          "last_error": backup.last_error}
        return snap

    def command(cmd: str) -> bool:
        session.note(f"dashboard command {cmd}")
        return link.send("!" + cmd)

    _, url = server.start(state, command, session.set_note, port=args.http)
    awake = system.keep_awake(True)
    link.start()

    print(f"SilverGuard recorder, protocol {protocol_hash(protocol)}")
    print(f"  watch      {args.host}:{args.port}")
    print(f"  saving to  {day_dir}")
    print(f"  backup     {target or 'OFF (no Google Drive found; use --backup DIR)'}")
    print(f"  dashboard  {url}")
    print(f"  sleep      {'kept awake while this runs' if awake else 'NOT prevented: turn off sleep in Windows settings'}")
    print("Ctrl+C to stop.")
    if not args.no_browser:
        webbrowser.open(url)
    try:
        while True:
            time.sleep(60)
            if session.raw_path:
                backup.push(session.raw_path)           # the raw log, once a minute
    except KeyboardInterrupt:
        print("\nStopping...")
    finally:
        link.stop()
        session.close()
        backup.flush_and_stop()
        system.keep_awake(False)
        print(f"Saved in {day_dir}" + (f", backed up to {target}" if target else ""))


if __name__ == "__main__":
    main()
