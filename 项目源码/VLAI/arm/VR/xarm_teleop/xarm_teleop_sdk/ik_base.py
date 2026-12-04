"""
IK 求解器抽象接口与结果数据类。

二次开发者可继承 IKSolverBase 来提供自定义 IK 实现：
  - 解析解 IK（速度更快）
  - 其他 QP 求解器（TRAC-IK、KDL）
  - 特定机型的专属 IK
"""

from abc import ABC, abstractmethod
from dataclasses import dataclass, field
from typing import Dict, Optional, Tuple
import numpy as np


@dataclass
class IKResult:
    """IK 求解结果。

    Attributes:
        success:     是否满足收敛与误差阈值（可用于控制层决策）
        q:           求解得到的关节角向量（弧度），shape=(N,)
        pos_errors:  各侧位置误差（毫米），如 {"left": 1.2, "right": 2.8}
        rot_errors:  各侧姿态误差（度），如 {"left": 0.6, "right": 1.1}
        iterations:  实际迭代次数
        converged:   是否在 max_steps 内达到数值收敛
        message:     结果说明，成功为 "OK"，失败包含超阈值或未收敛信息
    """
    success: bool
    q: np.ndarray
    pos_errors: Dict[str, float] = field(default_factory=dict)
    rot_errors: Dict[str, float] = field(default_factory=dict)
    iterations: int = 0
    converged: bool = False
    message: str = ""

    def __str__(self) -> str:
        lines = [
            f"IKResult(success={self.success}, "
            f"iters={self.iterations}, "
            f"converged={self.converged})"
        ]
        for side in self.pos_errors:
            lines.append(
                f"  [{side}] pos_err={self.pos_errors[side]:.2f} mm  "
                f"rot_err={self.rot_errors.get(side, 0.0):.2f} deg"
            )
        if self.message:
            lines.append(f"  msg: {self.message}")
        return "\n".join(lines)


class IKSolverBase(ABC):
    """IK 求解器抽象接口。

    二次开发者可以继承此类来使用自定义 IK 求解算法。

    示例：
        class MyFastIKSolver(IKSolverBase):
            def solve_step(self, targets):
                # 自定义解析解 IK
                ...
    """

    @abstractmethod
    def solve_step(
        self,
        targets: Dict[str, Tuple[np.ndarray, np.ndarray]],
        update_state: bool = True,
    ) -> np.ndarray:
        """单步 IK 求解（实时控制循环用）。

        Args:
            targets:      目标位姿字典，键为 "left" 或 "right"，
                          值为 (pos_3d, rot_3x3) 元组。
                          pos_3d: shape=(3,)，单位米
                          rot_3x3: shape=(3,3)，旋转矩阵
            update_state: 是否将本次结果写回内部状态（下次从此继续迭代）

        Returns:
            关节角数组（弧度），shape=(N,)
        """
        ...

    @abstractmethod
    def solve_until_converged(
        self,
        targets: Dict[str, Tuple[np.ndarray, np.ndarray]],
        max_steps: int = 500,
        tol: float = 1e-3,
        pos_tol_mm: float = 5.0,
        rot_tol_deg: float = 2.0,
        verbose: bool = False,
    ) -> IKResult:
        """迭代求解直到收敛（轨迹规划用）。

        Args:
            targets:     目标位姿字典
            max_steps:   最大迭代步数
            tol:         数值收敛阈值（rad，相邻两步关节角变化量）
            pos_tol_mm:  位置误差阈值（毫米）
            rot_tol_deg: 姿态误差阈值（度）
            verbose:     是否打印每步日志

        Returns:
            IKResult 对象（含收敛状态、误差信息）
        """
        ...

    @abstractmethod
    def get_ee_pose(self, side: str) -> Tuple[np.ndarray, np.ndarray]:
        """通过正运动学获取当前末端位姿。

        Args:
            side: "left" 或 "right"

        Returns:
            (pos_3d, rot_3x3) 元组
        """
        ...

    @abstractmethod
    def reset(self, qpos: Optional[np.ndarray] = None) -> None:
        """重置内部状态。

        Args:
            qpos: 重置目标关节角，None 时使用初始配置
        """
        ...
