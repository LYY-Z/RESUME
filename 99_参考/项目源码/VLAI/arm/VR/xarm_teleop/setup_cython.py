"""
Cython 编译配置（setup.py）。

用法：
    # 仅编译 .so 文件到当前目录（开发用）
    python setup_cython.py build_ext --inplace

    # 打包为 .whl 发布文件
    python -m build
"""

import os
import sys
from setuptools import setup, Extension

try:
    from Cython.Build import cythonize
    import numpy as np
    _CYTHON_AVAILABLE = True
except ImportError:
    _CYTHON_AVAILABLE = False
    print(
        "警告：未找到 Cython，跳过核心模块编译。\n"
        "SDK 将以纯 Python 回退模式运行。\n"
        "安装 Cython：pip install cython"
    )

# 核心 .pyx 文件列表（需要先从 .py 文件准备好 .pyx 源码）
CORE_MODULES = [
    {
        "name": "xarm_teleop_sdk._core.xarm_teleop_core",
        "sources": ["xarm_teleop_sdk/_core/xarm_teleop_core.pyx"],
        "description": "主控制循环核心（坐标变换、参考系管理、滤波）",
    },
    {
        "name": "xarm_teleop_sdk._core.xarm_ik_core",
        "sources": ["xarm_teleop_sdk/_core/xarm_ik_core.pyx"],
        "description": "IK 求解核心（Mink + MuJoCo）",
    },
    {
        "name": "xarm_teleop_sdk._core.xarm_hw_core",
        "sources": ["xarm_teleop_sdk/_core/xarm_hw_core.pyx"],
        "description": "硬件控制核心（状态机 + 滤波 + MIT 控制）",
    },
]

if _CYTHON_AVAILABLE:
    # 检查 .pyx 源文件是否存在
    available_extensions = []
    for mod in CORE_MODULES:
        src = mod["sources"][0]
        if os.path.exists(src):
            ext = Extension(
                name=mod["name"],
                sources=mod["sources"],
                include_dirs=[np.get_include()],
                extra_compile_args=["-O2", "-fPIC"],
                language="c++",
            )
            available_extensions.append(ext)
            print(f"  ✓ 将编译: {mod['name']}")
        else:
            print(f"  ✗ 跳过（.pyx 文件不存在）: {src}")

    if available_extensions:
        ext_modules = cythonize(
            available_extensions,
            compiler_directives={
                "language_level": "3",
                "boundscheck": False,
                "wraparound": False,
                "cdivision": True,
            },
            annotate=False,
        )
    else:
        ext_modules = []
        print("警告：没有找到可编译的 .pyx 文件，将以纯 Python 模式运行。")
else:
    ext_modules = []

setup(
    name="xarm_teleop_sdk",
    version="1.0.0",
    packages=[
        "xarm_teleop_sdk",
        "xarm_teleop_sdk.utils",
        "xarm_teleop_sdk._core",
    ],
    package_data={
        "xarm_teleop_sdk._core": ["*.so", "*.pyd", "*.pyx"],
    },
    ext_modules=ext_modules,
    python_requires=">=3.10",
)
