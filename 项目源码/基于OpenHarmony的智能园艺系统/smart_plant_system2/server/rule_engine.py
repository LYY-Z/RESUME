"""
规则引擎 - 安全验证层
职责：
  1. 硬性保护阈值（不可被 LLM 覆盖）
  2. LLM 输出白名单校验
  3. 快速路径判断（fast_path）
"""

import logging
from typing import Dict, List, Optional

logger = logging.getLogger(__name__)


# ─────────────────────────────────────────────
# 硬性保护阈值（写死，任何代码不得动态修改）
# ─────────────────────────────────────────────
HARD_LIMITS = {
    "soil_moisture_min": 10.0,   # 低于此值立即浇水
    "soil_moisture_max": 90.0,   # 高于此值立即停止浇水
    "air_temp_critical": 45.0,   # 高于此值紧急告警+停止所有操作
    "sensor_timeout_sec": 300,   # 超过此秒数无传感器数据则告警
}

# 软性阈值（默认值，Learning Agent 可通过 care_rules 表更新）
SOFT_DEFAULTS = {
    "soil_moisture_low": 30.0,        # 土壤偏干阈值 → 触发 Care Agent
    "soil_moisture_high": 75.0,       # 土壤偏湿阈值 → 触发 Care Agent
    "detection_confidence_min": 0.6,  # 触发 Alert Agent
    "air_temp_warn": 30.0,            # 高温阈值 → 触发 Care Agent
    "air_temp_low": 15.0,             # 低温阈值 → 触发 Care Agent
    "light_intensity_max": 1100.0,    # 强光阈值 → 触发 Care Agent
    "light_intensity_min": 100.0,     # 弱光阈值 → 触发 Care Agent
}

# 允许的硬件指令白名单
ALLOWED_DEVICES = {"water_pump"}
ALLOWED_ACTIONS = {"start", "stop"}
WATER_PUMP_MAX_DURATION = 60          # 水泵单次最大运行秒数


class RuleEngine:
    """规则引擎"""

    # ── 快速路径判断 ─────────────────────────────
    def check_fast_path(self, sensor: Dict) -> Optional[Dict]:
        """
        检查是否触发快速路径（跳过 LLM，直接执行）。
        返回 None 表示不触发快速路径。
        返回 dict 表示需要立即执行的指令。
        """
        if not sensor:
            return None

        soil = sensor.get("soil_moisture")
        temp = sensor.get("air_temp")

        if soil is not None and soil < HARD_LIMITS["soil_moisture_min"]:
            logger.warning(
                f"[RuleEngine] FAST PATH: soil_moisture={soil} < "
                f"{HARD_LIMITS['soil_moisture_min']}, start pump"
            )
            return {
                "trigger": "soil_too_dry",
                "commands": [{"device": "water_pump", "action": "start", "duration_sec": 30}],
                "message": f"土壤严重缺水（{soil:.1f}%），已自动启动浇水",
                "severity": "high",
            }

        if soil is not None and soil > HARD_LIMITS["soil_moisture_max"]:
            logger.warning(
                f"[RuleEngine] FAST PATH: soil_moisture={soil} > "
                f"{HARD_LIMITS['soil_moisture_max']}, stop pump"
            )
            return {
                "trigger": "soil_too_wet",
                "commands": [{"device": "water_pump", "action": "stop", "duration_sec": 0}],
                "message": f"土壤水分过多（{soil:.1f}%），已自动停止浇水",
                "severity": "medium",
            }

        if temp is not None and temp > HARD_LIMITS["air_temp_critical"]:
            logger.critical(
                f"[RuleEngine] FAST PATH: air_temp={temp} > "
                f"{HARD_LIMITS['air_temp_critical']}, critical alert"
            )
            return {
                "trigger": "temp_critical",
                "commands": [],
                "message": f"温度危险（{temp:.1f}°C），请立即检查植物环境",
                "severity": "critical",
            }

        return None

    # ── LLM 输出验证 ─────────────────────────────
    def validate_llm_commands(self, commands: List[Dict]) -> List[Dict]:
        """
        验证 LLM 生成的硬件指令，过滤不合法指令。
        返回通过验证的指令列表。
        """
        validated = []
        for cmd in commands:
            device = cmd.get("device", "")
            action = cmd.get("action", "")
            duration = cmd.get("duration_sec", 0)

            if device not in ALLOWED_DEVICES:
                logger.warning(f"[RuleEngine] Rejected command: unknown device '{device}'")
                continue

            if action not in ALLOWED_ACTIONS:
                logger.warning(f"[RuleEngine] Rejected command: unknown action '{action}'")
                continue

            if action == "start" and duration > WATER_PUMP_MAX_DURATION:
                logger.warning(
                    f"[RuleEngine] Clamped duration {duration}s → {WATER_PUMP_MAX_DURATION}s"
                )
                cmd = {**cmd, "duration_sec": WATER_PUMP_MAX_DURATION}

            validated.append(cmd)

        return validated

    # ── 软性阈值检查 ─────────────────────────────
    def check_soft_thresholds(self, sensor: Dict, soft_rules: Dict = None) -> Dict:
        """
        检查软性阈值，返回需要触发哪些 Agent。
        soft_rules: 来自数据库 care_rules 表的动态阈值（可选）
        """
        rules = {**SOFT_DEFAULTS, **(soft_rules or {})}
        result = {
            "trigger_care": False,
            "trigger_alert": False,
            "reasons": [],
        }

        if not sensor:
            return result

        soil = sensor.get("soil_moisture")
        temp = sensor.get("air_temp")
        light = sensor.get("light_intensity")

        if soil is not None and soil < rules["soil_moisture_low"]:
            result["trigger_care"] = True
            result["reasons"].append(f"土壤偏干（{soil:.1f}%）")

        if soil is not None and soil > rules["soil_moisture_high"]:
            result["trigger_care"] = True
            result["reasons"].append(f"土壤过湿（{soil:.1f}%）")

        if temp is not None and temp > rules["air_temp_warn"]:
            result["trigger_care"] = True
            result["reasons"].append(f"温度偏高（{temp:.1f}°C）")

        if temp is not None and temp < rules["air_temp_low"]:
            result["trigger_care"] = True
            result["reasons"].append(f"温度偏低（{temp:.1f}°C）")

        if light is not None and light > rules["light_intensity_max"]:
            result["trigger_care"] = True
            result["reasons"].append(f"光照过强（{light:.0f} lux）")

        if light is not None and light < rules["light_intensity_min"]:
            result["trigger_care"] = True
            result["reasons"].append(f"光照不足（{light:.0f} lux）")

        return result

    # ── 检测结果过滤 ─────────────────────────────
    def filter_detections(self, detections: List[Dict], soft_rules: Dict = None) -> List[Dict]:
        """过滤低置信度检测结果"""
        rules = {**SOFT_DEFAULTS, **(soft_rules or {})}
        configured_min = float(rules["detection_confidence_min"])
        min_conf = min(configured_min, 0.7)
        if min_conf != configured_min:
            logger.info(
                f"[RuleEngine] detection_confidence_min capped to {min_conf:.2f} "
                f"to avoid missing typical disease alerts"
            )
        filtered = [d for d in detections if d.get("confidence", 0) >= min_conf]
        if len(filtered) < len(detections):
            logger.info(
                f"[RuleEngine] Filtered {len(detections) - len(filtered)} "
                f"low-confidence detections"
            )
        return filtered
