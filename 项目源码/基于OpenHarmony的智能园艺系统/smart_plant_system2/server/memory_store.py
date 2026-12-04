"""
memory_store.py — PostgreSQL 记忆存储层（E3）

职责：
  - E3-1: 工作记忆（agent_checkpoints 表，LangGraph Checkpoint）
  - E3-2: 情景记忆（sensor_records 表，传感器历史）
  - E3-3: 语义记忆（plant_knowledge 表 + pgvector，RAG 检索）
  - E3-4: 程序记忆（care_rules 表，软性阈值，可被 LearningAgent 更新）
  - E1-4: BGE-large-zh 本地 Embedding（FlagEmbedding，失败时 ILIKE 降级）

降级策略：
  - 未设置 DATABASE_URL 环境变量 → 内存缓存模式，零崩溃
  - PostgreSQL 连接失败 → 同上
  - FlagEmbedding 未安装 → RAG 降级为 ILIKE 关键词检索

使用方式：
    store = MemoryStore()             # 从环境变量 DATABASE_URL 读取 DSN
    await store.connect()             # 返回 True 表示成功连接数据库
    rules = await store.load_care_rules()
    await store.insert_sensor_record("default", sensor_data)
    docs  = await store.search_knowledge("白粉病处理方法")
    await store.close()
"""

import asyncio
import json
import logging
import os
from typing import Dict, List, Optional

logger = logging.getLogger(__name__)

DEFAULT_KNOWLEDGE_ENTRIES = [
    {
        "title": "白粉病处置",
        "content": "白粉病常表现为叶片表面附着白色粉状霉层，多见于通风不足和叶面潮湿环境。建议尽快清理受感染叶片，配合针对性杀菌处理，并改善空气流通，减少叶面持续潮湿。",
        "category": "disease",
    },
    {
        "title": "黑斑病处置",
        "content": "黑斑病通常表现为叶片出现深色斑点并逐步扩散，严重时会造成叶片发黄脱落。建议及时摘除病叶，保持环境通风，减少叶面滞水，并使用针对性杀菌措施控制扩散。",
        "category": "disease",
    },
    {
        "title": "炭疽病处置",
        "content": "炭疽病常表现为叶片或茎部出现褐色坏死斑，边缘较深，潮湿时更容易蔓延。建议尽快清除病残组织，降低环境湿度，增强通风，并进行针对性杀菌处理。",
        "category": "disease",
    },
    {
        "title": "蚜虫防治",
        "content": "蚜虫多聚集在嫩梢和叶背，表现为叶片卷曲、发黄和分泌蜜露。防治建议：喷洒肥皂水或低毒杀虫剂，并可引入瓢虫等天敌进行生物防治。",
        "category": "disease",
    },
    {
        "title": "红蜘蛛防治",
        "content": "红蜘蛛会造成叶片失绿、发黄并伴随细密网丝，常在干燥高温条件下爆发。防治建议：提高空气湿度，清洗叶背，并喷洒杀螨剂控制虫口密度。",
        "category": "disease",
    },
    {
        "title": "日灼病防治",
        "content": "日灼病表现为叶面出现褐色灼伤斑块，常因强光直射和高温叠加导致。防治建议：及时遮阴，避开午后暴晒，并逐步恢复光照。",
        "category": "disease",
    },
    {
        "title": "灰霉病处置",
        "content": "灰霉病常表现为灰色霉层、花叶腐烂，常在高湿低通风环境出现。防治建议：降低湿度，摘除病部并喷洒针对性杀菌剂。",
        "category": "disease",
    },
    {
        "title": "土壤干旱养护",
        "content": "当盆土持续偏干时，植物容易出现萎蔫、叶片下垂和生长停滞。建议分次补水，让基质恢复均匀湿润，并在强光或高温时段降低蒸腾压力。",
        "category": "care",
    },
    {
        "title": "过湿环境处理",
        "content": "土壤长期过湿会让根系缺氧，增加烂根和病害风险。建议暂停浇水、加强通风，并检查盆土和排水条件，尽量让根部环境恢复透气。",
        "category": "care",
    },
    {
        "title": "高温环境养护",
        "content": "高温环境会显著提高植物蒸腾压力，容易出现卷叶、失水和灼伤。建议增加遮阴和空气流动，必要时适当提升环境湿度，减轻热胁迫。",
        "category": "care",
    },
    {
        "title": "低温环境养护",
        "content": "低温会让植物生长放缓，根系吸水能力下降，并增加冻伤风险。建议减少浇水频率，远离冷风直吹，并采取适度保温措施。",
        "category": "care",
    },
    {
        "title": "强光环境养护",
        "content": "光照过强容易造成叶片灼伤并加快水分蒸发。建议在日照最强时段提供遮阴，让植物接受更柔和的散射光。",
        "category": "care",
    },
    {
        "title": "弱光环境养护",
        "content": "光照不足会导致植株徒长、叶色变浅和整体长势变弱。建议延长补光时间，或移到更明亮但不过曝的位置。",
        "category": "care",
    },
    {
        "title": "健康生长维护",
        "content": "当温度、湿度、土壤和光照都处于适宜范围时，维持稳定养护节奏即可。重点观察新叶状态和盆土干湿变化，避免频繁干预。",
        "category": "care",
    },
]

OBSOLETE_KNOWLEDGE_TITLES = [
    "缺铁性黄化",
    "缺钾性焦边",
]

GENERIC_QUERY_TOKENS = {
    "处置方法", "处置", "方法", "症状", "建议", "养护建议", "养护", "处理", "如何", "需要", "环境"
}

DISEASE_QUERY_ALIASES = {
    "powdery_mildew": ["白粉病", "白粉"],
    "black_spot": ["黑斑病", "黑斑"],
    "anthracnose": ["炭疽病", "炭疽"],
    "red_spider": ["红蜘蛛", "红蜘蛛病"],
    "aphid": ["蚜虫", "蚜虫病"],
    "root_rot": ["根腐病", "烂根"],
    "gray_mold": ["灰霉病", "灰霉"],
    "sunburn": ["日灼病", "日灼"],
    "iron_deficiency": ["缺铁性黄化", "黄化"],
    "potassium_deficiency": ["缺钾性焦边", "焦边"],
}


class MemoryStore:
    """
    四层记忆存储。
    未配置 DATABASE_URL 时自动降级为内存缓存，系统其余功能不受影响。
    """

    def __init__(self, dsn: Optional[str] = None):
        # DSN 优先使用传入参数，其次从环境变量读取
        self.dsn = dsn or os.getenv("DATABASE_URL")
        self._pool = None                            # asyncpg 连接池
        self._care_rules_cache: Dict[str, float] = {}   # 程序记忆本地缓存
        self._knowledge_cache: List[Dict] = list(DEFAULT_KNOWLEDGE_ENTRIES)  # 语义记忆内存降级缓存
        self._embedder = None                        # E1-4: FlagEmbedding 实例（延迟加载）
        self._embedding_dim: int = 0                 # 向量维度（BGE-large-zh = 1024）
        self._sensor_record_count: int = 0
        self._action_log_count: int = 0

    # ─────────────────────────────────────────────────────────
    # 连接管理
    # ─────────────────────────────────────────────────────────

    async def connect(self) -> bool:
        """
        初始化 asyncpg 连接池。
        失败时降级为内存模式并返回 False（不抛出异常）。
        """
        if not self.dsn:
            logger.info("[MemoryStore] No DATABASE_URL, using in-memory fallback")
            return False
        try:
            import asyncpg  # type: ignore

            self._pool = await asyncpg.create_pool(
                self.dsn, min_size=1, max_size=5, timeout=5
            )
            logger.info("[MemoryStore] PostgreSQL connected")
            # E1-4: 异步加载 BGE-large-zh（约需 10-30 秒）
            await asyncio.get_event_loop().run_in_executor(None, self._load_embedder)
            return True
        except Exception as e:
            logger.warning(f"[MemoryStore] PG connect failed: {e}, using in-memory")
            return False

    async def close(self) -> None:
        """关闭连接池"""
        if self._pool:
            await self._pool.close()
            logger.info("[MemoryStore] Connection pool closed")

    @property
    def is_connected(self) -> bool:
        """是否已连接 PostgreSQL"""
        return self._pool is not None

    @property
    def embedding_ready(self) -> bool:
        """BGE embedding 是否已加载"""
        return self._embedder is not None

    def get_stats(self) -> Dict[str, int]:
        """返回数据库写入统计（仅在本进程生命周期内累计）"""
        return {
            "sensor_records": self._sensor_record_count,
            "action_logs": self._action_log_count,
        }

    # ─────────────────────────────────────────────────────────
    # E3-2: 情景记忆（传感器历史）
    # ─────────────────────────────────────────────────────────

    async def insert_sensor_record(self, plant_id: str, sensor: Dict) -> None:
        """
        写入传感器历史记录。
        每次从 TCP 收到传感器数据后调用（由 server.py TCPServer 触发）。

        Args:
            plant_id: 植物标识，默认 "default"
            sensor:   传感器数据字典（air_temp, air_humidity, soil_moisture, light_intensity, watering）
        """
        if not self._pool:
            return
        try:
            await self._pool.execute(
                """INSERT INTO sensor_records
                   (plant_id, air_temp, air_humidity, soil_moisture, light_intensity, watering)
                   VALUES ($1, $2, $3, $4, $5, $6)""",
                plant_id,
                sensor.get("air_temp"),
                sensor.get("air_humidity"),
                sensor.get("soil_moisture"),
                sensor.get("light_intensity"),
                bool(sensor.get("watering", False)),
            )
            self._sensor_record_count += 1
            if self._sensor_record_count % 50 == 0:
                logger.info(
                    f"[MemoryStore] sensor_records written: {self._sensor_record_count}"
                )
        except Exception as e:
            logger.error(f"[MemoryStore] insert_sensor_record: {e}")

    # ─────────────────────────────────────────────────────────
    # E3-4: 程序记忆（软性阈值）
    # ─────────────────────────────────────────────────────────

    async def load_care_rules(self, plant_id: str = "default") -> Dict[str, float]:
        """
        加载软性阈值配置（程序记忆）。
        每次 Agent 处理事件前调用，确保使用最新阈值。

        Returns:
            字典，如 {"soil_moisture_low": 28.0, "air_temp_warn": 33.0}
        """
        if self._pool:
            try:
                rows = await self._pool.fetch(
                    "SELECT rule_key, rule_value FROM care_rules WHERE plant_id = $1",
                    plant_id,
                )
                self._care_rules_cache = {r["rule_key"]: float(r["rule_value"]) for r in rows}
            except Exception as e:
                logger.error(f"[MemoryStore] load_care_rules: {e}")
        return dict(self._care_rules_cache)

    async def upsert_care_rules(self, rules: Dict[str, float], plant_id: str = "default") -> int:
        """
        批量 UPSERT 软性阈值到 care_rules 表。

        Returns:
            更新的规则数量
        """
        if not self._pool:
            return 0
        count = 0
        try:
            for key, value in rules.items():
                await self._pool.execute(
                    """INSERT INTO care_rules (plant_id, rule_key, rule_value, updated_at)
                       VALUES ($1, $2, $3, NOW())
                       ON CONFLICT (plant_id, rule_key)
                       DO UPDATE SET rule_value = $3, updated_at = NOW()""",
                    plant_id,
                    key,
                    float(value),
                )
                self._care_rules_cache[key] = float(value)
                count += 1
            logger.info(f"[MemoryStore] care_rules upserted: {count}")
        except Exception as e:
            logger.error(f"[MemoryStore] upsert_care_rules: {e}")
        return count

    async def ensure_knowledge_entries(self, entries: Optional[List[Dict]] = None) -> int:
        """确保默认病害知识存在，避免向量检索命中空库或无关内容。"""
        entries = list(entries or DEFAULT_KNOWLEDGE_ENTRIES)
        if not self._pool:
            self._knowledge_cache = entries
            return len(entries)

        inserted = 0
        try:
            if OBSOLETE_KNOWLEDGE_TITLES:
                await self._pool.execute(
                    "DELETE FROM plant_knowledge WHERE title = ANY($1::text[])",
                    OBSOLETE_KNOWLEDGE_TITLES,
                )
            for entry in entries:
                exists = await self._pool.fetchval(
                    "SELECT 1 FROM plant_knowledge WHERE title = $1 LIMIT 1",
                    entry["title"],
                )
                if exists:
                    await self._pool.execute(
                        "UPDATE plant_knowledge SET content = $2, category = $3 WHERE title = $1",
                        entry["title"],
                        entry["content"],
                        entry["category"],
                    )
                else:
                    await self._pool.execute(
                        "INSERT INTO plant_knowledge (title, content, category) VALUES ($1, $2, $3)",
                        entry["title"],
                        entry["content"],
                        entry["category"],
                    )
                    inserted += 1
            if inserted:
                logger.info(f"[MemoryStore] knowledge entries inserted: {inserted}")
        except Exception as e:
            logger.error(f"[MemoryStore] ensure_knowledge_entries: {e}")
        return inserted

    # ─────────────────────────────────────────────────────────
    # E2-5 / E7-1: 动作日志
    # ─────────────────────────────────────────────────────────

    async def insert_action_log(
        self,
        plant_id: str,
        trigger_type: str,
        action_detail: Dict,
        sensor: Dict,
        detection: Dict,
        outcome: str = "pending",
    ) -> None:
        """
        记录 Agent 执行的动作（用于 E7 实验分析）。

        Args:
            plant_id:     植物标识
            trigger_type: "fast_path" | "sensor_update" | "detection_update"
            action_detail: 实际执行的指令列表，例如 {"commands": [...]}
            sensor:       触发时的传感器快照
            detection:    触发时的检测快照
            outcome:      "executed" | "rejected" | "pending"
        """
        if not self._pool:
            return
        try:
            await self._pool.execute(
                """INSERT INTO action_logs
                   (plant_id, trigger_type, action_detail, sensor_snapshot,
                    detection_snapshot, outcome)
                   VALUES ($1, $2, $3::jsonb, $4::jsonb, $5::jsonb, $6)""",
                plant_id,
                trigger_type,
                json.dumps(action_detail),
                json.dumps(sensor),
                json.dumps(detection),
                outcome,
            )
            self._action_log_count += 1
            if self._action_log_count % 10 == 0:
                logger.info(
                    f"[MemoryStore] action_logs written: {self._action_log_count}"
                )
        except Exception as e:
            logger.error(f"[MemoryStore] insert_action_log: {e}")

    # ─────────────────────────────────────────────────────────
    # E1-4: BGE 本地 Embedding
    # ─────────────────────────────────────────────────────────

    def _load_embedder(self) -> None:
        """
        同步加载 BGE-large-zh-v1.5 模型（在 executor 中调用，避免阻塞事件循环）。
        模型加载约需 10-30 秒，占用 ~1.5 GB 内存。
        若 FlagEmbedding 未安装或加载失败，静默降级到 ILIKE 关键词检索。
        """
        model_name = os.getenv("BGE_MODEL_NAME", "BAAI/bge-large-zh-v1.5")
        try:
            from FlagEmbedding import FlagModel  # type: ignore

            self._embedder = FlagModel(
                model_name,
                query_instruction_for_retrieval="为这个句子生成表示以用于检索相关文章：",
                use_fp16=True,
            )
            test_vec = self._embedder.encode_queries(["test"])
            self._embedding_dim = int(test_vec.shape[1])
            logger.info(
                f"[MemoryStore] BGE embedder loaded: {model_name} dim={self._embedding_dim}"
            )
        except Exception as e:
            logger.warning(
                f"[MemoryStore] BGE embedder unavailable ({e}), RAG will use ILIKE fallback"
            )
            self._embedder = None

    def embed_query(self, text: str) -> Optional[List[float]]:
        """
        同步编码单条查询文本，返回 float 列表。
        模型未加载时返回 None（调用方需处理降级逻辑）。
        """
        if self._embedder is None:
            return None
        try:
            vec = self._embedder.encode_queries([text])
            return vec[0].tolist()
        except Exception as e:
            logger.error(f"[MemoryStore] embed_query: {e}")
            return None

    async def upsert_knowledge_embedding(self, knowledge_id: int, text: str) -> bool:
        """
        为指定知识条目生成并写入 embedding（离线脚本 embed_knowledge.py 调用）。

        Returns:
            True 表示成功写入
        """
        if not self._pool or self._embedder is None:
            return False
        try:
            loop = asyncio.get_event_loop()
            vec = await loop.run_in_executor(None, self.embed_query, text)
            if vec is None:
                return False
            await self._pool.execute(
                "UPDATE plant_knowledge SET embedding = $1 WHERE id = $2",
                vec,
                knowledge_id,
            )
            return True
        except Exception as e:
            logger.error(f"[MemoryStore] upsert_knowledge_embedding: {e}")
            return False

    # ─────────────────────────────────────────────────────────
    # E3-3: 语义记忆（RAG 知识检索）
    # ─────────────────────────────────────────────────────────

    async def search_knowledge(
        self,
        query: str,
        category: Optional[str] = None,
        top_k: int = 3,
    ) -> List[Dict]:
        """
        语义记忆检索。
        优先使用 pgvector 余弦相似度搜索；无 embedding 时降级 ILIKE 关键词匹配。

        Args:
            query:    查询文本，如 "白粉病如何处置"
            category: 过滤知识类别，如 "disease"（可选）
            top_k:    返回最相关条目数量

        Returns:
            列表，每项为 {"title": "...", "content": "..."}
        """
        normalized_query, keywords = self._normalize_knowledge_query(query)
        if self._pool:
            try:
                patterns = [f"%{token}%" for token in keywords]
                if category and patterns:
                    direct_rows = await self._pool.fetch(
                        "SELECT title, content, category FROM plant_knowledge "
                        "WHERE category = $1 AND (title ILIKE ANY($2::text[]) OR content ILIKE ANY($2::text[])) "
                        "LIMIT $3",
                        category,
                        patterns,
                        max(top_k * 4, 8),
                    )
                    if direct_rows:
                        ranked_rows = self._rank_knowledge_rows(direct_rows, normalized_query, keywords)
                        if ranked_rows:
                            return ranked_rows[:top_k]

                # 路径 1: 向量语义检索（需要 embedding 已生成）
                if self._embedder is not None:
                    loop = asyncio.get_event_loop()
                    vec = await loop.run_in_executor(None, self.embed_query, normalized_query)
                    if vec is not None:
                        vector_param = '[' + ','.join(f'{float(item):.8f}' for item in vec) + ']'
                        if category:
                            rows = await self._pool.fetch(
                                "SELECT title, content, category FROM plant_knowledge "
                                "WHERE category = $1 AND embedding IS NOT NULL "
                                "ORDER BY embedding <-> $2::vector LIMIT $3",
                                category,
                                vector_param,
                                top_k,
                            )
                        else:
                            rows = await self._pool.fetch(
                                "SELECT title, content, category FROM plant_knowledge "
                                "WHERE embedding IS NOT NULL "
                                "ORDER BY embedding <-> $1::vector LIMIT $2",
                                vector_param,
                                top_k,
                            )
                        if rows:
                            return [{"title": r["title"], "content": r["content"], "category": category or ''} for r in rows]

                # 路径 2: ILIKE 关键词降级
                if category:
                    rows = await self._pool.fetch(
                        "SELECT title, content, category FROM plant_knowledge "
                        "WHERE category = $1 AND content ILIKE $2 LIMIT $3",
                        category,
                        f"%{normalized_query}%",
                        top_k,
                    )
                else:
                    rows = await self._pool.fetch(
                        "SELECT title, content, category FROM plant_knowledge "
                        "WHERE content ILIKE $1 LIMIT $2",
                        f"%{normalized_query}%",
                        top_k,
                    )
                if rows:
                    ranked_rows = self._rank_knowledge_rows(rows, normalized_query, keywords)
                    if ranked_rows:
                        return ranked_rows[:top_k]

            except Exception as e:
                logger.error(f"[MemoryStore] search_knowledge: {e}")

        # 路径 3: 内存降级（无数据库时）
        matches = []
        for item in self._knowledge_cache:
            if category and item.get("category") != category:
                continue
            haystack = f"{item.get('title', '')} {item.get('content', '')}".lower()
            if any(token.lower() in haystack for token in keywords):
                matches.append(item)
        return self._rank_knowledge_rows(matches, normalized_query, keywords)[:top_k]

    def _normalize_knowledge_query(self, query: str) -> tuple[str, List[str]]:
        normalized = (query or "").strip()
        keywords = [normalized] if normalized else []
        if normalized:
            keywords.extend(token for token in normalized.split() if token)
        query_lower = normalized.lower()
        for alias, terms in DISEASE_QUERY_ALIASES.items():
            if alias in query_lower or any(term in normalized for term in terms):
                keywords = terms + keywords + [alias]
                normalized = " ".join(dict.fromkeys(keywords))
                break

        filtered_keywords = []
        for token in dict.fromkeys(keywords):
            token = str(token).strip()
            if not token or token in GENERIC_QUERY_TOKENS:
                continue
            filtered_keywords.append(token)

        return normalized or query, filtered_keywords or ([normalized] if normalized else [query])

    def _rank_knowledge_rows(self, rows, normalized_query: str, keywords: List[str]) -> List[Dict]:
        normalized_lower = (normalized_query or "").lower()
        ranked = []
        for row in rows:
            title = str(row.get("title") if isinstance(row, dict) else row["title"])
            content = str(row.get("content") if isinstance(row, dict) else row["content"])
            category = str(row.get("category") if isinstance(row, dict) else row.get("category", "")) if hasattr(row, "get") else ""
            title_lower = title.lower()
            content_lower = content.lower()
            score = 0
            if normalized_lower and normalized_lower == title_lower:
                score += 400
            if normalized_lower and normalized_lower in title_lower:
                score += 200
            for token in keywords:
                token_lower = token.lower()
                if token_lower in title_lower:
                    score += 120
                if token_lower in content_lower:
                    score += 35
            if score > 0:
                ranked.append({
                    "title": title,
                    "content": content,
                    "category": category,
                    "_score": score,
                })
        ranked.sort(key=lambda item: (-item["_score"], len(item["title"])))
        for item in ranked:
            item.pop("_score", None)
        return ranked
