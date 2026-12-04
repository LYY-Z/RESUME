"""
embed_knowledge.py — E1-4 一次性脚本
为 plant_knowledge 表中尚无 embedding 的知识条目生成并写入向量。

运行前提：
  1. pip install FlagEmbedding asyncpg
  2. 已执行 db_init.sql（表已创建）
  3. 设置环境变量 DATABASE_URL（见 .env.example）

用法：
  python embed_knowledge.py

可选环境变量：
  BGE_MODEL_NAME   本地模型路径或 HuggingFace 名称（默认 BAAI/bge-large-zh-v1.5）
  DATABASE_URL     PostgreSQL 连接字符串
"""

import asyncio
import logging
import os

import asyncpg
from FlagEmbedding import FlagModel  # pip install FlagEmbedding
from dotenv import load_dotenv

load_dotenv()
logging.basicConfig(level=logging.INFO, format="%(levelname)s  %(message)s")
logger = logging.getLogger(__name__)

DSN = os.getenv("DATABASE_URL")
MODEL_NAME = os.getenv("BGE_MODEL_NAME", "BAAI/bge-large-zh-v1.5")


def load_model() -> FlagModel:
    logger.info(f"Loading embedding model: {MODEL_NAME}")
    model = FlagModel(
        MODEL_NAME,
        query_instruction_for_retrieval="为这个句子生成表示以用于检索相关文章：",
        use_fp16=True,
    )
    logger.info("Model loaded.")
    return model


async def embed_all(model: FlagModel) -> None:
    if not DSN:
        raise ValueError("DATABASE_URL 环境变量未设置，请检查 .env 文件")

    pool = await asyncpg.create_pool(DSN, min_size=1, max_size=3)
    logger.info("PostgreSQL connected")

    # 查找尚无 embedding 的条目
    rows = await pool.fetch(
        "SELECT id, title, content FROM plant_knowledge WHERE embedding IS NULL"
    )
    logger.info(f"Found {len(rows)} rows without embedding")

    if not rows:
        logger.info("All knowledge items already have embeddings. Done.")
        await pool.close()
        return

    texts = [r["content"] for r in rows]
    ids   = [r["id"]      for r in rows]

    logger.info("Encoding texts (this may take a moment)...")
    vecs = model.encode(texts)   # shape: (N, dim)
    logger.info(f"Encoded {len(vecs)} vectors, dim={vecs.shape[1]}")

    # 批量写入
    updated = 0
    for row_id, vec in zip(ids, vecs):
        await pool.execute(
            "UPDATE plant_knowledge SET embedding = $1 WHERE id = $2",
            vec.tolist(), row_id,
        )
        updated += 1

    logger.info(f"Updated {updated} rows with embeddings.")

    # 验证：确认 HNSW 索引可用（pgvector >= 0.5.0）
    try:
        await pool.execute(
            "CREATE INDEX IF NOT EXISTS idx_knowledge_embedding "
            "ON plant_knowledge USING hnsw (embedding vector_cosine_ops)"
        )
        logger.info("HNSW vector index created/verified.")
    except Exception as e:
        logger.warning(f"HNSW index creation skipped (may need pgvector >= 0.5): {e}")

    await pool.close()
    logger.info("Done.")


if __name__ == "__main__":
    model = load_model()
    asyncio.run(embed_all(model))
