from __future__ import annotations

from common import STATE_FILE, load_json, save_json, terminate_process


def main() -> int:
    state = load_json(STATE_FILE, {"processes": []})
    processes = state.get("processes", [])
    if not processes:
        print("没有记录到可停止的开发进程。")
        return 0

    failures = []
    for item in processes:
        pid = int(item.get("pid", 0))
        name = item.get("name", "unknown")
        if terminate_process(pid):
            print(f"[stopped] {name} pid={pid}")
        else:
            failures.append(f"{name} pid={pid}")

    if failures:
        save_json(STATE_FILE, state)
        print("以下进程停止失败：")
        for item in failures:
            print(f"- {item}")
        return 1

    save_json(STATE_FILE, {"processes": []})
    print("开发环境已停止。")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())