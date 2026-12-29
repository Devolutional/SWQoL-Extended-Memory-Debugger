#!/bin/bash
# Sets up the bug report server of SWQoL + Memory Live Editor on Debian or Ubuntu.
#
#     bash setup_bug_reports.sh           # port 8787
#     bash setup_bug_reports.sh 9000      # another port (the editor uses 8787)
#
# Run it as your normal user, it asks for sudo by itself. Reports go to bug-reports in your home folder.
# Running it again updates the server. Reports that are already there stay.
set -euo pipefail

PORT="${1:-8787}"
APP=/opt/bug_report_server.py
UNIT=/etc/systemd/system/bug-reports.service
OLD=/var/lib/private/bug-reports     # where the first version of this script kept them

say()  { printf '\n\033[1m%s\033[0m\n' "$*"; }
fail() { printf '\n\033[31m%s\033[0m\n' "$*" >&2; exit 1; }

if ! [[ "$PORT" =~ ^[0-9]{1,5}$ ]] || (( 10#$PORT < 1 || 10#$PORT > 65535 )); then fail "\"$PORT\" is not a port number."; fi
PORT=$((10#$PORT))

if [ "$(id -u)" -ne 0 ]; then
    command -v sudo >/dev/null || fail "This needs sudo."
    exec sudo bash "$0" "$@"
fi
OWNER="${SUDO_USER:-root}"
[ "$OWNER" != root ] || fail "Run this as your normal user, without sudo in front. It asks for sudo by itself."
OWNER_HOME="$(getent passwd "$OWNER" | cut -d: -f6)"
OWNER_GROUP="$(id -gn "$OWNER")"
[ -d "$OWNER_HOME" ] || fail "$OWNER has no home folder."
DATA="$OWNER_HOME/bug-reports"
command -v systemctl >/dev/null || fail "This needs systemd, which this system does not have."

if ! command -v python3 >/dev/null; then
    say "Installing Python"
    command -v apt-get >/dev/null || fail "Install python3 first, then run this again."
    apt-get update && apt-get install -y python3
fi
PYTHON="$(command -v python3)"
"$PYTHON" -c 'import sys; sys.exit(sys.version_info < (3, 7))' || fail "Python 3.7 or newer is needed."

say "Writing the server to $APP"
cat > "$APP.new" <<'END_OF_SERVER'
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
END_OF_SERVER
chown root:root "$APP.new"
chmod 644 "$APP.new"
mv "$APP.new" "$APP"

say "Saving into $DATA"
systemctl stop bug-reports 2>/dev/null || true
install -d -m 700 -o "$OWNER" -g "$OWNER_GROUP" "$DATA"
if [ -d "$OLD" ]; then
    find "$OLD" -mindepth 1 -maxdepth 1 -exec mv -n -t "$DATA" {} +
    chown -R "$OWNER:$OWNER_GROUP" "$DATA"
    rmdir "$OLD" 2>/dev/null && rm -f /var/lib/bug-reports || true
fi

say "Setting up the service"
cat > "$UNIT" <<END_OF_UNIT
[Unit]
Description=Bug reports of SWQoL + Memory Live Editor
After=network.target

[Service]
ExecStart=$PYTHON $APP --port $PORT --folder $DATA
User=$OWNER
Group=$OWNER_GROUP
UMask=0077
AmbientCapabilities=CAP_NET_BIND_SERVICE
Restart=always
RestartSec=3
NoNewPrivileges=yes
PrivateTmp=yes
ProtectSystem=strict
# Of all home folders it sees only the one with the reports.
ProtectHome=tmpfs
BindPaths=$DATA

[Install]
WantedBy=multi-user.target
END_OF_UNIT
systemctl daemon-reload
systemctl enable bug-reports
systemctl restart bug-reports

if command -v ufw >/dev/null && ufw status | grep -q '^Status: active'; then
    say "Opening port $PORT in ufw"
    ufw allow "$PORT/tcp"
elif command -v firewall-cmd >/dev/null && firewall-cmd --state >/dev/null 2>&1; then
    say "Opening port $PORT in firewalld"
    firewall-cmd --permanent --add-port="$PORT/tcp"
    firewall-cmd --reload
fi

say "Checking"
for _ in 1 2 3 4 5 6 7 8 9 10; do
    sleep 1
    if systemctl is-active --quiet bug-reports && "$PYTHON" - "$PORT" 2>/dev/null <<'END_OF_CHECK'
import sys, urllib.request
direct = urllib.request.build_opener(urllib.request.ProxyHandler({}))
sys.exit(b"Bug report server" not in direct.open(f"http://127.0.0.1:{sys.argv[1]}", timeout=3).read())
END_OF_CHECK
    then
        say "Done. The server is running and starts by itself after a reboot."
        echo "Test it:      open http://51.81.86.64:$PORT in a browser on your PC"
        echo "List reports: ls ~/bug-reports"
        echo "Read all:     tail -n +1 ~/bug-reports/*/message.txt"
        echo "Stop it:      sudo systemctl disable --now bug-reports"
        exit 0
    fi
done
journalctl -u bug-reports -n 20 --no-pager || true
fail "The server did not start. If the lines above do not say why, see if something else uses port $PORT: ss -ltnp"
