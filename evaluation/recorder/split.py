"""Rebuild the trial files and log.csv from a raw session log (if the recorder crashed, or the splitting changed).

    .venv/Scripts/python.exe -m evaluation.recorder.split data/raw/own_recordings/2026-12-09/session_101500.log

Writes into <log folder>/resplit_<log name>/ (never over the live files). KEEP / REDO, tags and fall answers come
from the markers in the log; dashboard notes don't (they live in the original log.csv only).
"""

from __future__ import annotations

import argparse
from pathlib import Path

from evaluation.recorder.make_firmware_files import load_protocol
from evaluation.recorder.session import Session


def resplit(log_path: Path, out_dir: Path | None = None) -> Session:
    out_dir = out_dir or log_path.parent / f"resplit_{log_path.stem}"
    session = Session(out_dir, load_protocol(), raw_log=False)
    with open(log_path, encoding="utf-8", errors="replace") as f:
        for line in f:
            session.feed(line, write_raw=False)
    session.close()
    return session


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("log", type=Path)
    ap.add_argument("--out", type=Path)
    args = ap.parse_args()
    s = resplit(args.log, args.out)
    print(f"{len(s.log.rows)} trial(s) -> {s.out_dir}")


if __name__ == "__main__":
    main()
