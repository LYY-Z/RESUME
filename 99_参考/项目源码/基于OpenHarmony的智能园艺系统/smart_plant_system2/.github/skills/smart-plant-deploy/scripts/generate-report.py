from __future__ import annotations

import json
from pathlib import Path

from common import ARTIFACTS_DIR, LATEST_REPORT_MD, LATEST_RESULTS_JSON, now_iso


def load_result(name: str) -> dict:
    path = ARTIFACTS_DIR / name
    if not path.exists():
        return {}
    return json.loads(path.read_text(encoding="utf-8"))


def main() -> int:
    latest = load_result("latest-regression.json")
    tcp = load_result("test-tcp-connection.json")
    ws = load_result("test-websocket.json")
    frontend = load_result("test-frontend-ui.json")

    lines = [
        "# Smart Plant Regression Report",
        "",
        f"- 生成时间: {now_iso()}",
        f"- 总体结果: {'PASS' if latest.get('passed') else 'FAIL'}",
        "",
        "## 总览",
        "",
    ]

    for item in latest.get("results", []):
        lines.append(f"- {item['script']}: {'PASS' if item['passed'] else 'FAIL'}")

    lines.extend(["", "## TCP 探活", ""])
    for item in tcp.get("checks", []):
        lines.append(f"- 端口 {item['port']}: {'PASS' if item['passed'] else 'FAIL'} | {item['detail']}")

    lines.extend(["", "## WebSocket 广播", ""])
    for item in ws.get("checks", []):
        lines.append(f"- {item['name']}: {'PASS' if item['passed'] else 'FAIL'} | {item['detail']}")

    lines.extend(["", "## 前端守卫", ""])
    for item in frontend.get("checks", []):
        lines.append(f"- {item['name']}: {'PASS' if item['passed'] else 'FAIL'} | {item['detail']}")

    LATEST_REPORT_MD.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(LATEST_REPORT_MD)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())