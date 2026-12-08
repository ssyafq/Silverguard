"""The operator dashboard: a small web server inside the recorder (this computer only).

GET  /            the page (index.html)
GET  /state       everything the page shows, as JSON (polled twice a second)
POST /cmd         {"cmd": "start" | "abort" | "keep" | "redo" | "next" | "prev"}  -> sent to the watch as "!<cmd>"
POST /note        {"tid": 37, "text": "caught himself with the left hand"}      -> log.csv notes column
"""

from __future__ import annotations

import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread
from typing import Callable

INDEX_HTML = Path(__file__).with_name("index.html")
COMMANDS = {"start", "abort", "keep", "redo", "next", "prev"}


def make_handler(state: Callable[[], dict], command: Callable[[str], bool], note: Callable[[int, str], bool]):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):                   # quiet console
            pass

        def _send(self, code: int, body: bytes, ctype: str) -> None:
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def _json(self, obj, code: int = 200) -> None:
            self._send(code, json.dumps(obj).encode(), "application/json")

        def do_GET(self):
            if self.path in ("/", "/index.html"):
                self._send(200, INDEX_HTML.read_bytes(), "text/html; charset=utf-8")
            elif self.path == "/state":
                self._json(state())
            else:
                self._send(404, b"not found", "text/plain")

        def do_POST(self):
            try:
                n = int(self.headers.get("Content-Length", 0))
                body = json.loads(self.rfile.read(n) or b"{}")
            except (ValueError, json.JSONDecodeError):
                return self._json({"ok": False, "error": "bad json"}, 400)
            if self.path == "/cmd":
                cmd = str(body.get("cmd", ""))
                if cmd not in COMMANDS:
                    return self._json({"ok": False, "error": "unknown command"}, 400)
                return self._json({"ok": command(cmd)})
            if self.path == "/note":
                try:
                    tid = int(body.get("tid"))
                except (TypeError, ValueError):
                    return self._json({"ok": False, "error": "bad tid"}, 400)
                return self._json({"ok": note(tid, str(body.get("text", ""))[:300])})
            self._send(404, b"not found", "text/plain")

    return Handler


def start(state, command, note, port: int = 8766) -> tuple[ThreadingHTTPServer, str]:
    srv = ThreadingHTTPServer(("127.0.0.1", port), make_handler(state, command, note))
    Thread(target=srv.serve_forever, daemon=True, name="dashboard").start()
    return srv, f"http://localhost:{port}/"
