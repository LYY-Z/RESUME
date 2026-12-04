"""
llm_client.py — LLM 调用客户端（智谱 GLM + 可选 LangSmith 追踪）

职责：
  - 封装对智谱 GLM-4-flash API 的 HTTP 请求
  - 可选：通过 LangSmith 记录每次 LLM 调用（E6-2）
  - 在 executor 中以同步方式调用，避免阻塞 asyncio 事件循环

使用方式：
    from llm_client import call_zhipu
    resp = call_zhipu([{"role": "user", "content": "你好"}], api_key="YOUR_KEY")
"""

import logging
import os
import time
from typing import Dict, List

import requests

logger = logging.getLogger(__name__)

# ─── E6-2: LangSmith 可观测性（可选）────────────────────────────────────────
# 设置环境变量 LANGCHAIN_TRACING_V2=true 并填写 LANGCHAIN_API_KEY 后启用
_LS_TRACER = None
if os.getenv("LANGCHAIN_TRACING_V2", "false").lower() == "true":
    try:
        import langsmith  # type: ignore  # noqa: F401
        from langchain_core.tracers.langchain import LangChainTracer  # type: ignore

        _LS_TRACER = LangChainTracer(
            project_name=os.getenv("LANGCHAIN_PROJECT", "smart-plant-agent")
        )
        logger.info("[LangSmith] Tracing enabled")
    except ImportError:
        logger.warning("[LangSmith] langsmith/langchain_core not installed, tracing disabled")


def call_zhipu(
    messages: List[Dict],
    api_key: str,
    model: str = "glm-4-flash",
    run_name: str = "zhipu-llm",
) -> str:
    """
    调用智谱 GLM API（同步，适合在 run_in_executor 中使用）。

    Args:
        messages: OpenAI 兼容的消息列表，例如 [{"role": "user", "content": "..."}]
        api_key:  智谱 AI API Key（从 Config.ZHIPU_API_KEY 传入）
        model:    模型名称，默认 glm-4-flash
        run_name: LangSmith 追踪时的 run 名称，便于区分来源节点

    Returns:
        LLM 回复内容字符串；失败时返回空字符串
    """
    url = "https://open.bigmodel.cn/api/paas/v4/chat/completions"
    headers = {
        "Content-Type": "application/json",
        "Authorization": f"Bearer {api_key}",
    }
    payload = {
        "model": model,
        "messages": messages,
        "max_tokens": 300,
        "temperature": 0.4,
        "stream": False,
    }

    # E6-2: LangSmith run 追踪
    _run_id = None
    if _LS_TRACER:
        try:
            from langsmith import Client as _LSClient  # type: ignore

            _run_id = _LSClient().create_run(
                name=run_name,
                run_type="llm",
                inputs={"messages": messages, "model": model},
                project_name=os.getenv("LANGCHAIN_PROJECT", "smart-plant-agent"),
            ).id
        except Exception:
            _run_id = None

    try:
        resp = requests.post(
            url,
            headers=headers,
            json=payload,
            timeout=30,
            proxies={"http": None, "https": None},
        )
        resp.raise_for_status()
        content = resp.json()["choices"][0]["message"]["content"]

        if _run_id:
            try:
                from langsmith import Client as _LSClient  # type: ignore

                _LSClient().update_run(
                    _run_id, outputs={"content": content}, end_time=time.time()
                )
            except Exception:
                pass

        return content

    except Exception as e:
        logger.error(f"[LLM] ZhipuAI call failed: {e}")
        if _run_id:
            try:
                from langsmith import Client as _LSClient  # type: ignore

                _LSClient().update_run(_run_id, error=str(e), end_time=time.time())
            except Exception:
                pass
        return ""
