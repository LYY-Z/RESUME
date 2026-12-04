from __future__ import annotations

import socket
from typing import Dict, List

from common import ARTIFACTS_DIR, NEW_TCP_PORT, OLD_TCP_PORT, now_iso, save_json


def probe(port: int) -> Dict[str, object]:
    try:
        with socket.create_connection(("127.0.0.1", port), timeout=3.0):
            return {"port": port, "passed": True, "detail": "connected"}
    except OSError as exc:
        return {"port": port, "passed": False, "detail": str(exc)}


def main() -> int:
    checks: List[Dict[str, object]] = [probe(NEW_TCP_PORT), probe(OLD_TCP_PORT)]
    payload = {
        "name": "test-tcp-connection",
        "timestamp": now_iso(),
        "passed": all(item["passed"] for item in checks),
        "checks": checks,
    }
    save_json(ARTIFACTS_DIR / "test-tcp-connection.json", payload)
    for item in checks:
        status = "ok" if item["passed"] else "fail"
        print(f"[{status}] tcp port {item['port']} {item['detail']}")
    return 0 if payload["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())