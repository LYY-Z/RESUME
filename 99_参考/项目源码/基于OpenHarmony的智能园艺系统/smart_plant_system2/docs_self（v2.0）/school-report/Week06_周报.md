# 第6周周报 - 记忆系统设计与 memory_store.py 实现
**日期**: 2026年3月2日 - 2026年3月8日

## 一、实践内容

本周完成了记忆系统架构设计，并实现了 `memory_store.py`（数据库操作层）。首先确定了四层记忆架构：工作记忆（LangGraph Checkpoint，单次分析生命周期）、情节记忆（sensor_records 时序历史）、语义记忆（plant_knowledge 向量知识库）、程序记忆（care_rules 养护规则）。随后实现了 `MemoryStore` 类，包含以下核心方法：
- `save_sensor_record(data: Dict)`：将传感器数据写入 sensor_records 表
- `get_recent_records(limit: int = 10) -> List[Dict]`：读取最近 N 条传感器历史
- `search_knowledge(query_embedding: List[float], top_k: int = 3) -> List[str]`：pgvector 余弦相似度检索
- `upsert_knowledge(content: str, embedding: List[float])`：新增或更新知识条目
- `get_care_rules() -> Dict`：读取所有养护规则
- `update_care_rule(rule_name: str, value: float)`：更新某条养护规则

同时编写了完整的单元测试，逐一验证每个方法的正确性。

## 二、实践收获

深入理解了"记忆"在 AI 系统中的不同层次：工作记忆对应短期信息处理，情节记忆对应可检索的历史经历，语义记忆对应抽象知识，程序记忆对应可执行的操作规则——这与人类记忆心理学理论高度吻合。掌握了 SQLAlchemy ORM 的完整使用流程：模型定义（`Base.metadata.create_all`）、会话管理（`Session`）、查询（`session.query`）、提交（`session.commit`）。特别注意到向量搜索查询的 SQLAlchemy 写法较特殊，需要使用 `func.cosine_distance` 或原生 SQL 来实现 pgvector 的 `<=>` 运算符。

## 三、实践体会

数据库操作层（DAO/Repository 层）的设计直接影响上层业务代码的简洁程度。将所有数据库操作封装在 `MemoryStore` 类中，使得上层的智能体代码不需要关心 SQL 细节，只需调用语义清晰的方法。这种分层设计是大型系统开发的基本原则。

## 四、遇到的问题及解决方法

**问题1**：pgvector 的向量检索在 SQLAlchemy ORM 中不支持直接使用 `<=>` 运算符。  
**解决方法**：使用 SQLAlchemy 的 `text()` 函数包装原生 SQL 语句，在 Python 中以参数化查询的方式传入查询向量，解决了 ORM 不支持自定义运算符的问题。

**问题2**：`get_recent_records` 方法在数据库为空时抛出异常而不是返回空列表。  
**解决方法**：添加 `try-except` 异常捕获，确保在任何情况下都返回一个列表，上层代码可以安全处理空列表。

---
**周报日期**: 第6周  
**撰写日期**: 2026年3月8日
