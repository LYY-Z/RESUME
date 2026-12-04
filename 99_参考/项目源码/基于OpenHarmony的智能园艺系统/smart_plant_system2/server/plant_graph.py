"""
plant_graph.py — LangGraph 多智能体系统主图（E2）

包含：
  - PlantSystemState: 跨 Node 共享的 TypedDict 状态（16 个字段）
  - 5 个 Node 工厂函数（sensing / supervisor / care / alert / execution）
  - _build_graph(): 编译 LangGraph StateGraph
  - PlantAgentSystem: 系统入口，串联记忆预加载 + 图执行 + 日志写入

数据流（单次事件处理）：
    event → PlantAgentSystem.process_event()
              ├─ 预加载 soft_rules（E3-4）
              ├─ 预加载 rag_context（E3-3，仅检测事件）
              ├─ 情景记忆增强（E5-1）
              └─ graph.astream(state)
                    sensing → [execution | supervisor]
                                              ↓
                                    supervisor → [care | alert | skip]
                    execution / care / alert / skip → END
              └─ 写入 action_logs（E2-5）
              └─ 返回 websocket_broadcast 字典

依赖模块：
  - llm_client.call_zhipu   (LLM HTTP 调用)
  - rule_engine.RuleEngine  (规则引擎)
  - memory_store.MemoryStore (记忆存储)
  - memory_agents.MemoryAgent (情景记忆增强)
"""

import asyncio
import json
import logging
import re
import time
from typing import Any, Callable, Dict, List, Literal, Optional

from 基于OpenHarmony的智能园艺系统.smart_plant_system2.server.llm_client import call_zhipu
from 基于OpenHarmony的智能园艺系统.smart_plant_system2.server.rule_engine import RuleEngine
from 基于OpenHarmony的智能园艺系统.smart_plant_system2.server.memory_agents import MemoryAgent

logger = logging.getLogger(__name__)

DISEASE_SCENE_PATTERN = re.compile(
    r"病|虫|白粉|黑斑|炭疽|红蜘蛛|蚜虫|根腐|灰霉|powdery|spot|anthracnose|spider|aphid|rot|mold",
    re.IGNORECASE,
)

DISEASE_KNOWLEDGE_QUERY_MAP = {
    "powdery_mildew": "白粉病处置",
    "black_spot": "黑斑病处置",
    "anthracnose": "炭疽病处置",
    "red_spider": "红蜘蛛防治",
    "aphid": "蚜虫防治",
}

MEMORY_ENTRY_PATTERN = re.compile(
    r"温度(?P<temp>-?\d+(?:\.\d+)?)°C.*?"
    r"湿度(?P<humidity>-?\d+(?:\.\d+)?)%.*?"
    r"土壤(?P<soil>-?\d+(?:\.\d+)?)%.*?"
    r"光照(?P<light>-?\d+(?:\.\d+)?)Lux"
)


def _extract_event_id(state: Dict[str, Any]) -> str:
    detection = state.get("detection_snapshot", {}) or {}
    sensor = state.get("sensor_snapshot", {}) or {}
    return str(detection.get("event_id") or sensor.get("event_id") or "")


def _summarize_rag_context(rag_context: List[Dict[str, Any]]) -> str:
    if not rag_context:
        return ""
    first = next(
        (item for item in rag_context if item.get("category") in {"disease", "care"}),
        rag_context[0],
    )
    if first.get("category") not in {"disease", "care"}:
        return ""
    title = first.get("title", "")
    content = str(first.get("content", "")).strip()
    if not title and not content:
        return ""
    return f"{title}: {content[:80]}".strip(": ")


def _truncate_text(text: str, limit: int = 120) -> str:
    text = str(text or "").strip()
    if len(text) <= limit:
        return text
    return text[: limit - 1].rstrip() + "…"


def _pick_memory_entries(rag_context: List[Dict[str, Any]]) -> Dict[str, Optional[Dict[str, Any]]]:
    picked = {"semantic": None, "episodic": None, "action": None}
    for item in rag_context or []:
        category = item.get("category")
        if category in {"disease", "care"} and not picked["semantic"]:
            picked["semantic"] = item
        elif category == "episodic" and not picked["episodic"]:
            picked["episodic"] = item
        elif category == "action" and not picked["action"]:
            picked["action"] = item
    return picked


def _build_trend_summary(sensor: Dict[str, Any], rag_context: List[Dict[str, Any]]) -> str:
    picked = _pick_memory_entries(rag_context)
    episode = picked["episodic"] or {}
    action = picked["action"] or {}
    content = str(episode.get("content", ""))
    values = [
        {
            "temp": float(match.group("temp")),
            "humidity": float(match.group("humidity")),
            "soil": float(match.group("soil")),
            "light": float(match.group("light")),
        }
        for match in MEMORY_ENTRY_PATTERN.finditer(content)
    ]
    count = len(values)
    details: List[str] = []

    if count:
        avg_temp = sum(v["temp"] for v in values) / count
        avg_soil = sum(v["soil"] for v in values) / count
        avg_light = sum(v["light"] for v in values) / count
        curr_temp = sensor.get("air_temp")
        curr_soil = sensor.get("soil_moisture")
        curr_light = sensor.get("light_intensity")

        if curr_soil is not None:
            if curr_soil <= avg_soil - 8:
                details.append(f"当前土壤湿度 {curr_soil:.1f}% 低于近期均值 {avg_soil:.1f}%")
            elif curr_soil >= avg_soil + 8:
                details.append(f"当前土壤湿度 {curr_soil:.1f}% 高于近期均值 {avg_soil:.1f}%")

        if curr_temp is not None:
            if curr_temp >= avg_temp + 3:
                details.append(f"当前温度 {curr_temp:.1f}°C 高于近期均值 {avg_temp:.1f}°C")
            elif curr_temp <= avg_temp - 3:
                details.append(f"当前温度 {curr_temp:.1f}°C 低于近期均值 {avg_temp:.1f}°C")

        if curr_light is not None:
            if curr_light >= avg_light + 180:
                details.append(f"当前光照 {curr_light:.0f}Lux 明显强于近期水平")
            elif curr_light <= avg_light - 180:
                details.append(f"当前光照 {curr_light:.0f}Lux 低于近期水平")

        if not details:
            details.append(f"已结合最近 {count} 条历史记录，当前环境整体接近近期波动区间")
    else:
        soil = sensor.get("soil_moisture")
        temp = sensor.get("air_temp")
        if soil is not None or temp is not None:
            details.append(
                f"基于当前传感器快照，土壤湿度 {soil if soil is not None else '--'}%，温度 {temp if temp is not None else '--'}°C"
            )

    action_text = str(action.get("content", "")).strip()
    if action_text:
        details.append("并参考最近执行记录，避免重复或冲突操作")

    return _truncate_text("；".join(details), 180)


def _build_semantic_summary(knowledge_context: List[Dict[str, Any]]) -> str:
    found = [item for item in (knowledge_context or []) if item][:2]
    if not found:
        return ""
    parts = []
    for item in found:
        title = str(item.get("title", "")).strip()
        content = _truncate_text(item.get("content", ""), 100)
        if title and content:
            parts.append(f"{title}：{content}")
        elif title or content:
            parts.append(title or content)
    return "；".join(parts)


def _build_program_summary(soft_rules: Dict[str, Any]) -> str:
    if not soft_rules:
        return ""
    soil_low = soft_rules.get("soil_moisture_low")
    soil_high = soft_rules.get("soil_moisture_high")
    temp_warn = soft_rules.get("air_temp_warn")
    parts = []
    if soil_low is not None:
        parts.append(f"土壤低阈值 {float(soil_low):.0f}%")
    if soil_high is not None:
        parts.append(f"土壤高阈值 {float(soil_high):.0f}%")
    if temp_warn is not None:
        parts.append(f"温度预警 {float(temp_warn):.0f}°C")
    return "；".join(parts)


def _merge_knowledge_context(*groups: List[Dict[str, Any]]) -> List[Dict[str, Any]]:
    merged: List[Dict[str, Any]] = []
    seen = set()
    for group in groups:
        for item in group or []:
            title = str(item.get("title", "")).strip()
            category = str(item.get("category", "")).strip()
            content = str(item.get("content", "")).strip()
            key = (title, category, content[:80])
            if key in seen:
                continue
            seen.add(key)
            merged.append(item)
    return merged


def _derive_alert_commands(sensor: Dict[str, Any], detections: List[Dict[str, Any]]) -> List[Dict[str, Any]]:
    if not detections:
        return []

    commands: List[Dict[str, Any]] = []
    soil = sensor.get("soil_moisture")
    if soil is not None and float(soil) < 40.0:
        commands.append({"device": "water_pump", "action": "start", "duration_sec": 20})
    elif soil is not None and float(soil) > 85.0:
        commands.append({"device": "water_pump", "action": "stop", "duration_sec": 0})
    return commands


def _build_execution_summary(commands: List[Dict[str, Any]]) -> str:
    if not commands:
        return ""
    parts = []
    for cmd in commands:
        device = cmd.get("device", "device")
        action = cmd.get("action", "action")
        duration = cmd.get("duration_sec", 0)
        if device == "water_pump" and action == "start":
            parts.append(f"已向 Hi3861 发送 water_start 指令，持续 {int(duration)} 秒")
        elif device == "water_pump" and action == "stop":
            parts.append("已向 Hi3861 发送 water_stop 指令")
        else:
            parts.append(f"已发送 {device}:{action}")
    return "；".join(parts)


def _build_memory_payload(state: Dict[str, Any], advice_text: str) -> Dict[str, Any]:
    rag_context = state.get("rag_context", []) or []
    knowledge_context = state.get("knowledge_context", []) or []
    soft_rules = state.get("soft_rules", {}) or {}
    sensor = state.get("sensor_snapshot", {}) or {}

    trend_summary = _build_trend_summary(sensor, rag_context)
    semantic_summary = _build_semantic_summary(knowledge_context)
    program_summary = _build_program_summary(soft_rules)
    memory_usage = {
        "episodic": bool(_pick_memory_entries(rag_context)["episodic"] or _pick_memory_entries(rag_context)["action"]),
        "semantic": bool(semantic_summary),
        "procedural": bool(program_summary),
    }

    sections = []
    if trend_summary:
        sections.append(f"历史趋势分析：{trend_summary}")
    if semantic_summary:
        sections.append(f"专业知识引用：{semantic_summary}")
    if advice_text:
        sections.append(f"具体操作建议：{advice_text}")

    return {
        "decision_summary": "\n".join(sections),
        "trend_summary": trend_summary,
        "knowledge_reference": semantic_summary,
        "program_summary": program_summary,
        "memory_usage": memory_usage,
        "memory_details": {
            "episodic": trend_summary,
            "semantic": semantic_summary,
            "procedural": program_summary,
        },
        "soft_rules": dict(soft_rules),
    }


def _build_sensor_knowledge_query(data: Dict[str, Any]) -> str:
    scenario = str(data.get("scenario", "")).strip()
    scene_desc = str(data.get("scene_desc", "")).strip()
    soil = data.get("soil_moisture")
    temp = data.get("air_temp")
    light = data.get("light_intensity")
    humidity = data.get("air_humidity")

    if soil is not None and soil < 30:
        return "土壤干旱养护"
    if soil is not None and soil > 80:
        return "过湿环境处理"
    if temp is not None and temp > 35:
        return "高温环境养护"
    if temp is not None and temp < 15:
        return "低温环境养护"
    if light is not None and light > 1100:
        return "强光环境养护"
    if light is not None and light < 100:
        return "弱光环境养护"
    if (
        soil is not None and 35 <= soil <= 70 and
        temp is not None and 18 <= temp <= 30 and
        light is not None and 200 <= light <= 1000 and
        humidity is not None and 40 <= humidity <= 80
    ):
        return "健康生长维护"
    if scenario:
        scenario_map = {
            "高温环境": "高温环境养护",
            "高温胁迫": "高温环境养护",
            "过湿状态": "过湿环境处理",
            "过湿环境": "过湿环境处理",
            "低温寒冷": "低温环境养护",
            "光照过强": "强光环境养护",
            "光照不足": "弱光环境养护",
            "正常生长周期": "健康生长维护",
        }
        if scenario in scenario_map:
            return scenario_map[scenario]
    return "健康生长维护"


def _looks_like_disease_scene(data: Dict[str, Any]) -> bool:
    text = f"{data.get('scenario', '')} {data.get('scene_desc', '')}".strip()
    return bool(text and DISEASE_SCENE_PATTERN.search(text))

# ─── LangGraph 可选导入 ───────────────────────────────────────────────────────
try:
    from langgraph.graph import StateGraph, END
    from typing_extensions import TypedDict
    LANGGRAPH_AVAILABLE = True
    logger.info("[LangGraph] Available ✓")
except ImportError as _lg_err:
    LANGGRAPH_AVAILABLE = False
    _install_hint = (
        "\n" + "=" * 60 +
        "\n  ❌ LangGraph 未安装！多智能体功能将降级为规则引擎模式。" +
        "\n  请运行以下命令安装：" +
        "\n    pip install langgraph>=0.1.0 langgraph-checkpoint>=1.0.0" +
        "\n  或：" +
        "\n    pip install -r requirements.txt" +
        "\n" + "=" * 60
    )
    logger.warning(_install_hint)
    print(_install_hint, flush=True)

    class TypedDict(dict):  # type: ignore
        pass

    END = "__end__"


# ═══════════════════════════════════════════════════════════════════════════════
#  共享状态定义
# ═══════════════════════════════════════════════════════════════════════════════

class PlantSystemState(TypedDict):
    """
    LangGraph 各 Node 之间共享的状态字典（不可变传递，每个 Node 返回更新后的副本）。

    字段说明：
      sensor_snapshot     - TCP 收到的当前传感器数据（air_temp, soil_moisture 等）
      detection_snapshot  - TCP 收到的当前视觉检测数据（detections[], count）
      event_type          - "sensor_update" | "detection_update"
      fast_path           - Sensing Node 判断是否走快速路径（跳过 LLM）
      fast_path_result    - 快速路径时的指令字典（trigger, commands, message, severity）
      soft_threshold_result - Sensing Node 的软性阈值检查结果
      soft_rules          - E3-4: 从 care_rules 表加载的动态软性阈值
    rag_context         - E3-3/E5-1: 语义知识 + 情景历史摘要列表
    knowledge_context   - E3-3: 仅知识库命中的语义记忆列表（前端展示）
      next_agent          - Supervisor 的路由决策："care" | "alert" | "skip"
      care_advice         - Care Node 输出的养护建议文本
      alert_assessment    - Alert Node 输出的病虫害评估文本（含严重程度）
      agent_reasoning     - Supervisor Node 的路由推理说明
      hardware_commands   - 需要执行的硬件指令列表
      websocket_broadcast - 向前端广播的消息字典（result_type, payload）
      require_confirmation - Alert Node 判断是否需要用户二次确认
      confirmation_message - 需要确认时的提示文本
    """
    sensor_snapshot:      Dict[str, Any]
    detection_snapshot:   Dict[str, Any]
    event_type:           str
    analysis_scope:       str
    fast_path:            bool
    fast_path_result:     Optional[Dict[str, Any]]
    soft_threshold_result: Dict[str, Any]
    soft_rules:           Dict[str, Any]
    rag_context:          List[Dict]
    knowledge_context:    List[Dict]
    next_agent:           str
    care_advice:          str
    alert_assessment:     str
    agent_reasoning:      str
    hardware_commands:    List[Dict[str, Any]]
    websocket_broadcast:  Dict[str, Any]
    require_confirmation: bool
    confirmation_message: str
    execution_required: bool
    execution_summary: str
    output_source: str


# ═══════════════════════════════════════════════════════════════════════════════
#  Node 工厂函数
# ═══════════════════════════════════════════════════════════════════════════════

def _make_sensing_node(rule_engine: RuleEngine):
    """
    Sensing Node（E2-1）— 纯规则，不调用 LLM。

    逻辑：
      1. check_fast_path() → 触发硬性规则（土壤极干/极湿/高温）→ fast_path=True
      2. 否则 check_soft_thresholds() + filter_detections() → 判断是否需要 Agent 介入
    """
    def sensing_node(state: PlantSystemState) -> PlantSystemState:
        sensor     = state.get("sensor_snapshot", {})
        detections = state.get("detection_snapshot", {}).get("detections", [])
        soft_rules = state.get("soft_rules", {})
        scope = state.get("analysis_scope", "sensor")

        # detect 作用域只做病害分析，不复用 sensor 快速路径，避免同一事件出现重复 fast 输出。
        if scope != "detect":
            fast = rule_engine.check_fast_path(sensor)
            if fast:
                logger.info(f"[Sensing] Fast path triggered: {fast['trigger']}")
                return {**state, "fast_path": True, "fast_path_result": fast}

        # 软性阈值检查
        soft = {
            "trigger_care": False,
            "trigger_alert": False,
            "reasons": [],
        }
        if scope != "detect":
            soft = rule_engine.check_soft_thresholds(sensor, soft_rules)

        # 检测结果过滤（置信度 < threshold 的结果被丢弃）
        filtered = rule_engine.filter_detections(detections, soft_rules)
        if filtered:
            soft["trigger_alert"] = True
            soft.setdefault("reasons", []).append(
                f"检测到 {len(filtered)} 处病虫害（置信度满足阈值）"
            )

        logger.info(
            f"[Sensing] soft={soft.get('trigger_care')}/{soft.get('trigger_alert')} "
            f"reasons={soft.get('reasons', [])}"
        )
        return {
            **state,
            "fast_path": False,
            "fast_path_result": None,
            "soft_threshold_result": soft,
        }

    return sensing_node


def _make_supervisor_node(api_key: str):
    """
    Supervisor Node（E2-2）— 路由决策，调用 LLM 一次。

    输入：soft_threshold_result（care/alert 布尔 + 原因列表）
    输出：next_agent = "care" | "alert" | "skip"

    若两者均为 False → 直接 skip（不调用 LLM，节省 Token）。
    """
    def supervisor_node(state: PlantSystemState) -> PlantSystemState:
        soft    = state.get("soft_threshold_result", {})
        sensor  = state.get("sensor_snapshot", {})
        tc      = soft.get("trigger_care", False)
        ta      = soft.get("trigger_alert", False)
        reasons = soft.get("reasons", [])

        if not tc and not ta:
            return {**state, "next_agent": "skip", "agent_reasoning": "阈值未触发，无需介入"}

        prompt = (
            "你是智慧植物系统的主管智能体，根据以下信息决定派遣哪个专家智能体。\n"
            f"传感器数据：{json.dumps(sensor, ensure_ascii=False)}\n"
            f"触发原因：{reasons}\n"
            f"需要养护建议（Care）：{tc}，需要病虫害评估（Alert）：{ta}\n"
            "请以 JSON 格式返回路由决策，例如：\n"
            '{"route": "care", "reasoning": "土壤湿度偏低，需要浇水建议"}\n'
            '或 {"route": "alert", "reasoning": "检测到白粉病，需要病害评估"}'
        )
        resp = call_zhipu(
            [{"role": "user", "content": prompt}],
            api_key,
            run_name="supervisor",
        )

        # 默认路由（LLM 失败时）
        route = "alert" if ta else "care"
        reasoning = resp[:80] if resp else "规则触发"

        try:
            parsed = json.loads(resp.strip().strip("```json").strip("```").strip())
            r = parsed.get("route", route)
            if r in ("care", "alert"):
                route = r
            reasoning = parsed.get("reasoning", reasoning)
        except Exception:
            pass

        logger.info(f"[Supervisor] Route → {route}: {reasoning}")
        return {**state, "next_agent": route, "agent_reasoning": reasoning}

    return supervisor_node


def _make_care_node(api_key: str):
    """
    Care Node（E2-3）— 养护建议专家，调用 LLM 一次。

    输入：sensor_snapshot + soft_threshold_result.reasons + rag_context（含历史摘要）
    输出：care_advice（1-2 句养护建议）+ websocket_broadcast（agent_care_advice 消息）
    """
    def care_node(state: PlantSystemState) -> PlantSystemState:
        sensor  = state.get("sensor_snapshot", {})
        reasons = state.get("soft_threshold_result", {}).get("reasons", [])
        rag     = state.get("rag_context", [])
        semantic = state.get("knowledge_context", rag)
        event_id = _extract_event_id(state)

        # 从 rag_context 中拼接知识参考（最多取前 2 条，控制 Token）
        rag_text = "".join(
            f"\n[知识参考] {d.get('title', '')}: {d.get('content', '')[:100]}"
            for d in rag[:2]
        )

        prompt = (
            "你是植物养护专家，根据传感器数据给出简洁的养护建议。\n"
            f"传感器：{json.dumps(sensor, ensure_ascii=False)}\n"
            f"触发原因：{reasons}{rag_text}\n"
            "请给出 1-2 句养护建议（≤80字），直接说建议，不需要解释分析过程。"
        )
        advice = call_zhipu(
            [{"role": "user", "content": prompt}],
            api_key,
            run_name="care",
        )

        # LLM 失败时的降级建议
        if not advice:
            temp = sensor.get("air_temp", "?")
            mois = sensor.get("soil_moisture", "?")
            advice = f"当前温度 {temp}°C，土壤湿度 {mois}%，请关注植物状态。"

        memory_payload = _build_memory_payload(state, advice)

        logger.info(f"[Care] {advice[:60]}")
        return {
            **state,
            "care_advice": advice,
            "websocket_broadcast": {
                "result_type": "broadcast",
                "payload": {
                    "type": "agent_care_advice",
                    "data": {
                        "advice": advice,
                        "sensor": sensor,
                        "reasons": reasons,
                        "event_id": event_id,
                        "input_source": state.get("output_source", state.get("event_type", "sensor_update")),
                        "rag_context": _summarize_rag_context(semantic),
                        "timestamp": time.time(),
                        **memory_payload,
                    },
                },
            },
        }

    return care_node


def _make_alert_node(api_key: str, rule_engine: RuleEngine):
    """
    Alert Node（E2-4）— 病虫害评估专家，调用 LLM 一次。

    输入：detection_snapshot + sensor_snapshot + rag_context
    输出：alert_assessment（严重程度 + 建议）+ websocket_broadcast（agent_alert 消息）
          若 need_confirm=True，额外输出 require_confirmation=True

    LLM 返回格式：{"severity": "轻微|中等|严重", "advice": "...", "need_confirm": false}
    """
    def alert_node(state: PlantSystemState) -> PlantSystemState:
        detection = state.get("detection_snapshot", {})
        sensor    = state.get("sensor_snapshot", {})
        soft_rules = state.get("soft_rules", {})
        event_id = _extract_event_id(state)
        dets = rule_engine.filter_detections(
            detection.get("detections", []), soft_rules
        )
        rag = state.get("rag_context", [])
        semantic = state.get("knowledge_context", rag)
        rag_text = "".join(
            f"\n[知识参考] {d.get('title', '')}: {d.get('content', '')[:100]}"
            for d in rag[:2]
        )

        prompt = (
            "你是植物病虫害评估专家，需要综合传感器数据和视觉检测结果给出联合告警。\n"
            f"检测结果（已过滤低置信度）：{json.dumps(dets[:3], ensure_ascii=False)}\n"
            f"传感器数据：{json.dumps(sensor, ensure_ascii=False)}{rag_text}\n"
            "请明确说明环境风险、病害风险和处置动作，给出一段综合建议。\n"
            "请以 JSON 格式返回评估结果：\n"
            '{"severity": "轻微|中等|严重", "advice": "综合处置建议（≤140字）", "need_confirm": false}\n'
            "need_confirm 为 true 表示需要用户二次确认才能执行（仅严重病害时使用）。"
        )
        resp = call_zhipu(
            [{"role": "user", "content": prompt}],
            api_key,
            run_name="alert",
        )

        # 默认值（LLM 失败时）
        severity     = "中等"
        advice       = "发现植物异常，请检查叶片，必要时喷洒药物。"
        need_confirm = False

        try:
            parsed = json.loads(resp.strip().strip("```json").strip("```").strip())
            severity     = parsed.get("severity", severity)
            advice       = parsed.get("advice", advice)
            need_confirm = bool(parsed.get("need_confirm", False))
        except Exception:
            if resp:
                advice = resp[:100]

        commands = rule_engine.validate_llm_commands(_derive_alert_commands(sensor, dets))
        execution_summary = _build_execution_summary(commands)
        memory_payload = _build_memory_payload(state, advice)
        if execution_summary:
            memory_payload["execution_summary"] = execution_summary

        logger.info(f"[Alert] {severity}: {advice[:60]}")
        base_state = {
            **state,
            "alert_assessment":  f"[{severity}] {advice}",
            "require_confirmation":  need_confirm,
            "confirmation_message":  advice if need_confirm else "",
            "hardware_commands": commands,
            "execution_required": bool(commands),
            "execution_summary": execution_summary,
        }

        if commands:
            return {
                **base_state,
                "websocket_broadcast": {},
            }

        return {
            **base_state,
            "websocket_broadcast": {
                "result_type": "broadcast",
                "payload": {
                    "type": "agent_alert",
                    "data": {
                        "severity": severity,
                        "advice": advice,
                        "detections": dets,
                        "need_confirm": need_confirm,
                        "event_id": event_id,
                        "input_source": state.get("output_source", state.get("event_type", "detection_update")),
                        "rag_context": _summarize_rag_context(semantic),
                        "timestamp": time.time(),
                        **memory_payload,
                    },
                },
            },
        }

    return alert_node


def _make_execution_node(rule_engine: RuleEngine):
    """
    Execution Node（E2-5）— 快速路径硬件指令执行。

    仅在 fast_path=True 时生效，将 fast_path_result 中的指令经白名单验证后
    打包为 hardware_command result_type，供 AgentBridge result_consumer 转发给 TCP。
    """
    def execution_node(state: PlantSystemState) -> PlantSystemState:
        if state.get("fast_path") and state.get("fast_path_result"):
            fp   = state["fast_path_result"]
            cmds = rule_engine.validate_llm_commands(fp.get("commands", []))
            event_id = _extract_event_id(state)
            semantic = state.get("knowledge_context", state.get("rag_context", []))
            memory_payload = _build_memory_payload(state, fp.get("message", ""))
            logger.info(f"[Execution] Fast path commands: {cmds}")
            return {
                **state,
                "hardware_commands": cmds,
                "websocket_broadcast": {
                    "result_type": "broadcast",
                    "payload": {
                        "type": "agent_fast_action",
                        "data": {
                            "message":   fp.get("message", ""),
                            "commands":  cmds,
                            "severity":  fp.get("severity"),
                            "event_id":  event_id,
                            "input_source": state.get("output_source", state.get("event_type", "sensor_update")),
                            "rag_context": _summarize_rag_context(semantic),
                            "timestamp": time.time(),
                            **memory_payload,
                        },
                    },
                },
            }
        if state.get("hardware_commands") and state.get("alert_assessment"):
            event_id = _extract_event_id(state)
            advice = state.get("alert_assessment", "")
            if advice.startswith("[") and "] " in advice:
                advice = advice.split("] ", 1)[1]
            commands = rule_engine.validate_llm_commands(state.get("hardware_commands", []))
            memory_payload = _build_memory_payload(state, advice)
            execution_summary = state.get("execution_summary") or _build_execution_summary(commands)
            if execution_summary:
                memory_payload["execution_summary"] = execution_summary
            return {
                **state,
                "hardware_commands": commands,
                "websocket_broadcast": {
                    "result_type": "broadcast",
                    "payload": {
                        "type": "agent_execution_result",
                        "data": {
                            "message": advice,
                            "severity": state.get("alert_assessment", "").split("]", 1)[0].lstrip("[") if state.get("alert_assessment") else "",
                            "commands": commands,
                            "event_id": event_id,
                            "input_source": state.get("output_source", state.get("event_type", "detection_update")),
                            "route": "alert_execution",
                            "timestamp": time.time(),
                            **memory_payload,
                        },
                    },
                },
            }
        return state

    return execution_node


def _skip_node(state: PlantSystemState) -> PlantSystemState:
    """Skip Node — 阈值未触发时直接返回，不广播也不执行硬件指令"""
    reason = state.get("agent_reasoning") or "阈值未触发，无需介入"
    event_id = _extract_event_id(state)
    semantic = state.get("knowledge_context", state.get("rag_context", []))
    memory_payload = _build_memory_payload(state, reason)
    if state.get("suppress_skip_log"):
        logger.debug(f"[Skip] Suppressed provisional skip for event {event_id or 'unknown'}: {reason}")
    else:
        logger.info(f"[Skip] {reason}")
    return {
        **state,
        "websocket_broadcast": {
            "result_type": "broadcast",
            "payload": {
                "type": "agent_skip",
                "data": {
                    "reason": reason,
                    "event_id": event_id,
                    "input_source": state.get("output_source", state.get("event_type", "sensor_update")),
                    "rag_context": _summarize_rag_context(semantic),
                    "timestamp": time.time(),
                    **memory_payload,
                },
            },
        },
        "hardware_commands": [],
    }


# ═══════════════════════════════════════════════════════════════════════════════
#  路由函数
# ═══════════════════════════════════════════════════════════════════════════════

def _route_after_sensing(state: PlantSystemState) -> Literal["execution", "supervisor"]:
    """Sensing Node 后的路由：fast_path → execution，否则 → supervisor"""
    return "execution" if state.get("fast_path") else "supervisor"


def _route_after_supervisor(state: PlantSystemState) -> Literal["care", "alert", "skip"]:
    """Supervisor Node 后的路由：由 next_agent 字段决定"""
    return state.get("next_agent", "skip")


def _route_after_alert(state: PlantSystemState) -> Literal["execution", "done"]:
    return "execution" if state.get("execution_required") else "done"


# ═══════════════════════════════════════════════════════════════════════════════
#  图编译
# ═══════════════════════════════════════════════════════════════════════════════

def _build_graph(api_key: str, rule_engine: RuleEngine):
    """
    编译 LangGraph StateGraph。
    LangGraph 未安装时返回 None（系统降级为规则引擎 fallback）。

    图结构：
        START → sensing
        sensing  →(fast_path)→ execution → END
        sensing  →(normal)→   supervisor
        supervisor →(care)→   care  → END
        supervisor →(alert)→  alert → [execution | END]
        supervisor →(skip)→   skip  → END
    """
    if not LANGGRAPH_AVAILABLE:
        return None

    g = StateGraph(PlantSystemState)
    g.add_node("sensing",    _make_sensing_node(rule_engine))
    g.add_node("supervisor", _make_supervisor_node(api_key))
    g.add_node("care",       _make_care_node(api_key))
    g.add_node("alert",      _make_alert_node(api_key, rule_engine))
    g.add_node("execution",  _make_execution_node(rule_engine))
    g.add_node("skip",       _skip_node)

    g.set_entry_point("sensing")
    g.add_conditional_edges(
        "sensing",
        _route_after_sensing,
        {"execution": "execution", "supervisor": "supervisor"},
    )
    g.add_conditional_edges(
        "supervisor",
        _route_after_supervisor,
        {"care": "care", "alert": "alert", "skip": "skip"},
    )
    g.add_conditional_edges(
        "alert",
        _route_after_alert,
        {"execution": "execution", "done": END},
    )
    for node in ("care", "execution", "skip"):
        g.add_edge(node, END)

    compiled = g.compile()
    logger.info("[LangGraph] Graph compiled successfully")
    return compiled


# ═══════════════════════════════════════════════════════════════════════════════
#  系统入口
# ═══════════════════════════════════════════════════════════════════════════════

class PlantAgentSystem:
    """
    多智能体系统入口。
    由 AgentBridge.start_event_consumer() 持续调用 process_event()。

    初始化参数：
        api_key      - 智谱 AI API Key（从 Config.ZHIPU_API_KEY 传入）
        memory_store - MemoryStore 实例（可选，None 时禁用记忆功能）

    外部需赋值的属性：
        status_callback - async callable(node_name: str, status: str)
                          E4-3 节点状态广播，在 WebSocketServer.__init__ 中赋值
    """

    def __init__(self, api_key: str, memory_store=None):
        self.api_key      = api_key
        self.rule_engine  = RuleEngine()
        self.memory_store = memory_store
        self.status_callback: Optional[Callable] = None  # E4-3

        # E5-1: 情景记忆增强（依赖 memory_store）
        self.memory_agent = MemoryAgent(memory_store) if memory_store else None

        # 缓存最近一次 detection_update 数据，供 sensor_update 事件复用
        # 防止传感器事件和检测事件分开处理导致 SKIP + ALERT 双结果
        self._last_detection: Dict = {}
        self._last_detection_time: float = 0.0
        self._last_sensor: Dict = {}
        self._last_sensor_time: float = 0.0
        self._processed_event_ids: Dict[str, float] = {}

        # 编译 LangGraph（LangGraph 未安装时为 None）
        self.graph = _build_graph(api_key, self.rule_engine)

        mode = "LangGraph multi-agent" if self.graph else "rule-only fallback"
        logger.info(f"[PlantAgentSystem] Initialized in {mode} mode")

    async def process_event(self, event: Dict) -> Optional[Dict]:
        """
        处理一条来自 AgentBridge event_queue 的事件。

        Args:
            event: {"event_type": "sensor_update" | "detection_update", "data": {...}}

        Returns:
            websocket_broadcast 字典，或 None（无需广播时）
        """
        etype = event.get("event_type", "")
        data  = event.get("data", {})
        event_id = str(data.get("event_id") or "")

        if event_id:
            self._processed_event_ids = {
                key: ts for key, ts in self._processed_event_ids.items() if time.time() - ts < 60.0
            }

        states: List[Dict[str, Any]] = []

        if etype == "sensor_update":
            self._last_sensor = data
            self._last_sensor_time = time.time()
            sensor_event_id = str(data.get("event_id") or "")
            recent_det = {}
            if self._last_detection and time.time() - self._last_detection_time < 25.0:
                cached_event_id = str(self._last_detection.get("event_id") or "")
                if sensor_event_id and cached_event_id == sensor_event_id:
                    recent_det = self._last_detection

            if recent_det:
                analysis_state = await self._build_analysis_state(data, recent_det)
                scope = analysis_state.get("analysis_scope", "sensor")
                if not self._is_processed(event_id, scope):
                    states.append(analysis_state)
            else:
                if _looks_like_disease_scene(data):
                    logger.info(
                        "[PlantAgentSystem] Hold sensor scene for fused analysis: %s",
                        data.get("scenario") or data.get("scene_desc") or event_id or "unknown",
                    )
                    return None

                analysis_state = await self._build_analysis_state(data, {})
                scope = analysis_state.get("analysis_scope", "sensor")
                if not self._is_processed(event_id, scope):
                    states.append(analysis_state)
        elif etype == "detection_update":
            # 缓存最新检测结果
            self._last_detection = data
            self._last_detection_time = time.time()

            # 无病害检测只用于刷新前端检测面板，不应为同一事件再额外产出一条 SKIP。
            if not data.get("detections"):
                return None

            recent_sensor = {}
            if self._last_sensor and time.time() - self._last_sensor_time < 25.0:
                cached_event_id = str(self._last_sensor.get("event_id") or "")
                detect_event_id = str(data.get("event_id") or "")
                if detect_event_id and cached_event_id == detect_event_id:
                    recent_sensor = self._last_sensor
            if not recent_sensor:
                logger.info(
                    "[PlantAgentSystem] Waiting for sensor_update before routing detection scene %s",
                    data.get("scenario") or data.get("scene_desc") or "unknown",
                )
                return None

            analysis_state = await self._build_analysis_state(recent_sensor, data)
            scope = analysis_state.get("analysis_scope", "detect")

            if self._is_processed(event_id, scope):
                logger.debug(f"[PlantAgentSystem] Skip duplicated processed {scope} event: {event_id}")
                return None

            states.append(analysis_state)
        else:
            logger.debug(f"[PlantAgentSystem] Ignored event type: {etype}")
            return None

        if not states:
            return None

        results = []
        for state in states:
            scope = state.get("analysis_scope", "sensor")
            if event_id:
                self._mark_processed(event_id, scope)
            result = await self._prepare_state_and_run(state)
            results.extend(self._flatten_results(result))

        return self._combine_results(results)

    def _processed_scope_key(self, event_id: str, scope: str) -> str:
        return f"{event_id}:{scope}"

    def _is_processed(self, event_id: str, scope: str) -> bool:
        if not event_id:
            return False
        return self._processed_scope_key(event_id, scope) in self._processed_event_ids

    def _mark_processed(self, event_id: str, scope: str) -> None:
        if not event_id:
            return
        self._processed_event_ids[self._processed_scope_key(event_id, scope)] = time.time()

    async def _load_soft_rules_preview(self) -> Dict[str, Any]:
        if not self.memory_store:
            return {}
        try:
            return await self.memory_store.load_care_rules()
        except Exception as e:
            logger.warning(f"[PlantAgentSystem] preview load_care_rules failed: {e}")
            return {}

    async def _build_analysis_state(self, sensor: Dict, detection: Dict) -> Dict:
        soft_rules = await self._load_soft_rules_preview()
        filtered = self.rule_engine.filter_detections((detection or {}).get("detections", []), soft_rules)
        fast_preview = self.rule_engine.check_fast_path(sensor)
        sensor_soft_preview = {
            "trigger_care": False,
            "trigger_alert": False,
            "reasons": [],
        }
        if not fast_preview:
            sensor_soft_preview = self.rule_engine.check_soft_thresholds(sensor, soft_rules)

        if filtered:
            analysis_scope = "detect" if (fast_preview or not sensor_soft_preview.get("trigger_care")) else "fused"
            state = self._init_state(
                sensor=sensor,
                detection=detection,
                etype="fused_update",
                analysis_scope=analysis_scope,
                output_source="general_update",
            )
        else:
            state = self._init_state(
                sensor=sensor,
                detection={},
                etype="sensor_update",
                analysis_scope="sensor",
                output_source="general_update",
            )

        state["soft_rules"] = soft_rules
        return state

    async def _prepare_state_and_run(self, state: Dict) -> Optional[Dict]:
        etype = state.get("event_type", "")
        scope = state.get("analysis_scope", "sensor")
        sensor_data = state.get("sensor_snapshot", {})
        detection_data = state.get("detection_snapshot", {})

        # ── E3-4: 预加载程序记忆（软性阈值）────────────────────────────────
        if self.memory_store and not state.get("soft_rules"):
            try:
                state["soft_rules"] = await self.memory_store.load_care_rules()
            except Exception as e:
                logger.warning(f"[PlantAgentSystem] load_care_rules failed: {e}")

        state["knowledge_context"] = []

        # ── E3-3: 预加载语义记忆（病害/养护知识）──────────────────────
        if self.memory_store and scope in {"detect", "fused"}:
            try:
                dets = detection_data.get("detections", [])
                disease_class = dets[0]["class"] if dets else None
                disease_query = DISEASE_KNOWLEDGE_QUERY_MAP.get(disease_class, "病虫害处置")
                disease_hits = await self.memory_store.search_knowledge(
                    disease_query, category="disease", top_k=2
                )
                sensor_query = _build_sensor_knowledge_query(sensor_data)
                care_hits = await self.memory_store.search_knowledge(
                    sensor_query, category="care", top_k=2
                )
                state["knowledge_context"] = _merge_knowledge_context(disease_hits, care_hits)
                state["rag_context"] = list(state["knowledge_context"])
            except Exception as e:
                logger.warning(f"[PlantAgentSystem] search_knowledge failed: {e}")
        elif self.memory_store and scope == "sensor":
            try:
                fast_preview = self.rule_engine.check_fast_path(sensor_data)
                if not fast_preview:
                    soft_preview = self.rule_engine.check_soft_thresholds(sensor_data, state.get("soft_rules", {}))
                    if soft_preview.get("trigger_care") or soft_preview.get("trigger_alert"):
                        rag_query = _build_sensor_knowledge_query(sensor_data)
                        state["knowledge_context"] = await self.memory_store.search_knowledge(
                            rag_query, category="care", top_k=3
                        )
                        state["rag_context"] = list(state["knowledge_context"])
            except Exception as e:
                logger.warning(f"[PlantAgentSystem] sensor knowledge search failed: {e}")

        # ── E5-1: 情景记忆增强（传感器历史 + 历史操作）──────────────────
        if self.memory_agent:
            try:
                hist = await self.memory_agent.enrich_sensor_context()
                acts = await self.memory_agent.enrich_action_context()
                state["rag_context"] = state.get("rag_context", []) + hist + acts
            except Exception as e:
                logger.warning(f"[PlantAgentSystem] memory_agent enrich failed: {e}")

        # ── 执行图（astream 逐节点流式，E4-3 实时广播状态）─────────────
        if self.graph:
            return await self._run_graph(state, etype)
        else:
            return self._fallback(state)

    def _flatten_results(self, result: Optional[Dict]) -> List[Dict]:
        if not result:
            return []
        if result.get("result_type") == "multi":
            flat: List[Dict] = []
            for item in result.get("results", []):
                flat.extend(self._flatten_results(item))
            return flat
        return [result]

    def _combine_results(self, results: List[Dict]) -> Optional[Dict]:
        filtered = [item for item in results if item]
        if not filtered:
            return None
        if len(filtered) == 1:
            return filtered[0]
        return {
            "result_type": "multi",
            "results": filtered,
        }

    async def _run_graph(self, state: Dict, etype: str) -> Optional[Dict]:
        """运行 LangGraph 图，逐节点广播状态（E4-3），完成后写入 action_logs（E2-5）"""
        try:
            final_state = dict(state)

            async for chunk in self.graph.astream(state):
                for node_name, node_update in chunk.items():
                    # E4-3: 广播当前活跃节点
                    if self.status_callback:
                        try:
                            await self.status_callback(node_name, "processing")
                        except Exception:
                            pass
                    final_state.update(node_update)

            # 图执行完毕，广播 idle 状态
            if self.status_callback:
                try:
                    await self.status_callback(None, "idle")
                except Exception:
                    pass

            # E2-5: 写入动作日志
            if self.memory_store and final_state.get("hardware_commands"):
                try:
                    await self.memory_store.insert_action_log(
                        "default",
                        etype,
                        {"commands": final_state["hardware_commands"]},
                        final_state.get("sensor_snapshot", {}),
                        final_state.get("detection_snapshot", {}),
                        "executed",
                    )
                except Exception as e:
                    logger.warning(f"[PlantAgentSystem] insert_action_log failed: {e}")

            return self._extract_broadcast(final_state)

        except Exception as e:
            logger.error(f"[PlantAgentSystem] Graph execution error: {e}")
            if self.status_callback:
                try:
                    await self.status_callback(None, "error")
                except Exception:
                    pass
            return self._fallback(state)

    def _init_state(self, sensor: Dict, detection: Dict, etype: str, analysis_scope: str, output_source: str = "general_update") -> Dict:
        """初始化空状态字典（所有字段设为默认值）"""
        return dict(
            sensor_snapshot=sensor,
            detection_snapshot=detection,
            event_type=etype,
            analysis_scope=analysis_scope,
            output_source=output_source,
            fast_path=False,
            fast_path_result=None,
            soft_threshold_result={},
            soft_rules={},
            rag_context=[],
            knowledge_context=[],
            next_agent="skip",
            care_advice="",
            alert_assessment="",
            agent_reasoning="",
            hardware_commands=[],
            websocket_broadcast={},
            require_confirmation=False,
            confirmation_message="",
            execution_required=False,
            execution_summary="",
        )

    def _extract_broadcast(self, state: Dict) -> Optional[Dict]:
        """从最终状态提取结果字典；有硬件命令时同时返回命令与广播。"""
        b = state.get("websocket_broadcast", {})
        payload = b.get("payload")
        commands = state.get("hardware_commands") or []
        if commands:
            return {
                "result_type": "hardware_command",
                "commands": commands,
                "payload": payload,
            }
        return b if payload else None

    def _fallback(self, state: Dict) -> Optional[Dict]:
        """
        LangGraph 不可用 / 图执行出错时的规则引擎降级。
        先检查硬性快速路径，再检查软性阈值，确保 care/skip 消息也能广播。
        """
        sensor = state.get("sensor_snapshot", {})

        # 1. 硬性快速路径（极端情况立即处理）
        fast = self.rule_engine.check_fast_path(sensor)
        if fast:
            cmds = self.rule_engine.validate_llm_commands(fast.get("commands", []))
            event_id = _extract_event_id(state)
            semantic = state.get("knowledge_context", state.get("rag_context", []))
            memory_payload = _build_memory_payload(state, fast["message"])
            return {
                "result_type": "broadcast",
                "payload": {
                    "type": "agent_fast_action",
                    "data": {
                        "message":   fast["message"],
                        "commands":  cmds,
                        "severity":  fast["severity"],
                        "event_id":  event_id,
                        "input_source": state.get("output_source", state.get("event_type", "sensor_update")),
                        "rag_context": _summarize_rag_context(semantic),
                        "timestamp": time.time(),
                        **memory_payload,
                    },
                },
            }

        # 2. 软性阈值检查（温度偏高/土壤偏干 → care 建议）
        soft = self.rule_engine.check_soft_thresholds(sensor, {})
        if soft.get("trigger_care"):
            reasons = []
            soil = sensor.get("soil_moisture")
            temp = sensor.get("air_temp")
            if soil is not None and soil < self.rule_engine.SOFT_DEFAULTS.get("soil_moisture_low", 45):
                reasons.append(f"土壤湿度偏低({soil}%)，建议适量浇水")
            if temp is not None and temp > self.rule_engine.SOFT_DEFAULTS.get("air_temp_warn", 30):
                reasons.append(f"气温偏高({temp}°C)，建议通风降温")
            advice = "；".join(reasons) if reasons else "当前状态需要关注"
            memory_payload = _build_memory_payload(state, advice)
            return {
                "result_type": "broadcast",
                "payload": {
                    "type": "agent_care_advice",
                    "data": {
                        "advice":    advice,
                        "mode":      "fallback_rule",
                        "event_id":  _extract_event_id(state),
                        "input_source": state.get("output_source", state.get("event_type", "sensor_update")),
                        "rag_context": _summarize_rag_context(state.get("knowledge_context", state.get("rag_context", []))),
                        "timestamp": time.time(),
                        **memory_payload,
                    },
                },
            }

        # 3. 无需干预 → skip
        memory_payload = _build_memory_payload(state, "规则引擎降级：无需干预")
        return {
            "result_type": "broadcast",
            "payload": {
                "type": "agent_skip",
                "data": {
                    "reason":    "规则引擎降级：无需干预",
                    "mode":      "fallback_rule",
                    "event_id":  _extract_event_id(state),
                    "input_source": state.get("output_source", state.get("event_type", "sensor_update")),
                    "rag_context": _summarize_rag_context(state.get("knowledge_context", state.get("rag_context", []))),
                    "timestamp": time.time(),
                    **memory_payload,
                },
            },
        }
