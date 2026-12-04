# 第5周周报 - 开发环境配置与数据库初始化
**日期**: 2026年2月23日 - 2026年3月1日

## 一、实践内容

本周完成了 v2.0 完整开发环境的搭建，并完成了数据库初始化工作。主要工作包括：  
（1）**Conda 虚拟环境配置**：创建了专用的 `plant2` 环境（Python 3.11），在 `requirements.txt` 中添加了所有 v2.0 新增依赖（langgraph、sqlalchemy、psycopg2、pgvector、sentence-transformers 等），完成全部依赖的安装测试；  
（2）**数据库初始化**：编写了 `db_init.sql`，包含三张核心表的建表语句和初始数据插入；在本地 PostgreSQL 中成功初始化了 `smart_plant` 数据库；  
（3）**知识库初始化**：编写了 `embed_knowledge.py` 脚本，收集整理了30条植物养护知识（包括常见植物的适宜温湿度范围、常见病虫害特征和防治方法、浇水和施肥的注意事项等），使用 BGE 模型向量化后存入 `plant_knowledge` 表；首次运行时下载了 BGE-large 模型（约1.5GB），耗时较长；  
（4）**环境变量配置**：在 `server/.env` 中配置了 ZHIPU_API_KEY 和 DATABASE_URL，并验证了 GLM-4-flash API 调用正常、数据库连接正常。

## 二、实践收获

掌握了 Python 项目的完整环境配置流程：从 Conda 环境创建、依赖安装，到环境变量管理（.env + python-dotenv），这是工程化开发的基础技能。了解了 sentence-transformers 库的使用方式：加载 BGE 模型、对文本进行编码得到 1024 维向量，整个过程不需要 GPU，CPU 推理速度可以接受（约 0.5s/条）。认识到知识库内容质量对 RAG 效果的决定性作用——知识文本要具体、专业，如"玫瑰最适宜温度15-25°C，土壤湿度建议维持在45-60%"比"玫瑰需要适量水分"更能提供有价值的检索内容。

## 三、实践体会

开发环境配置看似简单，实际上是开发效率的基础。花时间把环境配置好、依赖版本锁定清楚，可以避免后期大量"环境问题"的干扰。知识库的初始内容越丰富、质量越高，后续 RAG 检索的效果就越好，值得在这一步多投入时间。

## 四、遇到的问题及解决方法

**问题1**：`pip install sentence-transformers` 时，由于依赖 `torch`，安装时间极长，超过30分钟。  
**解决方法**：使用清华镜像源加速安装（`pip install -i https://pypi.tuna.tsinghua.edu.cn/simple sentence-transformers`），将安装时间缩短至约5分钟。

**问题2**：BGE 模型首次下载较慢（约1.5GB），且 HuggingFace 在国内访问不稳定。  
**解决方法**：改用 HuggingFace 镜像站（hf-mirror.com）下载模型，下载速度大幅提升。

---
**周报日期**: 第5周  
**撰写日期**: 2026年3月1日
