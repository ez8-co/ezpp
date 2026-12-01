"""Bridge an existing ezpp Unix socket or Windows named pipe to loopback HTTP."""

import argparse
from http.server import BaseHTTPRequestHandler, HTTPServer
import io
import json
import os
import queue
import secrets
import socket
import threading
import time

from ezpp_pprof import convert


MAX_SNAPSHOT = 32 * 1024 * 1024
REQUEST_TIMEOUT = 5


def read_snapshot(stream):
    if stream.readline(16) not in (b"ok\n", b"ok\r\n"):
        raise OSError("Expected a profiling frame")
    result = bytearray()
    while True:
        remaining = MAX_SNAPSHOT - len(result)
        line = stream.readline(remaining + 2)
        if line in (b"\n", b"\r\n"):
            return result
        if not line.endswith(b"\n") or len(line) > remaining:
            raise OSError("Incomplete or oversized profiling frame")
        result.extend(line.removesuffix(b"\r\n") + b"\n" if line.endswith(b"\r\n") else line)


def read_local(endpoint, command, named_pipe):
    if named_pipe:
        # The previous client may have closed while the listener is still disconnecting.
        deadline = time.monotonic() + 0.25
        while True:
            try:
                connection = open(endpoint, "r+b", buffering=0)
                break
            except FileNotFoundError:
                raise
            except OSError:
                if time.monotonic() >= deadline:
                    raise
                time.sleep(0.01)
        with connection:
            connection.write(command + b"\n")
            with io.BufferedReader(connection) as reader:
                return read_snapshot(reader)
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as connection:
        connection.settimeout(REQUEST_TIMEOUT)
        connection.connect(endpoint)
        connection.sendall(command + b"\n")
        with connection.makefile("rb") as reader:
            return read_snapshot(reader)


def serve(address, port, named_pipe):
    token = secrets.token_urlsafe(24)
    authorization = b"Bearer " + token.encode("ascii")
    endpoints = {
        "/snapshot": (b"json", "application/json"),
        "/folded": (b"folded", "text/plain; charset=utf-8"),
        "/pprof": (b"json", "application/octet-stream"),
    }
    pending = None

    class Handler(BaseHTTPRequestHandler):
        def setup(self):
            self.request.settimeout(REQUEST_TIMEOUT)
            super().setup()

        def do_GET(self):
            nonlocal pending
            supplied = self.headers.get("Authorization", "").encode("latin-1")
            if not secrets.compare_digest(supplied, authorization):
                self.send_error(401)
                return
            endpoint = endpoints.get(self.path)
            if endpoint is None:
                self.send_error(404)
                return
            if pending is not None and pending.empty():
                self.send_error(504, "Previous local request is still pending")
                return

            request, content_type = endpoint
            reply = pending = queue.Queue(maxsize=1)

            def exchange():
                try:
                    reply.put(read_local(address, request, named_pipe))
                except OSError:
                    reply.put(None)

            # ponytail: bound a stalled named-pipe exchange to one worker.
            threading.Thread(target=exchange, daemon=True).start()
            try:
                payload = reply.get(timeout=REQUEST_TIMEOUT)
            except queue.Empty:
                self.send_error(504, "Local profiling request timed out")
                return
            pending = None
            if payload is None:
                self.send_error(502, "Local profiler unavailable or invalid response")
                return
            if self.path == "/pprof":
                try:
                    payload = convert(json.loads(payload))
                except (KeyError, TypeError, ValueError):
                    self.send_error(502, "Invalid ezpp snapshot")
                    return
            self.send_response(200)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(payload)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(payload)

    with HTTPServer(("127.0.0.1", port), Handler) as server:
        print(json.dumps({"url": f"http://127.0.0.1:{server.server_port}", "token": token}), flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            return 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=0)
    local = parser.add_mutually_exclusive_group(required=True)
    local.add_argument("--socket", metavar="PATH", help="Unix domain socket")
    local.add_argument("--pipe", metavar="NAME", help="local Windows named pipe")
    args = parser.parse_args()
    if args.pipe is not None:
        prefix = "\\\\.\\pipe\\"
        name = args.pipe[len(prefix):]
        if os.name != "nt" or not args.pipe.startswith(prefix) or not name or any(c in name for c in "\\/"):
            parser.error("--pipe requires a local Windows pipe such as " + prefix + "ezpp")
    elif os.name == "nt":
        parser.error("use --pipe on Windows")
    raise SystemExit(serve(args.pipe or args.socket, args.port, args.pipe is not None))
