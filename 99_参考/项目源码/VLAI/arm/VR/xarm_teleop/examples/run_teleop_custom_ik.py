"""
示例 3：使用自定义 IK 求解器。

演示如何继承 IKSolverBase 并注入到 TeleopController 中。
实际使用中可以替换为解析解 IK、TRAC-IK、KDL 等方案。

运行方式：
    python examples/run_teleop_custom_ik.py
"""

import sys
import os
import numpy as np
from typing import Dict, Optional, Tuple

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

from 项目源码.VLAI.arm.VR.xarm_teleop.xarm_teleop_sdk import TeleopController, IKSolverBase, IKResult


class PassthroughIKSolver(IKSolverBase):
    """演示用 IK 求解器（保持当前关节角不变）。

    实际使用时请替换为真实的 IK 算法实现。
    此求解器始终返回初始关节角，仅作为接口演示用途。
    """

    def __init__(self, xml_path: str, qpos_init: Optional[np.ndarray] = None):
        """初始化。

        Args:
            xml_path:   MuJoCo 场景文件路径（用于获取模型信息）
            qpos_init:  初始关节角，None 时使用模型默认值
        """
        import mujoco

        self._model = mujoco.MjModel.from_xml_path(xml_path)
        self._data = mujoco.MjData(self._model)
        self._model.opt.gravity[:] = [0.0, 0.0, 0.0]

        if qpos_init is not None:
            self._q = np.array(qpos_init, dtype=float)
        else:
            self._q = self._data.qpos.copy()

        self._data.qpos[:] = self._q
        import mujoco as mj
        mj.mj_forward(self._model, self._data)

        print(f"[PassthroughIKSolver] 初始化完成，关节角维度: {len(self._q)}")

    def solve_step(
        self,
        targets: Dict[str, Tuple[np.ndarray, np.ndarray]],
        update_state: bool = True,
    ) -> np.ndarray:
        """单步求解（此处直接返回当前状态作为演示）。

        实际自定义 IK 中，应在这里调用你的 IK 算法：
            q_new = my_ik_algorithm(targets)
            if update_state:
                self._q = q_new
            return q_new
        """
        # 演示：不修改关节角，直接返回当前值
        return self._q.copy()

    def solve_until_converged(
        self,
        targets: Dict[str, Tuple[np.ndarray, np.ndarray]],
        max_steps: int = 500,
        tol: float = 1e-3,
        pos_tol_mm: float = 5.0,
        rot_tol_deg: float = 2.0,
        verbose: bool = False,
    ) -> IKResult:
        """迭代求解（此处直接返回当前状态作为演示）。"""
        q = self.solve_step(targets)
        return IKResult(
            success=True,
            q=q,
            pos_errors={},
            rot_errors={},
            iterations=1,
            converged=True,
            message="PassthroughIK: 演示模式，关节角未实际更新",
        )

    def get_ee_pose(self, side: str) -> Tuple[np.ndarray, np.ndarray]:
        """通过正运动学获取末端位姿。"""
        import mujoco

        ee_name = (
            "openarm_left_hand_tcp" if side == "left" else "openarm_right_hand_tcp"
        )
        body_id = mujoco.mj_name2id(
            self._model, mujoco.mjtObj.mjOBJ_BODY, ee_name
        )
        pos = self._data.xpos[body_id].copy()
        quat_wxyz = self._data.xquat[body_id].copy()  # wxyz
        from scipy.spatial.transform import Rotation as R
        rot = R.from_quat([quat_wxyz[1], quat_wxyz[2], quat_wxyz[3], quat_wxyz[0]]).as_matrix()
        return pos, rot

    def reset(self, qpos: Optional[np.ndarray] = None) -> None:
        """重置到初始关节角。"""
        import mujoco

        if qpos is not None:
            self._q = np.array(qpos, dtype=float)
        else:
            self._q = self._data.qpos.copy()
        self._data.qpos[:] = self._q
        mujoco.mj_forward(self._model, self._data)


def main():
    import argparse

    parser = argparse.ArgumentParser(description="自定义 IK 求解器示例")
    parser.add_argument("--config", default=None, help="YAML 配置文件路径")
    parser.add_argument(
        "--xml",
        default=None,
        help="MuJoCo 场景文件路径（默认从配置文件读取）",
    )
    args = parser.parse_args()

    # 如果未指定 xml，从配置文件中读取
    from 项目源码.VLAI.arm.VR.xarm_teleop.xarm_teleop_sdk.config import load_config, get_default_teleop_config

    config_path = args.config or get_default_teleop_config()
    config = load_config(config_path)

    xml_path = args.xml or config.get("robot", {}).get("xml_path", "")
    if not os.path.isabs(xml_path):
        xml_path = os.path.join(os.path.dirname(config_path), xml_path)

    print("=" * 55)
    print("  xarm_teleop SDK — 自定义 IK 求解器示例")
    print(f"  模型: {xml_path}")
    print("  按 Ctrl+C 退出")
    print("=" * 55)

    # 创建自定义 IK 求解器
    my_ik = PassthroughIKSolver(xml_path=xml_path)

    # 注入到控制器
    controller = TeleopController(
        config_path=config_path,
        ik_solver=my_ik,  # 使用自定义 IK
    )
    controller.start()

    try:
        controller.wait()
    except KeyboardInterrupt:
        controller.stop()
        controller.wait(timeout=5.0)


if __name__ == "__main__":
    main()
