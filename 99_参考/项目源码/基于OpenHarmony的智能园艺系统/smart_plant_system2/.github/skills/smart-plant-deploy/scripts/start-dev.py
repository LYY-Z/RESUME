from __future__ import annotations

import sys
from pathlib import Path

from common import (
    HTTP_PORT,
    LOGS_DIR,
    NEW_TCP_PORT,
    NEW_WS_PORT,
    OLD_TCP_PORT,
    OLD_WS_PORT,
    STATE_FILE,
    ensure_dirs,
    is_process_alive,
    load_json,
    python_executable,
    root_path,
    save_json,
    start_background_process,
    wait_for_port,
)


def main() -> int:
    ensure_dirs()
    existing = load_json(STATE_FILE, {"processes": []})
    alive = [item for item in existing.get("processes", []) if is_process_alive(int(item.get("pid", 0)))]
    if alive:
        print("已有开发进程在运行：")
        for item in alive:
            print(f"- {item['name']} pid={item['pid']}")
        save_json(STATE_FILE, {"processes": alive})
        return 0

    python = python_executable()
    processes = [
        start_background_process(
            "frontend",
            [python, "-m", "http.server", str(HTTP_PORT)],
            root_path("web_frontend"),
            LOGS_DIR / "frontend.log",
        ),
        start_background_process(
            "new_server",
            [python, "-u", "server.py"],
            root_path("server"),
            LOGS_DIR / "new-server.log",
        ),
        start_background_process(
            "old_server",
            [python, "-u", "server.py"],
            root_path("server", "old_server"),
            LOGS_DIR / "old-server.log",
        ),
    ]
    save_json(STATE_FILE, {"python": python, "processes": processes})

    probes = [
        ("frontend", HTTP_PORT),
        ("new tcp", NEW_TCP_PORT),
        ("new ws", NEW_WS_PORT),
        ("old tcp", OLD_TCP_PORT),
        ("old ws", OLD_WS_PORT),
    ]
    failed = []
    for label, port in probes:
        if wait_for_port(port, timeout=30.0):
            print(f"[ok] {label} port {port}")
        else:
            failed.append(f"{label}:{port}")

    if failed:
        print("启动后仍未就绪：")
        for item in failed:
            print(f"- {item}")
        return 1

    print("开发环境已启动，进程信息已写入：")
    print(STATE_FILE)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())