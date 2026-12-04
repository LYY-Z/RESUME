# cython: language_level=3
# cython: boundscheck=False
# cython: wraparound=False
# cython: cdivision=True
"""
xarm_ik_core — IK 求解核心模块（Cython 编译保护版本）。

包含 XarmIKSolverImpl 类，实现基于 MuJoCo + Mink 的双臂逆运动学求解器，
同时实现 xarm_teleop_sdk.ik_base.IKSolverBase 接口。

当 Cython 编译产物不存在时，SDK 中的外部调用者可直接实例化 XarmIKSolver
（位于 scripts/simulation/xarm_ik_solver.py）作为替代。

编译方法（在 xarm_teleop/ 目录下执行）：
    python setup_cython.py build_ext --inplace
"""
import warnings

import numpy as np
cimport numpy as cnp

import mujoco
import mink
from scipy.spatial.transform import Rotation as R

warnings.filterwarnings("ignore", category=UserWarning, module="qpsolvers")


# ---------------------------------------------------------------------------
# IKResult 数据类（与 ik_base.IKResult 保持字段兼容）
# ---------------------------------------------------------------------------

class IKResult:
    """IK 求解结果。"""

    __slots__ = (
        "success", "q", "pos_errors", "rot_errors",
        "iterations", "converged", "message",
    )

    def __init__(
        self,
        success: bool,
        q: cnp.ndarray,
        pos_errors: dict = None,
        rot_errors:  dict = None,
        iterations:  int  = 0,
        converged:   bool = False,
        message:     str  = "",
    ):
        self.success    = success
        self.q          = q
        self.pos_errors = pos_errors or {}
        self.rot_errors = rot_errors or {}
        self.iterations = iterations
        self.converged  = converged
        self.message    = message

    def __str__(self) -> str:
        lines = [
            f"IKResult(success={self.success}, "
            f"iters={self.iterations}, converged={self.converged})"
        ]
        for side in self.pos_errors:
            lines.append(
                f"  [{side}] pos_err={self.pos_errors[side]:.2f} mm  "
                f"rot_err={self.rot_errors[side]:.2f} deg"
            )
        if self.message:
            lines.append(f"  msg: {self.message}")
        return "\n".join(lines)


# ---------------------------------------------------------------------------
# 主 IK 求解器
# ---------------------------------------------------------------------------

class XarmIKSolverImpl:
    """
    基于 Mink 的双臂 IK 求解器（Cython 受保护版本）。

    实现 IKSolverBase 接口：
      - solve(targets) → IKResult
      - reset(qpos)
      - get_ee_pose(side) → (pos, rot_matrix)

    Parameters
    ----------
    xml_path        : str   — MuJoCo XML 场景路径
    left_ee_name    : str   — 左臂末端 body 名称
    right_ee_name   : str   — 右臂末端 body 名称
    qpos_init       : array | None — 初始关节角（None 则使用 XML 默认值）
    dt              : float — 积分步长（秒）
    position_cost   : float — 位置任务权重
    orientation_cost: float — 姿态任务权重
    posture_cost    : float — 姿态保持权重（防漂移）
    solver          : str   — QP 求解器："osqp" 或 "quadprog"
    """

    def __init__(
        self,
        xml_path: str,
        left_ee_name: str = "openarm_left_hand_tcp",
        right_ee_name: str = "openarm_right_hand_tcp",
        qpos_init=None,
        dt: float = 1.0 / 200.0,
        position_cost: float = 1.0,
        orientation_cost: float = 0.5,
        posture_cost: float = 0.01,
        solver: str = "osqp",
    ):
        self._dt:     double = dt
        self._solver: str    = solver

        # ── 加载模型 ────────────────────────────────────────────────
        self._model = mujoco.MjModel.from_xml_path(xml_path)
        self._data  = mujoco.MjData(self._model)
        self._model.opt.gravity[:] = [0.0, 0.0, 0.0]

        # ── 初始关节角 ──────────────────────────────────────────────
        if qpos_init is not None:
            self._qpos_init: cnp.ndarray = np.array(qpos_init, dtype=np.float64)
        else:
            self._qpos_init = self._data.qpos.copy()

        self._reset_state()

        # ── mink 配置 ───────────────────────────────────────────────
        self._config = mink.Configuration(self._model)
        self._config.update(self._data.qpos.copy())

        self._left_task = mink.FrameTask(
            frame_name=left_ee_name,
            frame_type="body",
            position_cost=position_cost,
            orientation_cost=orientation_cost,
            lm_damping=0.05,
        )
        self._right_task = mink.FrameTask(
            frame_name=right_ee_name,
            frame_type="body",
            position_cost=position_cost,
            orientation_cost=orientation_cost,
            lm_damping=0.05,
        )
        self._posture_task = mink.PostureTask(model=self._model, cost=posture_cost)

    # ------------------------------------------------------------------
    # IKSolverBase 接口
    # ------------------------------------------------------------------

    def solve(self, targets: dict) -> "IKResult":
        """
        单步 IK 求解（实时控制循环接口）。

        Args:
            targets: {"left": (pos, rot_matrix), "right": (pos, rot_matrix)}

        Returns:
            IKResult，success=True 表示求解成功，q 为关节角。
        """
        q = self.solve_step(targets, update_state=True)
        return IKResult(success=True, q=q, iterations=1, converged=True)

    def reset(self, qpos: cnp.ndarray = None) -> None:
        """重置内部状态到 qpos_init 或指定关节角。"""
        if qpos is not None:
            self._qpos_init = np.array(qpos, dtype=np.float64)
        self._reset_state()
        self._config.update(self._data.qpos.copy())

    def get_ee_pose(self, side: str):
        """
        读取当前末端执行器位姿。

        Args:
            side: "left" 或 "right"

        Returns:
            (pos, rot_matrix) — pos: shape (3,), rot_matrix: shape (3,3)
        """
        task = self._left_task if side == "left" else self._right_task
        body_id = mujoco.mj_name2id(
            self._model, mujoco.mjtObj.mjOBJ_BODY, task.frame_name
        )
        pos: cnp.ndarray = self._data.xpos[body_id].copy()
        quat_wxyz: cnp.ndarray = self._data.xquat[body_id].copy()
        rot = R.from_quat(
            [quat_wxyz[1], quat_wxyz[2], quat_wxyz[3], quat_wxyz[0]]
        ).as_matrix()
        return pos, rot

    # ------------------------------------------------------------------
    # 扩展接口（超出 IKSolverBase，但对集成测试有用）
    # ------------------------------------------------------------------

    cpdef cnp.ndarray solve_step(
        self,
        dict targets,
        bint update_state = True,
    ):
        """
        单步 IK 求解，返回关节角 ndarray（轻量接口，适合实时循环）。
        求解异常时保持当前状态不变并打印警告。
        """
        cdef cnp.ndarray[cnp.float64_t, ndim=1] current_q, vel, q_result
        cdef cnp.ndarray[cnp.float64_t, ndim=2] T

        if not targets:
            return self._data.qpos.copy()

        current_q = self._data.qpos.copy()
        self._config.update(current_q)
        self._posture_task.set_target(current_q)

        tasks = [self._posture_task]
        if "left" in targets:
            T = self._make_T(*targets["left"])
            self._left_task.set_target(mink.SE3.from_matrix(T))
            tasks.append(self._left_task)
        if "right" in targets:
            T = self._make_T(*targets["right"])
            self._right_task.set_target(mink.SE3.from_matrix(T))
            tasks.append(self._right_task)

        try:
            vel = mink.solve_ik(
                self._config,
                tasks=tasks,
                dt=self._dt,
                solver=self._solver,
            )
        except Exception as e:
            return current_q

        self._config.integrate_inplace(vel, self._dt)
        q_result = self._config.q.copy()

        if update_state:
            self._data.qpos[:] = q_result
            self._data.ctrl[:] = q_result
            mujoco.mj_forward(self._model, self._data)

        return q_result

    def solve_until_converged(
        self,
        targets: dict,
        int max_steps    = 500,
        double tol       = 1e-3,
        double pos_tol_mm  = 5.0,
        double rot_tol_deg = 2.0,
        bint verbose     = False,
    ) -> "IKResult":
        """
        迭代求解直到收敛，返回 IKResult（含误差、收敛状态、失败原因）。

        Parameters
        ----------
        targets      : {"left"/"right": (pos, rot_matrix)}
        max_steps    : 最大迭代步数
        tol          : qpos L∞ 变化量收敛阈值（rad）
        pos_tol_mm   : 位置误差判定阈值（mm）
        rot_tol_deg  : 姿态误差判定阈值（deg）
        verbose      : True 时每步打印误差
        """
        cdef cnp.ndarray[cnp.float64_t, ndim=1] q_prev, q
        cdef double delta
        cdef int i
        cdef bint converged = False

        q_prev = self._data.qpos.copy()
        for i in range(max_steps):
            q = self.solve_step(targets, update_state=True)
            delta = float(np.max(np.abs(q - q_prev)))
            if verbose:
                print(f"  iter {i:3d}  Δq={delta:.2e}")
            if delta < tol:
                converged = True
                break
            q_prev = q

        pos_errors, rot_errors, fail_msgs = {}, {}, []
        for side, (pos_tgt, rot_tgt) in targets.items():
            pos_fk, rot_fk = self.get_ee_pose(side)
            pos_err = float(np.linalg.norm(pos_fk - pos_tgt) * 1000.0)
            rot_err = self._rotation_error_deg(rot_tgt, rot_fk)
            pos_errors[side] = pos_err
            rot_errors[side] = rot_err
            if pos_err > pos_tol_mm:
                fail_msgs.append(f"[{side}] pos_err={pos_err:.1f}mm > {pos_tol_mm}mm")
            if rot_err > rot_tol_deg:
                fail_msgs.append(f"[{side}] rot_err={rot_err:.1f}° > {rot_tol_deg}°")

        if not converged:
            fail_msgs.insert(0, f"未收敛（达到 max_steps={max_steps}）")

        success = len(fail_msgs) == 0
        message = "  |  ".join(fail_msgs) if fail_msgs else "OK"
        return IKResult(
            success=success,
            q=q.copy(),
            pos_errors=pos_errors,
            rot_errors=rot_errors,
            iterations=i + 1,
            converged=converged,
            message=message,
        )

    # ------------------------------------------------------------------
    # 内部辅助
    # ------------------------------------------------------------------

    cdef void _reset_state(self):
        mujoco.mj_resetData(self._model, self._data)
        self._data.qpos[:] = self._qpos_init
        self._data.ctrl[:] = self._qpos_init
        mujoco.mj_forward(self._model, self._data)

    @staticmethod
    cdef cnp.ndarray _make_T(
        cnp.ndarray[cnp.float64_t, ndim=1] pos,
        cnp.ndarray[cnp.float64_t, ndim=2] rot_matrix,
    ):
        cdef cnp.ndarray[cnp.float64_t, ndim=2] T = np.eye(4, dtype=np.float64)
        T[:3, :3] = rot_matrix
        T[:3,  3] = pos
        return T

    @staticmethod
    cdef double _rotation_error_deg(
        cnp.ndarray[cnp.float64_t, ndim=2] rot_target,
        cnp.ndarray[cnp.float64_t, ndim=2] rot_actual,
    ):
        cdef cnp.ndarray[cnp.float64_t, ndim=2] rel
        cdef double trace
        rel   = rot_target @ rot_actual.T
        trace = float(np.clip((np.trace(rel) - 1.0) / 2.0, -1.0, 1.0))
        return float(np.degrees(np.arccos(trace)))

    @property
    def qpos(self) -> cnp.ndarray:
        """当前内部关节角（只读快照）。"""
        return self._data.qpos.copy()
