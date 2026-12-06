"""A busy file host, for soak-testing FluxDM: few connections allowed, the rest get 503.

    python scripts/busy_server.py [--port 8790] [--size-gb 40] [--max-conn 3]
                                  [--rate-kbps 128] [--retry-after 0] [--busy-delay-ms 0]
                                  [--tls cert.pem key.pem]
                                  [--stats stats.txt]

Serves one *virtual* file at /big.zip (bytes are made from the offset, nothing is stored on
disk) with Range support. Only --max-conn transfers run at once; any further request is answered
at once with "503 Service Unavailable", like file hosts that limit connections per address.
Every transfer is throttled to --rate-kbps. Counters are printed (and written to --stats) every
10 seconds.
"""
import argparse
import re
import ssl
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

RANGE_RE = re.compile(r"bytes=(\d*)-(\d*)")
PATTERN_LEN = 65536 + 13  # not a power of two, so blocks don't line up with segment borders
PATTERN = bytes((i * 131 + (i >> 8) * 7) & 0xFF for i in range(PATTERN_LEN)) * 2


def content(offset, n):
    """n bytes of the virtual file starting at offset (n <= PATTERN_LEN)."""
    o = offset % PATTERN_LEN
    return PATTERN[o:o + n]


class Stats:
    lock = threading.Lock()
    active = 0
    requests = 0
    busy = 0
    served = 0
    bytes = 0


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    size = 40 << 30
    max_conn = 3
    rate = 128 * 1024
    retry_after = 0
    busy_delay = 0.0

    def log_message(self, *args):  # quiet
        pass

    def do_HEAD(self):
        self.do_GET(head=True)

    def do_GET(self, head=False):
        if self.path.split("?")[0] != "/big.zip":
            self.send_error(404)
            return
        with Stats.lock:
            Stats.requests += 1
            if Stats.active >= self.max_conn:
                Stats.busy += 1
                busy = True
            else:
                Stats.active += 1
                busy = False
        if busy:
            if self.busy_delay:
                time.sleep(self.busy_delay)  # a remote host takes a round trip to say no
            body = b"<html><body>Too many connections</body></html>"
            self.send_response(503)
            self.send_header("Content-Type", "text/html")
            self.send_header("Content-Length", str(len(body)))
            if self.retry_after:
                self.send_header("Retry-After", str(self.retry_after))
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(body)
            self.close_connection = True
            return
        try:
            self.serve(head)
        finally:
            with Stats.lock:
                Stats.active -= 1
            self.close_connection = True

    def serve(self, head):
        size = self.size
        start, end = 0, size - 1
        m = RANGE_RE.match(self.headers.get("Range", ""))
        if m and (m.group(1) or m.group(2)):
            if m.group(1):
                start = int(m.group(1))
                if m.group(2):
                    end = min(int(m.group(2)), size - 1)
            else:
                start = max(0, size - int(m.group(2)))
            if start > end:
                self.send_response(416)
                self.send_header("Content-Range", f"bytes */{size}")
                self.send_header("Content-Length", "0")
                self.end_headers()
                return
            self.send_response(206)
            self.send_header("Content-Range", f"bytes {start}-{end}/{size}")
        else:
            self.send_response(200)
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Type", "application/zip")
        self.send_header("ETag", '"busy-v1"')
        self.send_header("Last-Modified", "Sun, 02 Nov 2025 05:55:29 GMT")
        self.send_header("Content-Length", str(end - start + 1))
        self.send_header("Connection", "close")
        self.end_headers()
        if head:
            return
        with Stats.lock:
            Stats.served += 1
        chunk = 16 * 1024
        delay = chunk / self.rate
        pos, left = start, end - start + 1
        next_t = time.monotonic()
        try:
            while left > 0:
                n = min(chunk, left)
                self.wfile.write(content(pos, n))
                pos += n
                left -= n
                with Stats.lock:
                    Stats.bytes += n
                next_t += delay
                pause = next_t - time.monotonic()
                if pause > 0:
                    time.sleep(pause)
        except (ConnectionResetError, BrokenPipeError, ConnectionAbortedError, ssl.SSLError, OSError):
            pass


def report(path):
    last = time.monotonic()
    last_bytes = last_req = 0
    while True:
        time.sleep(10)
        now = time.monotonic()
        with Stats.lock:
            line = (f"{time.strftime('%H:%M:%S')} active={Stats.active} requests={Stats.requests} "
                    f"(+{Stats.requests - last_req}) busy503={Stats.busy} served={Stats.served} "
                    f"rate={(Stats.bytes - last_bytes) / (now - last) / 1024:.0f}KB/s total={Stats.bytes >> 20}MB")
            last_bytes, last_req = Stats.bytes, Stats.requests
        last = now
        print(line, flush=True)
        if path:
            with open(path, "a", encoding="utf-8") as f:
                f.write(line + "\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8790)
    ap.add_argument("--size-gb", type=float, default=40)
    ap.add_argument("--max-conn", type=int, default=3)
    ap.add_argument("--rate-kbps", type=int, default=128, help="per-connection limit")
    ap.add_argument("--retry-after", type=int, default=0, help="Retry-After seconds on 503 (0 = none)")
    ap.add_argument("--busy-delay-ms", type=int, default=0, help="wait before answering 503 (network latency)")
    ap.add_argument("--tls", nargs=2, metavar=("CERT", "KEY"))
    ap.add_argument("--stats")
    a = ap.parse_args()
    Handler.size = int(a.size_gb * (1 << 30))
    Handler.max_conn = a.max_conn
    Handler.rate = a.rate_kbps * 1024
    Handler.retry_after = a.retry_after
    Handler.busy_delay = a.busy_delay_ms / 1000
    srv = ThreadingHTTPServer(("127.0.0.1", a.port), Handler)
    srv.daemon_threads = True
    scheme = "http"
    if a.tls:
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.load_cert_chain(a.tls[0], a.tls[1])
        srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
        scheme = "https"
    threading.Thread(target=report, args=(a.stats,), daemon=True).start()
    print(f"busy host on {scheme}://127.0.0.1:{a.port}/big.zip ({Handler.size} bytes, {a.max_conn} connections "
          f"at {a.rate_kbps} KB/s each, the rest get 503)", flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
