#!/usr/bin/env python3
"""Public API facade for xarm_ik with pyc-first protected implementation loading."""

from __future__ import annotations

import importlib.util
from pathlib import Path


def _load_solver_module():
    pkg = Path(__file__).resolve().parent
    candidates = (
        pkg / "__pycache__" / "solver.pyc",
        pkg / "solver.py",
    )
    for path in candidates:
        if not path.exists():
            continue
        spec = importlib.util.spec_from_file_location("xarm_ik._solver_impl", path)
        if spec is None or spec.loader is None:
            continue
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module
    raise FileNotFoundError("xarm_ik solver implementation not found (.pyc/.py)")


_solver = _load_solver_module()

XarmIKSolver = _solver.XarmIKSolver
IKResult = _solver.IKResult
get_default_scene_xml = _solver.get_default_scene_xml

__all__ = ["XarmIKSolver", "IKResult", "get_default_scene_xml"]
