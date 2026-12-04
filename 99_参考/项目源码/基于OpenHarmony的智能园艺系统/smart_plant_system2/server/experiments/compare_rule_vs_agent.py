"""
compare_rule_vs_agent.py — E7-1 实验对比分析脚本

功能：从 action_logs 表提取规则路径（fast_path）和 Agent 路径数据，
     计算关键对比指标，输出 CSV + 控制台摘要报告。

指标：
  - 响应延迟（trigger_type 分组）
  - 触发频率（每天触发次数）
  - 误触发率（outcome = 'rejected' 的比例）
  - 指令多样性（unique action_detail 种类）

用法：
  python experiments/compare_rule_vs_agent.py
  python experiments/compare_rule_vs_agent.py --days 14 --output results/e7_compare.csv
"""

import argparse
import asyncio
import json
import os
import sys
from datetime import datetime, timezone

# 确保能 import 上级 server 模块
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from dotenv import load_dotenv
load_dotenv(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), ".env"))


async def fetch_logs(pool, days: int):
    rows = await pool.fetch(
        """
        SELECT
            id, plant_id, trigger_type, action_detail,
            sensor_snapshot, outcome,
            created_at,
            EXTRACT(EPOCH FROM (NOW() - created_at)) AS age_sec
        FROM action_logs
        WHERE created_at > NOW() - INTERVAL '%s days'
        ORDER BY created_at ASC
        """ % days
    )
    return [dict(r) for r in rows]


def classify_path(trigger_type: str) -> str:
    """将 trigger_type 映射为路径类别"""
    if trigger_type in ("fast_path", "sensor_update_fast"):
        return "rule_fast_path"
    elif "agent" in trigger_type.lower() or trigger_type in ("sensor_update", "detection_update"):
        return "multi_agent"
    return "other"


def compute_metrics(logs: list) -> dict:
    from collections import defaultdict, Counter
    import statistics

    groups = defaultdict(list)
    for log in logs:
        path = classify_path(log.get("trigger_type", ""))
        groups[path].append(log)

    report = {}
    for path, entries in groups.items():
        total = len(entries)
        rejected = sum(1 for e in entries if e.get("outcome") == "rejected")
        executed = sum(1 for e in entries if e.get("outcome") == "executed")

        # 统计指令种类多样性
        action_types = []
        for e in entries:
            detail = e.get("action_detail") or {}
            if isinstance(detail, str):
                try:
                    detail = json.loads(detail)
                except Exception:
                    detail = {}
            for cmd in detail.get("commands", []):
                action_types.append(f"{cmd.get('device')}:{cmd.get('action')}")
        unique_actions = len(set(action_types))

        # 每日触发频率（按日期分组）
        dates = set()
        for e in entries:
            ts = e.get("created_at")
            if ts:
                dates.add(ts.date() if hasattr(ts, "date") else str(ts)[:10])
        daily_avg = total / max(len(dates), 1)

        report[path] = {
            "total_triggers":    total,
            "executed":          executed,
            "rejected":          rejected,
            "reject_rate_pct":   round(rejected / total * 100, 1) if total else 0,
            "unique_action_types": unique_actions,
            "active_days":       len(dates),
            "daily_avg_triggers": round(daily_avg, 2),
        }
    return report


def print_report(report: dict, days: int):
    print(f"\n{'='*60}")
    print(f"  E7-1 对比实验报告 — 分析窗口: 最近 {days} 天")
    print(f"{'='*60}")
    headers = ["路径", "触发次数", "执行次数", "拒绝率%", "指令种类", "日均触发"]
    fmt = "{:<20} {:>8} {:>8} {:>8} {:>8} {:>8}"
    print(fmt.format(*headers))
    print("-" * 60)
    for path, m in sorted(report.items()):
        print(fmt.format(
            path,
            m["total_triggers"],
            m["executed"],
            m["reject_rate_pct"],
            m["unique_action_types"],
            m["daily_avg_triggers"],
        ))
    print(f"{'='*60}\n")


def save_csv(report: dict, output: str):
    import csv
    os.makedirs(os.path.dirname(output) if os.path.dirname(output) else ".", exist_ok=True)
    fields = ["path", "total_triggers", "executed", "rejected", "reject_rate_pct",
              "unique_action_types", "active_days", "daily_avg_triggers"]
    with open(output, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        for path, m in report.items():
            w.writerow({"path": path, **m})
    print(f"[E7-1] CSV 已保存: {output}")


async def main(args):
    try:
        import asyncpg
    except ImportError:
        print("需要安装 asyncpg: pip install asyncpg")
        sys.exit(1)

    dsn = os.getenv("DATABASE_URL")
    if not dsn:
        print("未设置 DATABASE_URL 环境变量")
        sys.exit(1)

    pool = await asyncpg.create_pool(dsn, min_size=1, max_size=3)
    logs = await fetch_logs(pool, args.days)
    await pool.close()

    if not logs:
        print(f"[E7-1] 最近 {args.days} 天无动作日志，请确认 action_logs 表有数据")
        return

    report = compute_metrics(logs)
    print_report(report, args.days)

    if args.output:
        save_csv(report, args.output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="E7-1 规则 vs 多智能体对比分析")
    parser.add_argument("--days",   type=int, default=7,  help="分析最近 N 天数据（默认7）")
    parser.add_argument("--output", type=str, default="",  help="输出 CSV 路径（可选）")
    args = parser.parse_args()
    asyncio.run(main(args))
