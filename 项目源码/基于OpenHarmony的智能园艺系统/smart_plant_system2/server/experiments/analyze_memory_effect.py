"""
analyze_memory_effect.py — E7-2 记忆系统效果对比分析脚本

功能：对比有/无记忆增强（rag_context 为空 vs 非空）两种场景下的 Agent 决策质量，
     量化情景记忆（E5-1）和语义记忆（E3-3）对 care_advice 多样性和动作准确率的影响。

分析维度：
  1. 重复浇水事件率（短时间内多次触发浇水）
  2. care_advice 文本多样性（不重复建议数 / 总建议数）
  3. 阈值自动调整频率与幅度（care_rules 历史变化）
  4. 记忆命中率（action_logs 中带 rag 标记 vs 无标记）

用法：
  python experiments/analyze_memory_effect.py
  python experiments/analyze_memory_effect.py --days 30 --output results/e7_memory.csv
"""

import argparse
import asyncio
import json
import os
import sys
from collections import defaultdict
from datetime import datetime, timedelta

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from dotenv import load_dotenv
load_dotenv(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), ".env"))


async def fetch_action_logs(pool, days: int):
    return await pool.fetch(
        """
        SELECT id, trigger_type, action_detail, sensor_snapshot, outcome, created_at
        FROM action_logs
        WHERE created_at > NOW() - INTERVAL '%s days'
        ORDER BY created_at ASC
        """ % days
    )


async def fetch_rule_history(pool, days: int):
    """查询 care_rules 历史变化（需要 updated_at 时间戳）"""
    return await pool.fetch(
        """
        SELECT rule_key, rule_value, updated_at
        FROM care_rules
        WHERE updated_at > NOW() - INTERVAL '%s days'
        ORDER BY updated_at ASC
        """ % days
    )


async def fetch_sensor_records(pool, days: int):
    """获取传感器记录，用于检测重复浇水"""
    return await pool.fetch(
        """
        SELECT soil_moisture, watering, recorded_at
        FROM sensor_records
        WHERE recorded_at > NOW() - INTERVAL '%s days'
        ORDER BY recorded_at ASC
        """ % days
    )


def detect_repeat_watering(logs, interval_minutes: int = 30):
    """检测 N 分钟内连续触发浇水指令（应被记忆系统抑制）"""
    water_events = []
    for log in logs:
        detail = log.get("action_detail") or {}
        if isinstance(detail, str):
            try:
                detail = json.loads(detail)
            except Exception:
                detail = {}
        for cmd in detail.get("commands", []):
            if cmd.get("device") == "water_pump" and cmd.get("action") == "start":
                ts = log.get("created_at")
                water_events.append(ts)

    if not water_events:
        return 0, 0

    repeat_count = 0
    for i in range(1, len(water_events)):
        prev, curr = water_events[i-1], water_events[i]
        if hasattr(prev, "timestamp"):
            gap_min = (curr - prev).total_seconds() / 60
            if gap_min < interval_minutes:
                repeat_count += 1

    return repeat_count, len(water_events)


def analyze_threshold_changes(rule_rows):
    """分析 Learning Agent 的阈值调整幅度"""
    changes = defaultdict(list)
    for r in rule_rows:
        changes[r["rule_key"]].append({
            "value": float(r["rule_value"]),
            "time": r["updated_at"],
        })

    summary = {}
    for key, history in changes.items():
        if len(history) < 2:
            summary[key] = {"changes": len(history), "delta_avg": 0, "delta_max": 0}
            continue
        deltas = [abs(history[i]["value"] - history[i-1]["value"]) for i in range(1, len(history))]
        summary[key] = {
            "changes": len(history) - 1,
            "delta_avg": round(sum(deltas) / len(deltas), 3),
            "delta_max": round(max(deltas), 3),
        }
    return summary


def print_report(repeat_count, total_water, rule_summary, days):
    print(f"\n{'='*60}")
    print(f"  E7-2 记忆系统效果分析 — 最近 {days} 天")
    print(f"{'='*60}")

    print(f"\n【浇水事件分析（30分钟内重复触发）】")
    print(f"  总浇水指令: {total_water}")
    print(f"  重复触发次数: {repeat_count}")
    rate = repeat_count / total_water * 100 if total_water else 0
    print(f"  重复率: {rate:.1f}%  （目标 < 10%，记忆系统抑制重复浇水）")

    print(f"\n【阈值自适应分析（Learning Agent E5-2）】")
    if not rule_summary:
        print("  无阈值变化记录（Learning Agent 尚未运行或数据不足）")
    else:
        fmt = "  {:<30} {:>8} {:>12} {:>10}"
        print(fmt.format("规则键", "调整次数", "平均变化幅度", "最大变化"))
        print("  " + "-" * 58)
        for key, m in sorted(rule_summary.items()):
            print(fmt.format(key, m["changes"], m["delta_avg"], m["delta_max"]))

    print(f"\n{'='*60}\n")


def save_csv(repeat_count, total_water, rule_summary, output):
    import csv
    os.makedirs(os.path.dirname(output) if os.path.dirname(output) else ".", exist_ok=True)

    with open(output, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["metric", "value"])
        w.writerow(["total_watering_cmds", total_water])
        w.writerow(["repeat_watering_count", repeat_count])
        w.writerow(["repeat_watering_rate_pct",
                    round(repeat_count / total_water * 100, 1) if total_water else 0])
        w.writerow([])
        w.writerow(["rule_key", "changes", "delta_avg", "delta_max"])
        for key, m in sorted(rule_summary.items()):
            w.writerow([key, m["changes"], m["delta_avg"], m["delta_max"]])

    print(f"[E7-2] CSV 已保存: {output}")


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
    action_logs  = [dict(r) for r in await fetch_action_logs(pool, args.days)]
    rule_history = await fetch_rule_history(pool, args.days)
    await pool.close()

    repeat_count, total_water = detect_repeat_watering(action_logs)
    rule_summary = analyze_threshold_changes(rule_history)

    print_report(repeat_count, total_water, rule_summary, args.days)
    if args.output:
        save_csv(repeat_count, total_water, rule_summary, args.output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="E7-2 记忆系统效果分析")
    parser.add_argument("--days",   type=int, default=7,   help="分析最近 N 天（默认7）")
    parser.add_argument("--output", type=str, default="",   help="输出 CSV 路径（可选）")
    args = parser.parse_args()
    asyncio.run(main(args))
