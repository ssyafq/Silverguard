"""The laptop's end of the Wi-Fi link: connect to the watch (TCP 3333), say hello, read lines, reconnect forever.

The watch keeps ~40 s of data in a buffer, so a short dropout loses nothing: after reconnecting it sends what it
held. Longer dropouts leave a gap in sample_index, which the trial checks catch.
"""

from __future__ import annotations

import socket
import threading
import time
from typing import Callable


class Link(threading.Thread):
    def __init__(self, host: str, port: int, on_line: Callable[[str], None],
                 on_note: Callable[[str], None] = lambda s: None):
        super().__init__(daemon=True, name="watch-link")
        self.host, self.port = host, port
        self.on_line, self.on_note = on_line, on_note
        self.sock: socket.socket | None = None
        self.send_lock = threading.Lock()
        self.connected = False
        self.connected_since = 0.0
        self.connections = 0
        self.last_error = ""
        self.address = ""
        self.bytes_in = 0
        self._halt = threading.Event()

    def stop(self) -> None:
        self._halt.set()
        s = self.sock
        if s:
            try:
                s.close()
            except OSError:
                pass

    def send(self, cmd: str) -> bool:
        with self.send_lock:
            s = self.sock
            if not s or not self.connected:
                return False
            try:
                s.sendall((cmd.strip() + "\n").encode("ascii", "replace"))
                return True
            except OSError as e:
                self.last_error = str(e)
                return False

    def run(self) -> None:
        while not self._halt.is_set():
            try:
                addr = socket.getaddrinfo(self.host, self.port, socket.AF_INET, socket.SOCK_STREAM)[0][4]
                s = socket.create_connection(addr, timeout=5)
            except OSError as e:
                msg = f"can't reach {self.host}:{self.port} ({e})"
                if msg != self.last_error:
                    self.on_note(msg)
                self.last_error = msg
                self._halt.wait(2)
                continue
            s.settimeout(1.0)
            s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            s.setsockopt(socket.SOL_SOCKET, socket.SO_KEEPALIVE, 1)
            self.sock, self.address = s, addr[0]
            self.connected, self.connected_since = True, time.time()
            self.connections += 1
            self.last_error = ""
            self.on_note(f"connected to {self.host} ({addr[0]}), connection {self.connections}")
            self.send("!hello")
            self._read(s)
            self.connected = False
            with self.send_lock:
                self.sock = None
            try:
                s.close()
            except OSError:
                pass
            if not self._halt.is_set():
                self.on_note(f"disconnected ({self.last_error or 'closed'}); reconnecting")
                self._halt.wait(1)

    def _read(self, s: socket.socket) -> None:
        buf = b""
        quiet = 0.0
        while not self._halt.is_set():
            try:
                chunk = s.recv(8192)
            except socket.timeout:
                quiet += 1.0
                if quiet >= 8:                          # the watch sends 50 lines a second: 8 s of silence = dead
                    self.last_error = "no data for 8 s"
                    return
                continue
            except OSError as e:
                self.last_error = str(e)
                return
            if not chunk:
                self.last_error = "closed by the watch"
                return
            quiet = 0.0
            self.bytes_in += len(chunk)
            buf += chunk
            *lines, buf = buf.split(b"\n")
            for raw in lines:
                self.on_line(raw.decode("ascii", "replace").rstrip("\r"))
