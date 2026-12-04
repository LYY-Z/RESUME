"""xarm_teleop_sdk.utils — 几何工具和硬件 SDK 封装子包"""

from .geometry import (
    R_HEADSET_TO_WORLD,
    is_valid_quaternion,
    quaternion_to_angle_axis,
    quat_diff_as_angle_axis,
    apply_delta_pose,
    rotation_matrix_to_quaternion,
)
from .xarm_can_sdk_wrapper import (
    XArmSDKArm,
    find_sdk_lib,
    MitParam,
    JointState,
    MOTOR_TYPE_DM4310,
    MOTOR_TYPE_DM4340,
    MOTOR_TYPE_DM6006,
    MOTOR_TYPE_DM8006,
    MOTOR_TYPE_DM8009,
    MOTOR_TYPE_DM10010L,
    MOTOR_TYPE_DM10010,
    XARM_SDK_OK,
)

__all__ = [
    # 几何工具
    "R_HEADSET_TO_WORLD",
    "is_valid_quaternion",
    "quaternion_to_angle_axis",
    "quat_diff_as_angle_axis",
    "apply_delta_pose",
    "rotation_matrix_to_quaternion",
    # xarm_can SDK 封装
    "XArmSDKArm",
    "find_sdk_lib",
    "MitParam",
    "JointState",
    "MOTOR_TYPE_DM4310",
    "MOTOR_TYPE_DM4340",
    "MOTOR_TYPE_DM6006",
    "MOTOR_TYPE_DM8006",
    "MOTOR_TYPE_DM8009",
    "MOTOR_TYPE_DM10010L",
    "MOTOR_TYPE_DM10010",
    "XARM_SDK_OK",
]
