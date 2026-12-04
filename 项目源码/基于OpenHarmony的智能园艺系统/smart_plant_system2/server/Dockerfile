# 智慧植物系统 — 服务端 Dockerfile
# 基础镜像：Python 3.11-slim（平衡体积与兼容性）
FROM python:3.11-slim

# 安装系统依赖（pygame 需要 SDL，asyncpg 需要 libpq）
RUN apt-get update && apt-get install -y --no-install-recommends \
    libsdl2-dev \
    libsdl2-mixer-dev \
    libpq-dev \
    gcc \
    ffmpeg \
    && rm -rf /var/lib/apt/lists/*

# 工作目录
WORKDIR /app

# 先复制依赖文件，利用 Docker 层缓存
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

# 复制服务端源码（排除 .env，由 docker-compose env_file 注入）
COPY . .

# 创建运行时目录
RUN mkdir -p /app/data/images /app/music /app/logs

# 暴露端口
EXPOSE 5000 8765

# 健康检查（WebSocket 端口可达即认为健康）
HEALTHCHECK --interval=30s --timeout=10s --start-period=30s --retries=3 \
    CMD python -c "import socket; s=socket.socket(); s.connect(('localhost', 5000)); s.close()" || exit 1

# 启动命令
CMD ["python", "server.py"]
