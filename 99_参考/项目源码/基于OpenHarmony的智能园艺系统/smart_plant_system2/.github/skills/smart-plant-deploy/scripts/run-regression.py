from __future__ import annotations

import subprocess
import sys
from pathlib import Path


def main() -> int:
    target = Path(__file__).resolve().parent / "run-tests.py"
    completed = subprocess.run([sys.executable, str(target)], check=False)
    return completed.returncode


if __name__ == "__main__":
    raise SystemExit(main())