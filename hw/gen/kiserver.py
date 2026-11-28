"""Run KiCad's headless IPC API server (from the kicode package) and connect to it."""
from __future__ import annotations

import contextlib
import os
import subprocess
import time
from pathlib import Path
from typing import Iterator

import kicode

ROOT = Path(__file__).resolve().parents[2]
HW = ROOT / "hw"
STATE = ROOT / ".kicode"          # KiCad config/cache home for this project only
SOCKET = STATE / "api.sock"       # keep short: unix socket paths are limited to ~100 bytes


def kicad_env() -> dict[str, str]:
    """Environment for any headless kicad-cli run of this project."""
    STATE.mkdir(exist_ok=True)
    return {**os.environ, **kicode.environment(str(STATE / "home"))}


def run_cli(*args: str, check: bool = True) -> subprocess.CompletedProcess:
    """Run kicad-cli with the project's private KiCad home."""
    return subprocess.run(
        [kicode.executable(), *args], env=kicad_env(), check=check, capture_output=True, text=True
    )


@contextlib.contextmanager
def api_server(preload: Path | None = None, timeout_s: float = 60.0) -> Iterator[kicode.KiCad]:
    """Start `kicad-cli api-server`, yield a connected client, always stop the server."""
    if SOCKET.exists():
        SOCKET.unlink()
    cmd = [kicode.executable(), "api-server", "--socket", str(SOCKET)]
    if preload is not None:
        cmd.append(str(preload))
    log = (STATE / "api-server.log").open("w")
    server = subprocess.Popen(cmd, env=kicad_env(), stdout=log, stderr=subprocess.STDOUT)
    client = None
    try:
        deadline = time.monotonic() + timeout_s
        while True:
            if server.poll() is not None:
                raise RuntimeError(f"api-server exited early (code {server.returncode}); see {log.name}")
            try:
                client = kicode.KiCad(socket_path=f"ipc://{SOCKET}", timeout_ms=30000)
                client.ping()
                break
            except Exception:
                client = None
                if time.monotonic() > deadline:
                    raise RuntimeError("api-server did not answer in time")
                time.sleep(0.2)
        yield client
    finally:
        server.terminate()
        try:
            server.wait(timeout=10)
        except subprocess.TimeoutExpired:
            server.kill()
        log.close()
