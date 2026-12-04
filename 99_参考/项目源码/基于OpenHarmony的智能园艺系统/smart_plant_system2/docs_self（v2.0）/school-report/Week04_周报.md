# 第4周周报 - PostgreSQL 与 pgvector 学习
**日期**: 2026年2月16日 - 2026年2月22日

## 一、实践内容

本周重点学习 PostgreSQL 数据库和 pgvector 扩展的使用。首先在本地 Windows 环境安装配置了 PostgreSQL 14，熟悉了基本的数据库操作（建库、建表、CRUD）。随后学习了 pgvector 扩展：了解其工作原理（在 PostgreSQL 内部存储和检索向量），安装了 pgvector 扩展（`CREATE EXTENSION vector`），学习了向量列的定义（`embedding vector(1024)`）和索引的创建（ivfflat 索引）。重点练习了向量相似度查询语法：
```sql
SELECT content, 1 - (embedding <=> query_vector) AS similarity
FROM plant_knowledge
ORDER BY embedding <=> query_vector
LIMIT 5;
```
同时学习了 SQLAlchemy ORM 的基本用法，了解如何通过 Python 操作 PostgreSQL。设计了 v2.0 系统的三张核心数据表：`sensor_records`（传感器历史）、`plant_knowledge`（知识库）、`care_rules`（养护规则）。

## 二、实践收获

深入理解了向量数据库的工作原理：ivfflat（倒排文件索引）通过将向量空间划分为多个 cluster 来加速搜索，牺牲少量精度换取大幅度的检索效率提升。掌握了 pgvector 的三种距离度量：余弦距离（<=>）、L2 距离（<->）、内积（<#>），对于语义搜索场景余弦距离最常用。认识到关系型数据库（PostgreSQL）与向量检索（pgvector）的结合是一种实用的工程方案，相比引入独立的向量数据库大幅降低了系统复杂度。学会了用 SQLAlchemy 的 `Column(Vector(1024))` 定义向量列，使 Python ORM 层与 pgvector 的 SQL 扩展无缝集成。

## 三、实践体会

向量数据库技术看起来神秘，但原理并不复杂：本质是高维空间中的近邻搜索。pgvector 将这一能力嵌入熟悉的 SQL 环境，降低了学习和使用门槛。数据库设计要提前考虑好，建表后再修改 schema 成本较高，尤其是涉及向量列的表。

## 四、遇到的问题及解决方法

**问题1**：pgvector 安装后 `CREATE EXTENSION vector` 报错，提示找不到扩展。  
**解决方法**：查阅文档发现需要先安装 pgvector 的 Windows 预编译包，并将 pgvector 的 `.dll` 文件放入 PostgreSQL 的 `lib` 目录，再重启 PostgreSQL 服务，问题解决。

**问题2**：ivfflat 索引创建时报错 `could not create index without data`。  
**解决方法**：查阅文档得知 ivfflat 索引需要至少有一定数量的行才能创建，解决方案是先插入数据再创建索引，或使用 `hnsw` 索引类型（不需要预先有数据）。

---
**周报日期**: 第4周  
**撰写日期**: 2026年2月22日
