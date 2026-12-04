"""
几何运算工具（开放源码）。

此模块提供遥操作中常用的几何变换函数，
包括四元数运算、坐标系变换等。

所有函数均无状态，可安全在多线程中调用。
"""

import numpy as np

try:
    import meshcat.transformations as tf
    _MESHCAT_AVAILABLE = True
except ImportError:
    _MESHCAT_AVAILABLE = False


# VR 头显坐标系到世界坐标系的旋转矩阵
# 约定：头显 Z 轴朝前 → 世界 Y 轴朝上
R_HEADSET_TO_WORLD = np.array(
    [
        [0, 0, -1],
        [-1, 0, 0],
        [0, 1, 0],
    ],
    dtype=np.float64,
)


def is_valid_quaternion(quat, tol: float = 1e-6) -> bool:
    """检查四元数是否有效（模长为 1）。

    Args:
        quat: 四元数，格式 (w, x, y, z)
        tol:  模长偏差容忍度

    Returns:
        True 表示有效，False 表示无效
    """
    if not isinstance(quat, (list, tuple, np.ndarray)) or len(quat) != 4:
        return False
    if not np.all(np.isfinite(quat)):
        return False
    magnitude = np.sqrt(np.sum(np.square(quat)))
    return abs(magnitude - 1.0) <= tol


def quaternion_to_angle_axis(
    quat: np.ndarray, eps: float = 1e-6
) -> np.ndarray:
    """将四元数转换为角轴（Angle-Axis）表示。

    Args:
        quat: 四元数，格式 (w, x, y, z)
        eps:  角度接近零的容忍度

    Returns:
        角轴向量 [ax*angle, ay*angle, az*angle]，shape=(3,)
    """
    q = np.array(quat, dtype=np.float64, copy=True)
    if q[0] < 0.0:
        q = -q

    w = q[0]
    vec_part = q[1:]

    angle = 2.0 * np.arccos(np.clip(w, -1.0, 1.0))
    if angle < eps:
        return np.zeros(3, dtype=np.float64)

    sin_half_angle = np.sin(angle / 2.0)
    if sin_half_angle < eps:
        return np.zeros(3, dtype=np.float64)

    axis = vec_part / sin_half_angle
    return axis * angle


def quat_diff_as_angle_axis(
    q1: np.ndarray, q2: np.ndarray, eps: float = 1e-6
) -> np.ndarray:
    """计算从 q1 到 q2 的旋转差，以角轴形式返回。

    计算满足 q2 = ΔQ * q1 的 ΔQ，并转换为角轴表示。

    Args:
        q1:  源四元数，格式 (w, x, y, z)
        q2:  目标四元数，格式 (w, x, y, z)
        eps: 小角度计算容忍度

    Returns:
        角轴向量 [ax*angle, ay*angle, az*angle]，shape=(3,)
    """
    if not (
        is_valid_quaternion(q1, tol=eps) and is_valid_quaternion(q2, tol=eps)
    ):
        print("Warning: 无效四元数输入")

    if _MESHCAT_AVAILABLE:
        q1_inv = tf.quaternion_inverse(q1)
        delta_q = tf.quaternion_multiply(q2, q1_inv)
    else:
        # 纯 NumPy 实现（无 meshcat 时的回退）
        q1_inv = np.array([q1[0], -q1[1], -q1[2], -q1[3]])
        # q2 * q1_inv（四元数乘法）
        w1, x1, y1, z1 = q2
        w2, x2, y2, z2 = q1_inv
        delta_q = np.array([
            w1*w2 - x1*x2 - y1*y2 - z1*z2,
            w1*x2 + x1*w2 + y1*z2 - z1*y2,
            w1*y2 - x1*z2 + y1*w2 + z1*x2,
            w1*z2 + x1*y2 - y1*x2 + z1*w2,
        ])

    return quaternion_to_angle_axis(delta_q, eps)


def apply_delta_pose(
    source_pos: np.ndarray,
    source_rot: np.ndarray,
    delta_pos: np.ndarray,
    delta_rot: np.ndarray,
    eps: float = 1.0e-6,
):
    """在源位姿上叠加增量变换，得到目标位姿。

    Args:
        source_pos: 源位置，shape=(3,)，单位米
        source_rot: 源姿态四元数，格式 (w, x, y, z)，shape=(4,)
        delta_pos:  位置增量，shape=(3,)，单位米
        delta_rot:  姿态增量，角轴格式 [ax*angle, ay*angle, az*angle]，shape=(3,)
        eps:        判断角轴幅值为零的容忍度

    Returns:
        (target_pos, target_rot) 元组
        target_pos: shape=(3,)
        target_rot: shape=(4,)，格式 (w, x, y, z)
    """
    from scipy.spatial.transform import Rotation as R

    # 计算目标位置
    target_pos = source_pos + delta_pos

    # 计算目标姿态
    angle = np.linalg.norm(delta_rot)
    if angle < eps:
        # 无旋转增量
        target_rot = source_rot.copy()
    else:
        axis = delta_rot / angle
        delta_quat_xyzw = R.from_rotvec(delta_rot).as_quat()  # xyzw
        delta_quat_wxyz = np.array([
            delta_quat_xyzw[3],
            delta_quat_xyzw[0],
            delta_quat_xyzw[1],
            delta_quat_xyzw[2],
        ])

        if _MESHCAT_AVAILABLE:
            target_rot = tf.quaternion_multiply(delta_quat_wxyz, source_rot)
        else:
            w1, x1, y1, z1 = delta_quat_wxyz
            w2, x2, y2, z2 = source_rot
            target_rot = np.array([
                w1*w2 - x1*x2 - y1*y2 - z1*z2,
                w1*x2 + x1*w2 + y1*z2 - z1*y2,
                w1*y2 - x1*z2 + y1*w2 + z1*x2,
                w1*z2 + x1*y2 - y1*x2 + z1*w2,
            ])

        # 归一化
        norm = np.linalg.norm(target_rot)
        if norm > eps:
            target_rot = target_rot / norm

    return target_pos, target_rot


def rotation_matrix_to_quaternion(rot: np.ndarray) -> np.ndarray:
    """将 3x3 旋转矩阵转换为四元数（w, x, y, z）。

    Args:
        rot: shape=(3,3) 旋转矩阵

    Returns:
        shape=(4,) 四元数，格式 (w, x, y, z)
    """
    from scipy.spatial.transform import Rotation as R
    xyzw = R.from_matrix(rot).as_quat()  # xyzw
    return np.array([xyzw[3], xyzw[0], xyzw[1], xyzw[2]])
