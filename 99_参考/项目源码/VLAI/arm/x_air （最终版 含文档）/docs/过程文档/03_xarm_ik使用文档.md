# xarm_ik 逆运动学模块使用指南

> **适用对象**：需要使用逆运动学（IK）求末端位姿对应关节角的开发者

---

## 目录

1. [文档目标](#1-文档目标)
2. [背景知识](#2-背景知识)
3. [模块目录结构](#3-模块目录结构)
4. [接口总览](#4-接口总览)
5. [API 详细说明](#5-api-详细说明)
6. [参数说明](#6-参数说明)
7. [快速上手](#7-快速上手)
8. [调用时序](#8-调用时序)

---

## 1. 文档目标

本指南帮助你完成：

1. 理解什么是逆运动学以及本模块的实现原理
2. 理解所有对外接口与参数的含义
3. 以最短路径完成 IK 功能验证
4. 正确调用单步求解与迭代求解

---

## 2. 背景知识

> 如果你已了解逆运动学、MuJoCo 和 QP 求解器，可跳到第 3 节。

### 2.1 什么是逆运动学（IK）？

机械臂的"正运动学"是：给定各关节角度，计算末端执行器（手爪）在空间中的位置和姿态。

**逆运动学（Inverse Kinematics，IK）** 是反过来的问题：给定末端执行器的目标位置和姿态，求出各关节应该转到什么角度。

```
正运动学：关节角 [q1, q2, ..., q7]  →  末端位姿 (x, y, z, R)
逆运动学：目标位姿 (x, y, z, R)    →  关节角 [q1, q2, ..., q7]
```

IK 没有解析解（不像正运动学那样可以直接用公式计算），通常用**迭代数值方法**逐步逼近目标。

### 2.2 本模块的实现：MuJoCo + mink

本模块使用 **MuJoCo**（高性能物理仿真引擎）作为运动学计算基础，用 **mink** 库（基于 QP 的差分逆运动学库）作为 IK 求解器，求解器内部使用 **daqp**（一个高效 QP 求解器）。

**工作原理：**
1. MuJoCo 加载机械臂的 XML 模型文件，计算各关节的雅可比矩阵（描述末端如何随关节角变化）
2. mink 将 IK 问题转化为 QP（二次规划）优化问题
3. daqp 求解 QP，得到每步关节角的增量
4. 迭代多次后，末端位姿逐渐逼近目标

### 2.3 旋转矩阵是什么？

姿态（旋转）通常用 3×3 的旋转矩阵表示。可以用 scipy 的 `Rotation` 类方便地转换：

```python
from scipy.spatial.transform import Rotation as R
# 用欧拉角创建旋转矩阵（单位：弧度）
rot_matrix = R.from_euler("xyz", [0.0, 0.0, 1.57]).as_matrix()
```

---

## 3. 模块目录结构

```text
publish/modules/src/xarm_ik/
  models/
    scene.xml           # MuJoCo 场景文件（包含机械臂模型）
    xarm_bimanual.xml   # 双臂模型文件
    meshes/             # 网格文件（机械臂几何体）
  package.xml
  setup.py
  setup.cfg
  resource/
    xarm_ik
  xarm_ik/
    __init__.py         # 对外接口导出
    api.py              # 统一公共 API 入口
    __pycache__/
      solver.pyc        # 求解实现文件（预编译）
```

**说明：**
- `models/`：MuJoCo 场景与网格模型文件，必须存在且路径正确
- `xarm_ik/api.py`：统一公共 API 入口，二次开发只需关注此文件中的接口
- `xarm_ik/__pycache__/solver.pyc`：求解实现，预编译形式交付

---

## 4. 接口总览

### 4.1 对外导出对象

| 对象 | 类型 | 说明 |
|------|------|------|
| `XarmIKSolver` | 类 | 逆运动学求解器，核心对象 |
| `IKResult` | 数据类 | 迭代求解的返回结果，包含是否成功、关节角、误差等信息 |
| `get_default_scene_xml()` | 函数 | 返回默认 MuJoCo 场景 XML 文件的绝对路径 |

**导入方式：**
```python
from xarm_ik import XarmIKSolver, IKResult, get_default_scene_xml
```

### 4.2 XarmIKSolver 公开方法

| 方法 | 用途 |
|------|------|
| `solve_step(targets, update_state)` | 执行单步 IK 迭代，适合放在高频控制循环中 |
| `solve_until_converged(targets, ...)` | 持续迭代直到收敛，返回完整 IKResult |
| `reset(qpos)` | 重置内部状态到指定关节角 |
| `get_ee_pose(side)` | 读取当前末端位姿（正运动学结果）|

---

## 5. API 详细说明

### 5.1 `XarmIKSolver` — 创建求解器

```python
XarmIKSolver(
    xml_path,
    left_ee_name="xarm_left_hand_tcp",
    right_ee_name="xarm_right_hand_tcp",
    qpos_init=None,
    dt=1.0/200.0,
    position_cost=1.0,
    orientation_cost=0.1,
    posture_cost=0.01,
    solver="daqp",
)
```

**参数：**

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `xml_path` | `str` | 必填 | MuJoCo 场景 XML 文件路径，通常由 `get_default_scene_xml()` 获取 |
| `left_ee_name` | `str` | `"xarm_left_hand_tcp"` | 左臂末端 body 名称，必须与 XML 模型中一致 |
| `right_ee_name` | `str` | `"xarm_right_hand_tcp"` | 右臂末端 body 名称 |
| `qpos_init` | `np.ndarray\|None` | `None` | 初始关节角，`None` 时使用模型默认值 |
| `dt` | `float` | `1/200` | 积分步长（秒），控制每步迭代的步幅大小 |
| `position_cost` | `float` | `1.0` | 位置任务权重，越大越优先满足位置要求 |
| `orientation_cost` | `float` | `0.1` | 姿态任务权重 |
| `posture_cost` | `float` | `0.01` | 姿态保持任务权重（避免关节角过大偏移）|
| `solver` | `str` | `"daqp"` | QP 求解器名称，当前使用 daqp |

**示例：**
```python
from xarm_ik import XarmIKSolver, get_default_scene_xml
solver = XarmIKSolver(xml_path=get_default_scene_xml())
```

---

### 5.2 `solve_step` — 单步 IK 迭代

```python
solve_step(targets, update_state=True) -> np.ndarray
```

执行一次 IK 迭代，返回当前步的关节角向量。适合放在高频控制循环中。

**参数：**

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `targets` | `dict` | 必填 | 目标位姿字典，键为 `"left"` 或 `"right"`，值为 `(pos, rot)` 元组 |
| `update_state` | `bool` | `True` | 是否把本次解算结果写回内部状态（下次迭代从此处继续）|

**返回值：** `np.ndarray`，当前步的关节角向量（弧度）。

**行为细节：**
- `targets` 为空时，直接返回当前关节角
- 某一侧 `rot` 传入 `None` 时，该侧姿态沿用当前末端姿态
- 若 QP 求解异常，打印告警并返回本步前的关节角
- `update_state=True` 时会同步更新 MuJoCo 内部状态并执行前向计算

**示例：**
```python
import numpy as np
from scipy.spatial.transform import Rotation as R
from xarm_ik import XarmIKSolver, get_default_scene_xml

solver = XarmIKSolver(xml_path=get_default_scene_xml())
targets = {
    "right": (
        np.array([0.30, -0.20, 0.50]),
        R.from_euler("xyz", [0.0, 0.0, 0.0]).as_matrix(),
    )
}
q = solver.solve_step(targets, update_state=True)
print("q:", q)
```

---

### 5.3 `solve_until_converged` — 迭代至收敛

```python
solve_until_converged(
    targets,
    max_steps=500,
    tol=1e-3,
    pos_tol_mm=5.0,
    rot_tol_deg=2.0,
    verbose=False,
) -> IKResult
```

持续迭代直到收敛或达到最大步数。

**参数：**

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `targets` | `dict` | 必填 | 目标位姿字典 |
| `max_steps` | `int` | `500` | 最大迭代步数，超过此步数仍未收敛则停止 |
| `tol` | `float` | `1e-3` | 数值收敛阈值：相邻两步关节角变化量（rad）小于此值视为收敛 |
| `pos_tol_mm` | `float` | `5.0` | 位置误差阈值（毫米），超过此阈值则 `success=False` |
| `rot_tol_deg` | `float` | `2.0` | 姿态误差阈值（度），超过此阈值则 `success=False` |
| `verbose` | `bool` | `False` | 是否打印每步迭代日志 |

**返回值：** `IKResult` 对象（见下节）

**判定逻辑：**
1. 若相邻步 `Δq < tol`，则判定数值收敛
2. 收敛后仍会校验位置和姿态误差阈值
3. 任一侧误差超阈值 → `success=False`
4. 达到 `max_steps` 仍未收敛 → `message` 包含"未收敛"信息

---

### 5.4 `IKResult` — 求解结果数据结构

| 字段 | 类型 | 单位 | 含义 |
|------|------|------|------|
| `success` | `bool` | - | 是否满足收敛与误差阈值要求（可用于控制层决策）|
| `q` | `np.ndarray` | rad | 求解得到的关节角向量，shape=(N,) |
| `pos_errors` | `dict` | mm | 各侧位置误差，如 `{"left": 1.2, "right": 2.8}` |
| `rot_errors` | `dict` | deg | 各侧姿态误差，如 `{"left": 0.6, "right": 1.1}` |
| `iterations` | `int` | step | 实际迭代次数 |
| `converged` | `bool` | - | 是否在 `max_steps` 内达到数值收敛 |
| `message` | `str` | - | 结果说明，成功为 `"OK"`，失败包含超阈值或未收敛信息 |

**使用建议：**
- 控制前先检查 `result.success`
- 容错控制时同时看 `converged` 与 `message`
- 质量统计时记录 `pos_errors`、`rot_errors`、`iterations`

---

### 5.5 `reset` — 重置内部状态

```python
reset(qpos=None)
```

| 参数 | 说明 |
|------|------|
| `qpos` | 新的初始关节角（`np.ndarray`），`None` 时回到已有初始值 |

用途：在连续多次求解之间，将 IK 状态重置到某个已知位置，避免上次求解的残留状态影响下次求解。

---

### 5.6 `get_ee_pose` — 读取末端位姿

```python
get_ee_pose(side) -> tuple[np.ndarray, np.ndarray]
```

| 参数 | 说明 |
|------|------|
| `side` | `"left"` 或 `"right"` |

**返回值：**
- `pos`：`np.ndarray` shape=(3,)，末端位置（米）
- `rot_matrix`：`np.ndarray` shape=(3,3)，末端旋转矩阵

---

## 6. 参数说明

### 6.1 `targets` 参数格式

```python
targets = {
    "left": (pos_left, rot_left),     # 控制左臂末端
    "right": (pos_right, rot_right),  # 控制右臂末端
}
```

- `pos_*`：`shape=(3,)` 的 numpy 数组，单位**米**
- `rot_*`：`shape=(3,3)` 的旋转矩阵；传 `None` 表示该侧沿用当前姿态
- 只传 `left` 或只传 `right` 均可，不需要两侧都填

### 6.2 收敛阈值选择建议

| 场景 | `pos_tol_mm` | `rot_tol_deg` | `max_steps` |
|------|-------------|--------------|-------------|
| 高精度操作 | 2.0 | 1.0 | 1000 |
| 普通操作 | 5.0 | 2.0 | 500 |
| 快速预览 | 10.0 | 5.0 | 200 |

---

## 7. 快速上手

### 7.1 环境准备

```bash
source /opt/ros/humble/setup.bash
pip install mujoco mink qpsolvers numpy scipy
```

### 7.2 最小可用检查

```bash
cd /path/to/publish/modules/src/xarm_ik
python3 - <<'PY'
from xarm_ik import XarmIKSolver, IKResult, get_default_scene_xml

scene = get_default_scene_xml()
solver = XarmIKSolver(xml_path=scene)

print("scene:", scene)
print("solver:", type(solver).__name__)
PY
```

### 7.3 迭代求解（推荐）

```python
import numpy as np
from scipy.spatial.transform import Rotation as R
from xarm_ik import XarmIKSolver, get_default_scene_xml

solver = XarmIKSolver(xml_path=get_default_scene_xml())

targets = {
    "right": (
        np.array([0.30, -0.20, 0.50]),
        R.from_euler("xyz", [0.0, 0.0, 0.0]).as_matrix(),
    )
}

result = solver.solve_until_converged(
    targets=targets,
    max_steps=300,
    tol=1e-3,
    pos_tol_mm=5.0,
    rot_tol_deg=2.0,
    verbose=False,
)

if result.success:
    print("IK 成功！关节角:", result.q)
else:
    print("IK 失败:", result.message)
    print("位置误差 (mm):", result.pos_errors)
    print("姿态误差 (deg):", result.rot_errors)
```

### 7.4 单步求解（高频控制循环）

```python
import numpy as np
from scipy.spatial.transform import Rotation as R
from xarm_ik import XarmIKSolver, get_default_scene_xml

solver = XarmIKSolver(xml_path=get_default_scene_xml())

# 在控制循环中持续调用
for i in range(100):
    targets = {
        "left": (
            np.array([0.28, 0.18, 0.48 + i * 0.001]),  # 缓慢向上移动
            R.from_euler("xyz", [0.0, 0.0, 0.0]).as_matrix(),
        )
    }
    q = solver.solve_step(targets, update_state=True)
    # 将 q 发送给控制接口...
```

---

## 8. 调用时序

```
import xarm_ik
  └─→ get_default_scene_xml()
       └─→ XarmIKSolver(xml_path=scene)
            └─→ 准备 targets 字典
                 └─→ 迭代模式：solve_until_converged(targets)
                 │       └─→ 检查 result.success
                 │       └─→ 使用 result.q 控制机械臂
                 └─→ 高频模式：[ 控制循环 ]
                          └─→ solve_step(targets)  ← 每控制周期调用一次
                          └─→ 将 q 发给 xarm_can SDK / ROS2 控制器
```