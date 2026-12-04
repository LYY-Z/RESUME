-- ============================================================
-- 智慧植物系统 — PostgreSQL 初始化脚本 (E1-1)
-- 执行前请先创建数据库: createdb smart_plant
-- 执行: psql -d smart_plant -f db_init.sql
-- ============================================================

-- 启用 pgvector 扩展 (E3-3 语义记忆)
CREATE EXTENSION IF NOT EXISTS vector;

-- ── E3-2：情景记忆 — 传感器历史记录 ─────────────────────────────
CREATE TABLE IF NOT EXISTS sensor_records (
    id            BIGSERIAL    PRIMARY KEY,
    plant_id      VARCHAR(64)  NOT NULL DEFAULT 'default',
    air_temp      FLOAT,
    air_humidity  FLOAT,
    soil_moisture FLOAT,
    light_intensity FLOAT,
    watering      BOOLEAN      DEFAULT FALSE,
    recorded_at   TIMESTAMPTZ  NOT NULL DEFAULT NOW()
);
CREATE INDEX IF NOT EXISTS idx_sensor_records_plant_time
    ON sensor_records (plant_id, recorded_at DESC);

-- ── E3-4：程序记忆 — 软性阈值动态配置 (Learning Agent 可更新) ───
CREATE TABLE IF NOT EXISTS care_rules (
    id          SERIAL       PRIMARY KEY,
    plant_id    VARCHAR(64)  NOT NULL DEFAULT 'default',
    rule_key    VARCHAR(64)  NOT NULL,
    rule_value  FLOAT        NOT NULL,
    updated_at  TIMESTAMPTZ  NOT NULL DEFAULT NOW(),
    UNIQUE (plant_id, rule_key)
);

-- 默认阈值（与 rule_engine.py SOFT_DEFAULTS 对应）
INSERT INTO care_rules (plant_id, rule_key, rule_value) VALUES
    ('default', 'soil_moisture_low',          45.0),
    ('default', 'soil_moisture_high',         75.0),
    ('default', 'detection_confidence_min',    0.6),
    ('default', 'air_temp_warn',              30.0)
ON CONFLICT (plant_id, rule_key) DO NOTHING;

-- ── E3-3：语义记忆 — 病虫害知识库 (RAG 数据源) ──────────────────
CREATE TABLE IF NOT EXISTS plant_knowledge (
    id         SERIAL        PRIMARY KEY,
    title      VARCHAR(256)  NOT NULL,
    content    TEXT          NOT NULL,
    category   VARCHAR(64),              -- 'disease' | 'care' | 'fertilizer'
    embedding  VECTOR(1024),             -- BGE-large-zh 向量 (E1-4 实现后启用)
    created_at TIMESTAMPTZ   NOT NULL DEFAULT NOW()
);
CREATE INDEX IF NOT EXISTS idx_knowledge_category
    ON plant_knowledge (category);
-- 向量近似检索索引 (E1-4 完成后取消注释)
-- CREATE INDEX IF NOT EXISTS idx_knowledge_embedding
--     ON plant_knowledge USING hnsw (embedding vector_cosine_ops);

-- 内置知识条目（关键词检索降级使用）
INSERT INTO plant_knowledge (title, content, category) VALUES
    ('白粉病处置', '白粉病（Powdery Mildew）叶面出现白色粉末状霉层，高湿低光易发。处置：摘除病叶，喷施稀释小苏打溶液（1:500），增加通风。避免叶面浇水。', 'disease'),
    ('根腐病处置', '根腐病（Root Rot）由积水引起，叶片萎黄，根部变褐腐烂。处置：立即停止浇水，改善排水；剪除病根后用杀菌剂处理。', 'disease'),
    ('黑斑病处置', '黑斑病（Black Spot）叶片出现黑色斑点，逐渐扩大融合。处置：剪除病叶并销毁，喷施甲基托布津或多菌灵，避免叶片积水，改善通风透光。', 'disease'),
    ('炭疽病处置', '炭疽病（Anthracnose）叶片和果实出现圆形凹陷病斑，褐色至黑色。处置：清除病残体减少侵染源，喷施代森锰锌或炭疽福美，控制浇水量降低湿度。', 'disease'),
    ('红蜘蛛防治', '红蜘蛛（Red Spider Mite）叶背出现细小红色斑点，叶片失绿变黄，严重时结网。处置：用清水冲洗叶片背面，喷施阿维菌素或哒螨灵，增加空气湿度至60%以上抑制繁殖。', 'disease'),
    ('蚜虫防治', '蚜虫（Aphid）群集嫩叶茎尖，吸汁导致叶片卷曲发黄，还会传播病毒。处置：悬挂黄色粘虫板诱捕，喷施吡虫啉或蚜虱净，清除杂草减少栖息场所。', 'disease'),
    ('缺铁性黄化', '缺铁性黄化表现为新叶发黄但叶脉仍较绿，多与铁元素供应不足或吸收受阻有关。处置：补充螯合铁，调节土壤酸碱度并改善排水。', 'disease'),
    ('缺钾性焦边', '缺钾性焦边常表现为叶缘发黄、焦枯和老叶先受害。处置：补充钾肥，维持均衡施肥并避免长期偏施氮肥。', 'disease'),
    ('日灼病防治', '日灼病常见于强光暴晒后，叶面出现褐色灼伤斑。处置：及时遮阴，避免中午强光直射，并逐步恢复光照。', 'disease'),
    ('灰霉病处置', '灰霉病在高湿、低通风环境下易发生，表现为灰色霉层和花叶腐烂。处置：降低湿度，及时清理病部并喷施杀菌剂。', 'disease'),
    ('土壤干旱养护', '土壤湿度低于 30% 时植物会萎蔫。建议缓慢浇水至土壤湿透后停止，避免积水。热带植物浇水间隔 3-5 天；多肉植物 2 周一次。', 'care'),
    ('高温防护', '气温超过 35°C 时植物蒸腾加速，易出现叶片卷曲。建议移至散射光处，增加空气湿度，午间避免直晒。', 'care'),
    ('低温保护', '气温低于 15°C 时植物生长减缓，易出现冷害。建议移至室内避风处，减少浇水频次，增加保温覆盖。', 'care'),
    ('过湿土壤处理', '土壤湿度超过 80% 容易导致根系缺氧和根腐病。处置：立即停止浇水，保证盆土良好排水，适当松土增加透气性。', 'care'),
    ('病虫害综合防治', '发现病虫害后应隔离患病植株，避免交叉感染。轻微病害优先使用物理/有机方法（肥皂水、黄粘板）；严重时使用低毒杀虫剂。', 'disease'),
    ('光照管理', '植物每日需光照6-8小时。光照低于100 Lux时生长受阻，建议补光；光照超过1100 Lux时需遮阴，防止光灼伤叶片。', 'care')
ON CONFLICT DO NOTHING;

-- ── E2-5 / E7-1：动作日志 — 实验对比数据 ───────────────────────
CREATE TABLE IF NOT EXISTS action_logs (
    id                  BIGSERIAL   PRIMARY KEY,
    plant_id            VARCHAR(64) NOT NULL DEFAULT 'default',
    trigger_type        VARCHAR(64),     -- 'fast_path' | 'care_agent' | 'alert_agent'
    action_detail       JSONB,
    sensor_snapshot     JSONB,
    detection_snapshot  JSONB,
    outcome             VARCHAR(64) DEFAULT 'pending',  -- 'executed' | 'confirmed' | 'rejected'
    created_at          TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX IF NOT EXISTS idx_action_logs_plant_time
    ON action_logs (plant_id, created_at DESC);

-- ── E3-1：工作记忆 — LangGraph Checkpoint ───────────────────────
-- 兼容 langgraph-checkpoint-postgres 的表结构
CREATE TABLE IF NOT EXISTS agent_checkpoints (
    thread_id            VARCHAR(128) NOT NULL,
    checkpoint_ns        VARCHAR(128) NOT NULL DEFAULT '',
    checkpoint_id        VARCHAR(128) NOT NULL,
    parent_checkpoint_id VARCHAR(128),
    type                 VARCHAR(64),
    checkpoint           JSONB        NOT NULL,
    metadata             JSONB        NOT NULL DEFAULT '{}',
    PRIMARY KEY (thread_id, checkpoint_ns, checkpoint_id)
);
CREATE INDEX IF NOT EXISTS idx_checkpoints_thread
    ON agent_checkpoints (thread_id, checkpoint_ns);
