from __future__ import annotations

import subprocess
import sys
from pathlib import Path
from typing import Dict, List

from common import ARTIFACTS_DIR, LATEST_RESULTS_JSON, now_iso, save_json


def run_script(script_name: str) -> Dict[str, object]:
    script_path = Path(__file__).resolve().parent / script_name
    completed = subprocess.run(
        [sys.executable, str(script_path)],
        capture_output=True,
        text=True,
        check=False,
    )
    return {
        "script": script_name,
        "passed": completed.returncode == 0,
        "returncode": completed.returncode,
        "stdout": completed.stdout,
        "stderr": completed.stderr,
    }


def main() -> int:
    scripts = [
        "test-tcp-connection.py",
        "test-websocket.py",
        "test-frontend-ui.py",
    ]
    results: List[Dict[str, object]] = [run_script(script_name) for script_name in scripts]
    payload = {
        "name": "run-tests",
        "timestamp": now_iso(),
        "passed": all(item["passed"] for item in results),
        "results": results,
    }
    save_json(LATEST_RESULTS_JSON, payload)
    for item in results:
        status = "ok" if item["passed"] else "fail"
        print(f"[{status}] {item['script']}")
        if item["stdout"]:
            print(item["stdout"].rstrip())
        if item["stderr"]:
            print(item["stderr"].rstrip())
    return 0 if payload["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())