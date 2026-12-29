#!/usr/bin/env python3
"""Receives the bug reports of SWQoL + Memory Live Editor and saves them to files.

    python3 bug_report_server.py                      # port 8787, saves into ./bug-reports
    python3 bug_report_server.py --port 80 --folder /srv/reports
    python3 bug_report_server.py --cert fullchain.pem --key privkey.pem     # https

Every report gets a folder of its own, named after the time it arrived (UTC) and the Steam ID of whoever sent it:
    bug-reports/2026-12-29_17-38-05_76561190000000000/message.txt
    bug-reports/2026-12-29_17-38-05_76561190000000000/crash.dmp     if one came with it, dated when the crash happened

The Steam ID is what the editor says, it is not checked with Steam. Without one the name ends with "unknown".
Nothing else about the sender is saved or printed: no network address, no name, no headers.
Needs Python 3.7 or newer and nothing else.
"""
import argparse
import datetime
import os
import re
import ssl
import struct
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

MAX_MESSAGE = 20_000        # bytes
MAX_DUMP = 20 << 20         # bytes, the editor does not send larger ones either
MAX_TOTAL = 2 << 30         # stop taking dumps when the folder holds this much
MAX_PER_MINUTE = 30         # reports from everybody together
MAX_AT_ONCE = 8             # uploads at the same time
TIMEOUT = 30                # seconds without any data


class Store:
    def __init__(self, folder):
        self.folder = folder
        os.makedirs(folder, exist_ok=True)
        tempfile.TemporaryFile(dir=folder).close()      # better to stop now than at the first report
        self.lock = threading.Lock()
        self.recent = []

    def allowed(self):
        with self.lock:
            now = time.monotonic()
            self.recent = [t for t in self.recent if now - t < 60]
            if len(self.recent) >= MAX_PER_MINUTE:
                return False
            self.recent.append(now)
            return True

    def used(self):
        return sum(os.path.getsize(os.path.join(at, name)) for at, _, names in os.walk(self.folder) for name in names)

    def save(self, message, steam, dump):
        # Without control characters, so that showing the file in a terminal is safe.
        message = "".join(c for c in message.replace("\r\n", "\n") if c in "\n\t" or c.isprintable()).strip() or "(no message)"
        with self.lock:
            if dump and self.used() + len(dump) > MAX_TOTAL:
                dump = b""
                message += "\n\n(A crash dump came with this. It was not kept, because the folder is full.)"
            first = datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d_%H-%M-%S") + "_" + steam
            name, more = first, 1
            while True:     # several in one second: ..._2
                path = os.path.join(self.folder, name)
                try:
                    os.mkdir(path)
                    break
                except FileExistsError:
                    more += 1
                    name = f"{first}_{more}"
            if dump:
                file = os.path.join(path, "crash.dmp")
                with open(file, "wb") as f:
                    f.write(dump)
                crashed = struct.unpack_from("<I", dump, 20)[0]     # every dump has its own date
                os.utime(file, (crashed, crashed))
            with open(os.path.join(path, "message.txt"), "w", encoding="utf-8") as f:
                f.write(message + "\n")
            return name


class Handler(BaseHTTPRequestHandler):
    timeout = TIMEOUT
    server_version = "BugReports"
    sys_version = ""

    def setup(self):
        # https: the handshake happens here, in this sender's own thread, so that nobody can hold up the others.
        if self.server.tls:
            self.request.settimeout(TIMEOUT)
            self.request = self.server.tls.wrap_socket(self.request, server_side=True)
        super().setup()

    def log_message(self, *args):       # the usual log line has the sender's address in it
        pass

    def answer(self, code, text):
        body = text.encode()
        self.send_response(code)
        self.send_header("Content-Type", "text/plain; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(body)
        self.close_connection = True

    def do_GET(self):
        self.answer(200, "Bug report server is running.\n")

    def do_POST(self):
        """The body is the message (as many bytes as X-Message-Length says), then the dump."""
        if self.path != "/report":
            return self.answer(404, "Not found.\n")
        try:
            size = int(self.headers["Content-Length"])
            message_size = int(self.headers["X-Message-Length"])
        except (TypeError, ValueError):
            return self.answer(400, "Content-Length and X-Message-Length are needed.\n")
        if size <= 0 or not 0 <= message_size <= size:
            return self.answer(400, "Wrong length.\n")
        if message_size > MAX_MESSAGE or size - message_size > MAX_DUMP:
            return self.answer(413, "Too large.\n")
        if not self.server.slots.acquire(blocking=False):
            return self.answer(429, "Too many reports right now.\n")
        try:
            if not self.server.store.allowed():
                return self.answer(429, "Too many reports right now.\n")
            body = self.rfile.read(size)
            if len(body) != size:
                return self.answer(400, "The report was cut off.\n")
            message, dump = body[:message_size].decode("utf-8", "replace"), body[message_size:]
            if dump and (len(dump) < 32 or not dump.startswith(b"MDMP")):
                return self.answer(400, "That is no crash dump.\n")
            if not dump and not message.strip():
                return self.answer(400, "The report is empty.\n")
            steam = self.headers["X-Steam-Id"] or ""
            if not re.fullmatch(r"7656119[0-9]{10}", steam):    # it becomes part of a folder name
                steam = "unknown"
            try:
                name = self.server.store.save(message, steam, dump)
            except OSError as error:
                print("Could not save a report:", error.strerror, flush=True)
                return self.answer(500, "The report could not be saved.\n")
            print(f"Report {name} saved", flush=True)
            self.answer(200, "Saved.\n")
        finally:
            self.server.slots.release()


class Server(ThreadingHTTPServer):
    daemon_threads = True
    tls = None

    def handle_error(self, request, client_address):    # cut connections, without the address
        pass


def main():
    options = argparse.ArgumentParser(description="Saves bug reports of SWQoL + Memory Live Editor to files.")
    options.add_argument("--port", type=int, default=8787)
    options.add_argument("--host", default="0.0.0.0", help="127.0.0.1 behind another web server")
    options.add_argument("--folder", default="bug-reports")
    options.add_argument("--cert", help="certificate file, for https")
    options.add_argument("--key", help="key of the certificate")
    options = options.parse_args()

    server = Server((options.host, options.port), Handler)
    server.store = Store(options.folder)
    server.slots = threading.BoundedSemaphore(MAX_AT_ONCE)
    if options.cert:
        server.tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        server.tls.load_cert_chain(options.cert, options.key)
    print(f"Listening on port {options.port}, saving into {os.path.abspath(options.folder)}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
