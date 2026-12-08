"""Laptop helpers: keep Windows awake while recording, and copy finished files to a backup folder (Google Drive)."""

from __future__ import annotations

import os
import queue
import shutil
import sys
import threading
from pathlib import Path


def keep_awake(on: bool) -> bool:
    """Stop Windows sleeping (screen may still turn off) while the recorder runs. True if it worked."""
    if sys.platform != "win32":
        return False
    import ctypes
    ES_CONTINUOUS, ES_SYSTEM_REQUIRED = 0x80000000, 0x00000001
    flags = ES_CONTINUOUS | (ES_SYSTEM_REQUIRED if on else 0)
    return bool(ctypes.windll.kernel32.SetThreadExecutionState(flags))


def find_drive_folder() -> Path | None:
    """Google Drive for desktop's 'My Drive', if it's installed."""
    candidates = [Path(f"{d}:/My Drive") for d in "GHIJKLMNOPQRSTUVWXYZ"]
    home = Path(os.path.expanduser("~"))
    candidates += [home / "Google Drive" / "My Drive", home / "Google Drive", home / "My Drive"]
    for c in candidates:
        try:
            if c.is_dir():
                return c
        except OSError:
            continue
    return None


class Backup(threading.Thread):
    """Copies files under `root` to the same relative place under `target`, in the background.
    push(path) any number of times; each file is copied once per push (the latest version)."""

    def __init__(self, root: Path, target: Path | None):
        super().__init__(daemon=True, name="backup")
        self.root, self.target = Path(root), Path(target) if target else None
        self.q: queue.Queue = queue.Queue()
        self.copied = 0
        self.last_error = ""

    def push(self, path: Path) -> None:
        if self.target is not None:
            self.q.put(Path(path))

    def run(self) -> None:
        while True:
            path = self.q.get()
            if path is None:
                return
            pending = {path}
            while not self.q.empty():                   # coalesce repeated pushes of the same file
                p = self.q.get()
                if p is None:
                    self._copy_all(pending)
                    return
                pending.add(p)
            self._copy_all(pending)

    def _copy_all(self, paths: set) -> None:
        for p in paths:
            try:
                dest = self.target / p.resolve().relative_to(self.root.resolve())
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(p, dest)
                self.copied += 1
                self.last_error = ""
            except (OSError, ValueError) as e:
                self.last_error = f"{p.name}: {e}"

    def flush_and_stop(self) -> None:
        self.q.put(None)
        self.join(timeout=30)
