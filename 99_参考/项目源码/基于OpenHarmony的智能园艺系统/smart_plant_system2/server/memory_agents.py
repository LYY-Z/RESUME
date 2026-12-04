"""
memory_agents.py — 记忆智能体（E5）

包含：
  - MemoryAgent（E5-1）: 情景记忆增强 RAG，在 process_event 前注入传感器历史和操作历史
  - LearningAgent（E5-2）: 软性阈值自动优化，每 24 小时分析历史数据，通过 LLM 建议调整 care_rules

职责分工：
  - MemoryAgent.enrich_sensor_context()  → 返回最近 N 条传感器摘要，注入 rag_context
  - MemoryAgent.enrich_action_context()  → 返回最近 N 条操作记录，防止重复动作
  - LearningAgent.start()               → 定时任务（asyncio task），每 24h 运行一次学习周期
  - LearningAgent._run_learning_cycle() → 统计 → LLM 建议 → 安全验证 → 写入 → 广播
"""

import asyncio
import ast
import json
import re
import logging
import time
from typing import Callable, Dict, List, Optional

from 基于OpenHarmony的智能园艺系统.smart_plant_system2.server.llm_client import call_zhipu

logger = logging.getLogger(__name__)


def _extract_first_braced_block(text: str) -> str:
    start = text.find("{")
    if start < 0:
        return text
    depth = 0
    for index in range(start, len(text)):
        char = text[index]
        if char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                return text[start:index + 1]
    return text[start:]


class MemoryAgent:
    """
    E5-1: 情景记忆增强智能体。

    在每次 process_event 之前，从 sensor_records 和 action_logs 检索最近历史，
    生成结构化摘要注入 rag_context，帮助 Care/Alert Node 避免重复建议。

    Token 控制：最多注入 MAX_CONTEXT_CHARS 字符，避免 LLM 上下文溢出。
    """

    MAX_CONTEXT_CHARS = 2000   # 注入文本总长度上限
    HISTORY_WINDOW = 10        # 情景记忆窗口：最近 N 条传感器记录

    def __init__(self, memory_store):
        """
        Args:
            memory_store: MemoryStore 实例（memory_store.py）
        """
        self.memory_store = memory_store

    async def enrich_sensor_context(self, plant_id: str = "default") -> List[Dict]:
        """
        检索最近 HISTORY_WINDOW 条传感器记录，生成时序摘要。
        返回格式与 search_knowledge 一致，可直接合并到 rag_context。

        示例返回：
            [{"title": "传感器历史", "content": "[14:30] 温度25.3°C 湿度60.2% 土壤45.1% 光照520Lux；..."}]
        """
        if not self.memory_store or not self.memory_store._pool:
            return []
        try:
            rows = await self.memory_store._pool.fetch(
                "SELECT air_temp, air_humidity, soil_moisture, light_intensity, "
                "watering, recorded_at "
                "FROM sensor_records WHERE plant_id = $1 "
                "ORDER BY recorded_at DESC LIMIT $2",
                plant_id,
                self.HISTORY_WINDOW,
            )
            if not rows:
                return []

            parts = []
            total = 0
            for r in rows:
                entry = (
                    f"[{r['recorded_at'].strftime('%H:%M')}] "
                    f"温度{r['air_temp']:.1f}°C "
                    f"湿度{r['air_humidity']:.1f}% "
                    f"土壤{r['soil_moisture']:.1f}% "
                    f"光照{r['light_intensity']:.0f}Lux"
                    f"{' 浇水中' if r['watering'] else ''}"
                )
                total += len(entry)
                if total > self.MAX_CONTEXT_CHARS:
                    break
                parts.append(entry)

            summary = "历史传感器（近{}条）：{}".format(len(parts), "；".join(parts))
            return [{"title": "传感器历史", "content": summary, "category": "episodic"}]

        except Exception as e:
            logger.error(f"[MemoryAgent] enrich_sensor_context: {e}")
            return []

    async def enrich_action_context(self, plant_id: str = "default") -> List[Dict]:
        """
        检索最近 5 条成功执行的动作，注入"历史操作经验"上下文。
        帮助 Care Agent 避免在短时间内重复触发浇水等操作。

        示例返回：
            [{"title": "历史操作记录", "content": "[04-29 14:30] sensor_update: water_pump start；..."}]
        """
        if not self.memory_store or not self.memory_store._pool:
            return []
        try:
            rows = await self.memory_store._pool.fetch(
                "SELECT trigger_type, action_detail, created_at "
                "FROM action_logs "
                "WHERE plant_id = $1 AND outcome = 'executed' "
                "ORDER BY created_at DESC LIMIT 5",
                plant_id,
            )
            if not rows:
                return []

            parts = []
            for r in rows:
                detail = r["action_detail"] or {}
                if isinstance(detail, str):
                    try:
                        detail = json.loads(detail)
                    except Exception:
                        detail = {}
                cmds = detail.get("commands", [])
                cmd_str = ", ".join(
                    f"{c.get('device')} {c.get('action')}" for c in cmds
                )
                parts.append(
                    f"[{r['created_at'].strftime('%m-%d %H:%M')}] "
                    f"{r['trigger_type']}: {cmd_str or '无指令'}"
                )

            return [{"title": "历史操作记录", "content": "；".join(parts), "category": "action"}]

        except Exception as e:
            logger.error(f"[MemoryAgent] enrich_action_context: {e}")
            return []


class LearningAgent:
    """
    E5-2: 软性阈值自动优化 Learning Agent。

    运行模式：asyncio 后台 task，每 INTERVAL_HOURS 小时执行一次学习周期。

    学习周期（_run_learning_cycle）步骤：
      1. _fetch_stats()       → 从 sensor_records 计算 7 天统计摘要
      2. _ask_llm(stats)     → GLM-4-flash 分析统计，建议新阈值（JSON 输出）
      3. _validate_rule()    → 安全边界验证，防止 LLM 幻觉写入极端值
      4. _write_rule()       → UPSERT 写入 care_rules 表
      5. broadcast + 刷新缓存 → 通知前端 rule_updated，刷新 MemoryStore 本地缓存

    数据充分性保护：记录数 < MIN_RECORDS 时跳过（避免数据不足导致的错误建议）。
    """

    INTERVAL_HOURS = 24    # 学习周期（小时）
    ANALYSIS_DAYS  = 7     # 分析最近 N 天数据
    MIN_RECORDS    = 100   # 最少记录数（不足则跳过本次周期）

    def __init__(
        self,
        api_key: str,
        memory_store,
        rule_engine,
        broadcast_callback: Optional[Callable] = None,
    ):
        """
        Args:
            api_key:            智谱 AI API Key
            memory_store:       MemoryStore 实例
            rule_engine:        RuleEngine 实例（用于读取 SOFT_DEFAULTS/HARD_LIMITS）
            broadcast_callback: 异步回调，用于广播 rule_updated 消息给前端
        """
        self.api_key = api_key
        self.memory_store = memory_store
        self.rule_engine = rule_engine
        self.broadcast_callback = broadcast_callback
        self._running = False
        self.last_learn_time = None
        self.last_data_count = 0
        self.last_adjust_count = 0

    async def start(self) -> None:
        """
        启动定时学习循环。
        在 server.py 的 asyncio 事件循环中以 ensure_future 启动：
            asyncio.ensure_future(self.learning_agent.start())
        """
        self._running = True
        logger.info(f"[LearningAgent] Started, interval={self.INTERVAL_HOURS}h")
        while self._running:
            try:
                await self._run_learning_cycle()
            except Exception as e:
                logger.error(f"[LearningAgent] Cycle error: {e}")
            # 分钟级检查，便于快速响应 stop() 信号
            for _ in range(self.INTERVAL_HOURS * 3600):
                if not self._running:
                    break
                await asyncio.sleep(1)

    async def stop(self) -> None:
        """停止学习循环"""
        self._running = False
        logger.info("[LearningAgent] Stopped")

    async def _run_learning_cycle(self) -> None:
        """单次完整学习周期"""
        if not self.memory_store or not self.memory_store._pool:
            logger.info("[LearningAgent] No DB, skipping cycle")
            return

        # Step 1: 统计摘要
        stats = await self._fetch_stats()
        if stats is None:
            return
        self.last_data_count = int(stats.get("samples", 0) or 0)

        # Step 2: LLM 建议
        new_rules = await self._ask_llm(stats)
        if not new_rules:
            return

        # Step 3: 安全验证 + Step 4: 写入
        written = []
        for key, value in new_rules.items():
            if self._validate_rule(key, value):
                await self._write_rule(key, float(value))
                written.append({"key": key, "value": value})

        if not written:
            logger.info("[LearningAgent] No rules updated after validation")
            return

        logger.info(f"[LearningAgent] Updated rules: {written}")
        self.last_learn_time = time.time()
        self.last_adjust_count = len(written)

        thresholds = {}
        try:
            thresholds = await self.memory_store.load_care_rules()
        except Exception:
            thresholds = {}

        # Step 5: 广播前端
        if self.broadcast_callback:
            try:
                await self.broadcast_callback({
                    "type": "rule_updated",
                    "data": {
                        "updated_rules": written,
                        "analysis_days": self.ANALYSIS_DAYS,
                        "thresholds": thresholds,
                        "timestamp": time.time(),
                    },
                })
                await self.broadcast_callback({
                    "type": "learning_status",
                    "data": {
                        "status": "done",
                        "last_learn_time": datetime.fromtimestamp(self.last_learn_time).strftime("%Y-%m-%d %H:%M:%S"),
                        "message": "学习完成",
                        "thresholds": thresholds,
                        "data_count": self.last_data_count,
                        "adj_count": self.last_adjust_count,
                    },
                })
            except Exception as e:
                logger.warning(f"[LearningAgent] broadcast failed: {e}")

        # Step 5b: 刷新 MemoryStore 程序记忆缓存
        try:
            if not thresholds:
                await self.memory_store.load_care_rules()
        except Exception:
            pass

    async def _fetch_stats(self) -> Optional[Dict]:
        """
        从 sensor_records 计算 ANALYSIS_DAYS 天的统计摘要。
        返回 None 表示数据不足（< MIN_RECORDS 条）。
        """
        try:
            row = await self.memory_store._pool.fetchrow(
                """
                SELECT
                    COUNT(*)                             AS n,
                    AVG(soil_moisture)                   AS soil_avg,
                    STDDEV(soil_moisture)                AS soil_std,
                    PERCENTILE_CONT(0.1) WITHIN GROUP (ORDER BY soil_moisture) AS soil_p10,
                    PERCENTILE_CONT(0.9) WITHIN GROUP (ORDER BY soil_moisture) AS soil_p90,
                    AVG(air_temp)                        AS temp_avg,
                    PERCENTILE_CONT(0.9) WITHIN GROUP (ORDER BY air_temp)      AS temp_p90,
                    SUM(CASE WHEN watering THEN 1 ELSE 0 END)                  AS water_count
                FROM sensor_records
                WHERE recorded_at > NOW() - INTERVAL '%s days'
                """ % self.ANALYSIS_DAYS
            )
            if not row or row["n"] < self.MIN_RECORDS:
                logger.info(
                    f"[LearningAgent] Insufficient data: "
                    f"{row['n'] if row else 0} records (need {self.MIN_RECORDS})"
                )
                return None
            return dict(row)
        except Exception as e:
            logger.error(f"[LearningAgent] _fetch_stats: {e}")
            return None

    async def _ask_llm(self, stats: Dict) -> Optional[Dict[str, float]]:
        """
        调用 GLM-4-flash 分析统计数据，返回建议的新阈值字典。
        使用 run_in_executor 避免阻塞 asyncio 事件循环。
        """
        from 基于OpenHarmony的智能园艺系统.smart_plant_system2.server.rule_engine import HARD_LIMITS, SOFT_DEFAULTS

        prompt = (
            f"你是植物养护专家，分析过去{self.ANALYSIS_DAYS}天的传感器统计数据，"
            f"为植物优化告警阈值。\n"
            f"统计数据：{json.dumps(stats, ensure_ascii=False, default=str)}\n"
            f"当前默认阈值：{json.dumps(SOFT_DEFAULTS, ensure_ascii=False)}\n"
            f"硬性安全边界（不可超越）：{json.dumps(HARD_LIMITS, ensure_ascii=False)}\n"
            f"请返回 JSON 格式的建议调整值，只包含需要调整的字段，例如：\n"
            f'{{"soil_moisture_low": 28.0, "air_temp_warn": 34.0}}\n'
            f"注意：soil_moisture_low 必须在 [15, 50] 之间，air_temp_warn 必须在 [25, 40] 之间。"
        )
        loop = asyncio.get_event_loop()
        resp = ""
        try:
            resp = await loop.run_in_executor(
                None,
                lambda: call_zhipu(
                    [{"role": "user", "content": prompt}],
                    self.api_key,
                    run_name="learning-agent",
                ),
            )
            if not resp:
                return None
            cleaned = resp.strip()
            if cleaned.startswith("```"):
                cleaned = re.sub(r"^```[a-zA-Z0-9_-]*\s*", "", cleaned)
                cleaned = re.sub(r"\s*```$", "", cleaned)
            cleaned = _extract_first_braced_block(cleaned)
            try:
                parsed = json.loads(cleaned)
            except json.JSONDecodeError:
                parsed = ast.literal_eval(cleaned)
            if isinstance(parsed, dict):
                return {k: float(v) for k, v in parsed.items() if isinstance(v, (int, float))}
        except Exception as e:
            logger.warning(
                f"[LearningAgent] LLM parse error: {e}, raw: {resp[:100] if resp else ''}"
            )
        return None

    def _validate_rule(self, key: str, value: float) -> bool:
        """
        安全边界验证：防止 LLM 幻觉写入极端值。
        只允许预定义字段，且值必须在合理范围内。
        """
        bounds = {
            "soil_moisture_low":        (15.0, 50.0),
            "soil_moisture_high":       (60.0, 85.0),
            "detection_confidence_min": (0.5,  0.95),
            "air_temp_warn":            (25.0, 40.0),
        }
        if key not in bounds:
            return False
        lo, hi = bounds[key]
        if not (lo <= value <= hi):
            logger.warning(
                f"[LearningAgent] Rule {key}={value} out of bounds [{lo}, {hi}], rejected"
            )
            return False
        return True

    async def _write_rule(self, key: str, value: float) -> None:
        """将验证通过的规则 UPSERT 写入 care_rules 表"""
        await self.memory_store._pool.execute(
            """INSERT INTO care_rules (plant_id, rule_key, rule_value, updated_at)
               VALUES ('default', $1, $2, NOW())
               ON CONFLICT (plant_id, rule_key)
               DO UPDATE SET rule_value = $2, updated_at = NOW()""",
            key,
            value,
        )
