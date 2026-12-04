from __future__ import annotations

import json
import socket
import subprocess
import sys
import time
from pathlib import Path
from typing import Any, Dict, List


SCRIPTS_DIR = Path(__file__).resolve().parent
SKILL_DIR = SCRIPTS_DIR.parent
ROOT_DIR = SKILL_DIR.parent.parent.parent
ARTIFACTS_DIR = SCRIPTS_DIR / "artifacts"
LOGS_DIR = SCRIPTS_DIR / "logs"
STATE_FILE = ARTIFACTS_DIR / "dev-processes.json"
LATEST_RESULTS_JSON = ARTIFACTS_DIR / "latest-regression.json"
LATEST_REPORT_MD = ARTIFACTS_DIR / "latest-regression.md"

NEW_TCP_PORT = 5000
OLD_TCP_PORT = 5001
NEW_WS_PORT = 8765
OLD_WS_PORT = 8766
HTTP_PORT = 8000

NEW_WS_URL = f"ws://127.0.0.1:{NEW_WS_PORT}"
OLD_WS_URL = f"ws://127.0.0.1:{OLD_WS_PORT}"
INDEX_URL = f"http://127.0.0.1:{HTTP_PORT}/index.html"
AGENT_LAB_URL = f"http://127.0.0.1:{HTTP_PORT}/agent-lab.html"


def ensure_dirs() -> None:
    ARTIFACTS_DIR.mkdir(parents=True, exist_ok=True)
    LOGS_DIR.mkdir(parents=True, exist_ok=True)


def save_json(path: Path, payload: Any) -> None:
    ensure_dirs()
    path.write_text(json.dumps(payload, ensure_ascii=False, indent=2), encoding="utf-8")


def load_json(path: Path, default: Any) -> Any:
    if not path.exists():
        return default
    return json.loads(path.read_text(encoding="utf-8"))


def now_iso() -> str:
    return time.strftime("%Y-%m-%dT%H:%M:%S")


def wait_for_port(port: int, timeout: float = 30.0, host: str = "127.0.0.1") -> bool:
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with socket.create_connection((host, port), timeout=1.0):
                return True
        except OSError:
            time.sleep(0.5)
    return False


def is_process_alive(pid: int) -> bool:
    if pid <= 0:
        return False
    try:
        completed = subprocess.run(
            ["tasklist", "/FI", f"PID eq {pid}"],
            capture_output=True,
            text=True,
            check=False,
        )
    except OSError:
        return False
    return str(pid) in completed.stdout


def terminate_process(pid: int) -> bool:
    if not is_process_alive(pid):
        return True
    completed = subprocess.run(
        ["taskkill", "/PID", str(pid), "/T", "/F"],
        capture_output=True,
        text=True,
        check=False,
    )
    return completed.returncode == 0


def creation_flags() -> int:
    return getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0)


def start_background_process(name: str, command: List[str], cwd: Path, log_path: Path) -> Dict[str, Any]:
    ensure_dirs()
    log_file = log_path.open("w", encoding="utf-8")
    process = subprocess.Popen(
        command,
        cwd=str(cwd),
        stdout=log_file,
        stderr=subprocess.STDOUT,
        creationflags=creation_flags(),
    )
    return {
        "name": name,
        "pid": process.pid,
        "cwd": str(cwd),
        "log": str(log_path),
        "command": command,
        "started_at": now_iso(),
    }


def python_executable() -> str:
    return sys.executable


def root_path(*parts: str) -> Path:
    return ROOT_DIR.joinpath(*parts)