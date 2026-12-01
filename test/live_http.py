from contextlib import contextmanager
import gzip
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile
import time
from urllib.error import HTTPError
from urllib.request import Request, urlopen
from uuid import uuid4


example = Path(sys.argv[1]).resolve()
tools = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(tools))
from ezpp_live import read_local

named_pipe = os.name == "nt"
with subprocess.Popen([str(example), "--stdio"], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as program:
    output, _ = program.communicate(b"invalid\njson\n", timeout=5)
    assert program.returncode == 0
    error, separator, status, payload, end = output.splitlines()
    assert (error, separator, status, end) == (b"error", b"", b"ok", b"")
    assert json.loads(payload)["schema_version"] == 1


def direct(address):
    until = time.monotonic() + 3
    while True:
        try:
            data = json.loads(read_local(address, b"json", named_pipe))
            assert data["schema_version"] == 1
            return sum(row["calls"] for row in data["sites"])
        except OSError:
            if time.monotonic() >= until:
                raise
            time.sleep(0.02)


def advances(address):
    before = direct(address)
    deadline = time.monotonic() + 2
    while time.monotonic() < deadline:
        time.sleep(0.02)
        if direct(address) > before:
            return
    raise AssertionError("The instrumented process stopped making progress")


@contextmanager
def application(*args):
    with subprocess.Popen([str(example), *args], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as app:
        try:
            endpoint = os.fsdecode(app.stdout.readline().strip())
            yield endpoint
        finally:
            app.communicate(b"\n", timeout=5)
            assert app.returncode == 0


with application() as address:
    assert address.startswith("\\\\.\\pipe\\") if named_pipe else address.endswith(".sock")
    advances(address)
if not named_pipe:
    assert not Path(address).exists()

with tempfile.TemporaryDirectory() as directory:
    address = "\\\\.\\pipe\\ezpp-test-" + uuid4().hex if named_pipe else str(Path(directory) / "ezpp.sock")
    flag = "--pipe" if named_pipe else "--socket"
    command = [sys.executable, str(tools / "ezpp_live.py"), flag, address]
    with subprocess.Popen(command, stdout=subprocess.PIPE) as server:
        try:
            config = json.loads(server.stdout.readline())
            headers = {"Authorization": "Bearer " + config["token"]}

            def get(path, authorized=True):
                request = Request(config["url"] + path, headers=headers if authorized else {})
                return urlopen(request, timeout=6).read()

            def rejected(path, status, authorized=True):
                try:
                    get(path, authorized)
                except HTTPError as exc:
                    assert exc.code == status
                else:
                    raise AssertionError(path)

            rejected("/snapshot", 401, authorized=False)
            rejected("/unknown", 404)
            rejected("/snapshot", 502)

            with application(address) as running:
                assert running == address
                before = direct(address)
                if not named_pipe:
                    assert stat.S_IMODE(Path(address).stat().st_mode) == 0o600
                snapshot = json.loads(get("/snapshot"))
                assert snapshot["schema_version"] == 1
                assert sum(row["calls"] for row in snapshot["sites"]) >= before
                time.sleep(0.03)
                assert int(get("/folded").decode("utf-8").splitlines()[0].rsplit(" ", 1)[1]) > 0
                profile = get("/pprof")
                assert b"nanoseconds" in gzip.decompress(profile)
                if shutil.which("go"):
                    sample = Path(directory) / "profile.pb.gz"
                    sample.write_bytes(profile)
                    top = subprocess.run(["go", "tool", "pprof", "-top", str(sample)], check=True, capture_output=True)
                    assert b"Type: wall" in top.stdout

            rejected("/snapshot", 502)
            with application(address):
                direct(address)
                assert json.loads(get("/snapshot"))["schema_version"] == 1
                server.terminate()
                server.wait(timeout=5)
                advances(address)
        finally:
            if server.poll() is None:
                server.terminate()
                server.wait(timeout=5)
