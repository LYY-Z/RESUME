from __future__ import annotations

import re
import urllib.request
from pathlib import Path
from typing import Dict, List

from common import AGENT_LAB_URL, ARTIFACTS_DIR, INDEX_URL, now_iso, root_path, save_json


def file_text(*parts: str) -> str:
    return root_path(*parts).read_text(encoding="utf-8")


def fetch(url: str) -> str:
    with urllib.request.urlopen(url, timeout=5) as response:
        return response.read().decode("utf-8")


def check(name: str, passed: bool, detail: str) -> Dict[str, object]:
    return {"name": name, "passed": passed, "detail": detail}


def main() -> int:
    checks: List[Dict[str, object]] = []
    index_html = file_text("web_frontend", "index.html")
    agent_lab_html = file_text("web_frontend", "agent-lab.html")
    app_js = file_text("web_frontend", "app.js")
    agent_lab_js = file_text("web_frontend", "agent-lab.js")

    checks.append(check("index versioned script", "app.js?v=20260508" in index_html, "index.html app.js version"))
    checks.append(
        check(
            "agent-lab versioned script",
            "agent-lab.js?v=20260508" in agent_lab_html,
            "agent-lab.html script version",
        )
    )
    checks.append(
        check(
            "learning status rehydration guard",
            "learning_status" in agent_lab_js and "system_status" in agent_lab_js,
            "agent-lab.js contains system_status learning_status handling",
        )
    )
    checks.append(
        check(
            "empty detection helper guard",
            "buildEmptyDetection" in agent_lab_js and "inject_detection" in agent_lab_js,
            "agent-lab.js contains empty detection injection path",
        )
    )
    play_pattern = re.compile(r"music_mode_control[\s\S]{0,300}play_music", re.MULTILINE)
    stop_pattern = re.compile(r"music_mode_control[\s\S]{0,300}stop_music", re.MULTILINE)
    checks.append(check("music play protocol guard", bool(play_pattern.search(app_js)), "app.js manual play sequence"))
    checks.append(check("music stop protocol guard", bool(stop_pattern.search(app_js)), "app.js manual stop sequence"))

    try:
        served_index = fetch(INDEX_URL)
        checks.append(check("served index page", "SMART PLANT" in served_index.upper(), INDEX_URL))
    except Exception as exc:
        checks.append(check("served index page", False, str(exc)))

    try:
        served_agent_lab = fetch(AGENT_LAB_URL)
        checks.append(check("served agent-lab page", "AGENTLAB" in served_agent_lab.upper(), AGENT_LAB_URL))
    except Exception as exc:
        checks.append(check("served agent-lab page", False, str(exc)))

    payload = {
        "name": "test-frontend-ui",
        "timestamp": now_iso(),
        "passed": all(item["passed"] for item in checks),
        "checks": checks,
    }
    save_json(ARTIFACTS_DIR / "test-frontend-ui.json", payload)
    for item in checks:
        status = "ok" if item["passed"] else "fail"
        print(f"[{status}] {item['name']} {item['detail']}")
    return 0 if payload["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())