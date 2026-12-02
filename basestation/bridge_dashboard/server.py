"""Local test dashboard for watch_bridge: a tiny web server inside the bridge process.

The bridge calls hub.publish(...) / hub.watch_line(...); every open browser tab gets each event
live over Server-Sent Events (/stream). Python standard library only, so nothing new to install.

    hub = Hub()
    url = start(hub)            # http://localhost:8765/  (this computer only)
    hub.watch_line("ALERT ... FALL DETECTEDDD!!!")
    hub.publish("llm", attempt=1, transcript="I'm fine", reply="ok", ...)

Every event is also written to data/raw/bridge_sessions/<start time>.jsonl (git-ignored:
transcripts are personal data) so a test session can be reviewed afterwards.
"""

import json
import queue
import threading
import time
import webbrowser
from collections import deque
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from basestation.bridge_dashboard.parse import parse_watch_line

PROJECT_ROOT = Path(__file__).resolve().parents[2]
LOG_DIR = PROJECT_ROOT / "data" / "raw" / "bridge_sessions"
INDEX_HTML = Path(__file__).with_name("index.html")
DEFAULT_PORT = 8765
PING_S = 15                                     # keep-alive comment so proxies / browsers don't drop the stream


class Hub:
    """Collects events, keeps recent history for newly opened tabs, and fans events out to them."""

    def __init__(self, log_dir: Path | None = LOG_DIR, max_events: int = 2000, max_lines: int = 400):
        self._lock = threading.Lock()
        self._events: deque = deque(maxlen=max_events)    # everything except raw watch lines
        self._lines: deque = deque(maxlen=max_lines)      # raw watch lines (the console)
        self._subs: list[queue.Queue] = []
        self._next_id = 1
        self._log = None
        self.log_path = None
        if log_dir is not None:
            log_dir.mkdir(parents=True, exist_ok=True)
            self.log_path = log_dir / f"{datetime.now():%Y-%m-%d_%H%M%S}.jsonl"
            self._log = open(self.log_path, "a", encoding="utf-8")

    def publish(self, kind: str, **data) -> dict:
        with self._lock:
            event = {"id": self._next_id, "t": round(time.time(), 3), "kind": kind, **data}
            self._next_id += 1
            (self._lines if kind == "line" else self._events).append(event)
            if self._log:
                self._log.write(json.dumps(event, ensure_ascii=False) + "\n")
                self._log.flush()
            for q in list(self._subs):
                try:
                    q.put_nowait(event)
                except queue.Full:                       # a tab that stopped reading: drop it
                    self._subs.remove(q)
        return event

    def watch_line(self, line: str) -> dict | None:
        """One line from the watch: shown raw in the console, and as an event if the parser knows it."""
        self.publish("line", text=line)
        parsed = parse_watch_line(line)
        if parsed:
            kind = parsed.pop("kind")
            self.publish(kind, **parsed)
            parsed["kind"] = kind
        return parsed

    def subscribe(self) -> tuple[list[dict], queue.Queue]:
        with self._lock:
            history = sorted([*self._events, *self._lines], key=lambda e: e["id"])
            q: queue.Queue = queue.Queue(maxsize=5000)
            self._subs.append(q)
        return history, q

    def unsubscribe(self, q: queue.Queue) -> None:
        with self._lock:
            if q in self._subs:
                self._subs.remove(q)

    def close(self) -> None:
        with self._lock:
            if self._log:
                self._log.close()
                self._log = None


def _handler(hub: Hub):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):            # keep the bridge's terminal readable
            pass

        def do_GET(self):
            path = self.path.split("?")[0]
            if path in ("/", "/index.html"):
                self._send(200, "text/html; charset=utf-8", INDEX_HTML.read_bytes())
            elif path == "/stream":
                self._stream()
            elif path == "/history":
                history, q = hub.subscribe()
                hub.unsubscribe(q)
                self._send(200, "application/json", json.dumps(history, ensure_ascii=False).encode("utf-8"))
            else:
                self._send(404, "text/plain", b"not found")

        def _send(self, code: int, ctype: str, body: bytes) -> None:
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def _stream(self) -> None:
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Connection", "keep-alive")
            self.end_headers()
            history, q = hub.subscribe()
            try:
                self._write(f"event: history\ndata: {json.dumps(history, ensure_ascii=False)}\n\n")
                while True:
                    try:
                        event = q.get(timeout=PING_S)
                    except queue.Empty:
                        self._write(": ping\n\n")
                        continue
                    self._write(f"data: {json.dumps(event, ensure_ascii=False)}\n\n")
            except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError, OSError):
                pass                                     # the tab was closed
            finally:
                hub.unsubscribe(q)

        def _write(self, text: str) -> None:
            self.wfile.write(text.encode("utf-8"))
            self.wfile.flush()

    return Handler


def start(hub: Hub, host: str = "127.0.0.1", port: int = DEFAULT_PORT, open_browser: bool = True) -> str:
    """Serve the dashboard in a background thread and return its URL. Raises OSError if the port is taken."""
    server = ThreadingHTTPServer((host, port), _handler(hub))
    server.daemon_threads = True
    threading.Thread(target=server.serve_forever, name="bridge-dashboard", daemon=True).start()
    port = server.server_address[1]              # the real port, if 0 ("any free port") was asked for
    url = f"http://{'localhost' if host in ('127.0.0.1', '0.0.0.0') else host}:{port}/"
    if open_browser:
        webbrowser.open(url)
    return url
