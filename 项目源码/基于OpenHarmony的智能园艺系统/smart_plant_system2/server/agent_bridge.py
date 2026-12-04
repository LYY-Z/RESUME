"""
agent_bridge.py — AgentBridge 异步消息桥接层

职责：
  - 维护 event_queue（server.py TCP 线程 → PlantAgentSystem）
  - 维护 result_queue（PlantAgentSystem → server.py asyncio 处理器）
  - 提供线程安全的事件发布接口（供 TCP 线程调用）
  - 提供结果消费接口（路由到硬件指令 / WebSocket 广播 / 确认请求）

设计原则：
  - 零侵入：不依赖具体 Agent 实现，通过依赖注入传入 agent_system
  - 线程安全：publish_event_threadsafe 使用 call_soon_threadsafe
  - 容错：队列满时丢弃最新事件并记录日志（不阻塞 TCP 线程）

再导出说明：
  为保持 server.py 的导入兼容性，本模块重新导出：
    PlantAgentSystem, MemoryStore, LearningAgent

各模块职责：
  agent_bridge.py  → AgentBridge（消息桥接，本文件）
  plant_graph.py   → PlantSystemState + LangGraph 节点 + PlantAgentSystem
  memory_store.py  → MemoryStore（PostgreSQL + pgvector 记忆存储）
  memory_agents.py → MemoryAgent（情景记忆增强）+ LearningAgent（阈值优化）
  llm_client.py    → call_zhipu（GLM-4-flash HTTP 调用 + LangSmith 追踪）
  rule_engine.py   → RuleEngine（硬性保护 + 软性阈值 + LLM 指令白名单）
"""

import asyncio
import logging
from typing import Callable, Optional

logger = logging.getLogger(__name__)

# ── 兼容性再导出（server.py 使用 from agent_bridge import ... 导入）────────────
from 基于OpenHarmony的智能园艺系统.smart_plant_system2.server.plant_graph import PlantAgentSystem          # noqa: F401
from 基于OpenHarmony的智能园艺系统.smart_plant_system2.server.memory_store import MemoryStore              # noqa: F401
from 基于OpenHarmony的智能园艺系统.smart_plant_system2.server.memory_agents import LearningAgent           # noqa: F401


class AgentBridge:
    """
    server.py 在 DataStore 更新后调用 publish_event_threadsafe()。
    LangGraph Agent 消费 event_queue，处理完毕后将结果放入 result_queue。
    server.py 的 asyncio 循环消费 result_queue 并执行硬件指令 / WebSocket 广播。
    """

    def __init__(self):
        self.event_queue: asyncio.Queue = asyncio.Queue(maxsize=100)
        self.result_queue: asyncio.Queue = asyncio.Queue(maxsize=100)
        self._running = False

    # ── 事件发布（线程安全版，供 TCP 线程调用）────
    def publish_event_threadsafe(
        self,
        loop: asyncio.AbstractEventLoop,
        event_type: str,
        data: dict,
    ):
        """
        从非 asyncio 线程安全地发布事件（使用 call_soon_threadsafe）。
        server.py 的 TCP 处理线程调用此方法。
        """
        event = {"event_type": event_type, "data": data}
        loop.call_soon_threadsafe(self._put_event_nowait, event)

    def _put_event_nowait(self, event: dict):
        try:
            self.event_queue.put_nowait(event)
        except asyncio.QueueFull:
            logger.warning(
                f"[Bridge] event_queue full, dropping: {event.get('event_type')}"
            )

    # ── 事件消费（由 LangGraph Agent 循环调用）────
    async def start_event_consumer(self, agent_system):
        """
        持续消费 event_queue，调用 agent_system.process_event()，
        将结果放入 result_queue。
        在 server.py 的 asyncio 事件循环中以 task 形式运行。
        """
        self._running = True
        logger.info("[Bridge] Event consumer started")

        while self._running:
            try:
                event = await asyncio.wait_for(self.event_queue.get(), timeout=1.0)
                try:
                    result = await agent_system.process_event(event)
                    if result:
                        await self.result_queue.put(result)
                except Exception as e:
                    logger.error(f"[Bridge] Agent processing error: {e}")
                finally:
                    self.event_queue.task_done()

            except asyncio.TimeoutError:
                continue
            except Exception as e:
                logger.error(f"[Bridge] Event consumer error: {e}")

    # ── 结果消费（由 server.py asyncio 循环调用）──
    async def start_result_consumer(
        self,
        on_hardware_command: Callable,
        on_broadcast: Callable,
        on_confirmation_required: Callable,
    ):
        """
        持续消费 result_queue，将结果路由到对应处理器。
        在 server.py 的 asyncio 事件循环中以 task 形式运行。
        """
        logger.info("[Bridge] Result consumer started")

        while self._running:
            try:
                result = await asyncio.wait_for(self.result_queue.get(), timeout=1.0)
                await self._dispatch_result(
                    result,
                    on_hardware_command=on_hardware_command,
                    on_broadcast=on_broadcast,
                    on_confirmation_required=on_confirmation_required,
                )

                self.result_queue.task_done()

            except asyncio.TimeoutError:
                continue
            except Exception as e:
                logger.error(f"[Bridge] Result consumer error: {e}", exc_info=True)

    async def _dispatch_result(
        self,
        result: dict,
        on_hardware_command: Callable,
        on_broadcast: Callable,
        on_confirmation_required: Callable,
    ) -> None:
        result_type = result.get("result_type")

        if result_type == "multi":
            for item in result.get("results", []):
                await self._dispatch_result(
                    item,
                    on_hardware_command=on_hardware_command,
                    on_broadcast=on_broadcast,
                    on_confirmation_required=on_confirmation_required,
                )
            return

        if result_type == "hardware_command":
            await on_hardware_command(result)
            if result.get("payload"):
                await on_broadcast(result.get("payload", {}))
            return

        if result_type == "broadcast":
            await on_broadcast(result.get("payload", {}))
            return

        if result_type == "confirmation_required":
            await on_confirmation_required(result)
            return

        payload = result.get("payload")
        if payload:
            await on_broadcast(payload)
        else:
            logger.warning(f"[Bridge] Unknown result_type: {result_type}")

    async def stop(self) -> None:
        """停止事件消费和结果消费循环"""
        self._running = False
        logger.info("[Bridge] Stopped")

    # ── 确认响应（由前端 WebSocket 消息触发）──────────────────────────────────
    async def handle_confirmation_response(
        self, confirmation_id: str, approved: bool
    ) -> None:
        """
        将用户的确认/拒绝结果重新注入 event_queue。
        由 WebSocketServer.handle_message() 处理 agent_confirmation 消息时调用。
        """
        await self.event_queue.put({
            "event_type": "confirmation_response",
            "data": {
                "confirmation_id": confirmation_id,
                "approved": approved,
            },
        })
        logger.info(
            f"[Bridge] Confirmation queued: id={confirmation_id} approved={approved}"
        )


# 以下代码已迁移到独立模块：
# - LangGraph 图 + PlantAgentSystem → plant_graph.py
# - MemoryStore                     → memory_store.py
# - MemoryAgent + LearningAgent     → memory_agents.py
# - call_zhipu + LangSmith          → llm_client.py
