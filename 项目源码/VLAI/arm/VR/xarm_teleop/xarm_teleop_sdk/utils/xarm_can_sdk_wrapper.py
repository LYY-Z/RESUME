"""
xarm_can SDK Python 封装层。

通过 ctypes 调用 libxarm_can_sdk.so（C ABI），
为 xarm_teleop 提供 Python 风格的机械臂控制接口。

使用方式：
    from xarm_teleop_sdk.utils.xarm_can_sdk_wrapper import XArmSDKArm, find_sdk_lib

    lib_path = find_sdk_lib()            # 自动定位 .so 文件
    arm = XArmSDKArm(lib_path, "can0")  # 创建左臂
    arm.init_arm_motors(...)
    arm.enable_all()
    arm.arm_mit_control(positions, velocities, kp_list, kd_list)
    arm.disable_all()
    arm.destroy()

SDK C API 对应关系（libxarm_can_sdk.so）：
  xarm_sdk_create             → XArmSDKArm.__init__
  xarm_sdk_init_arm_motors    → XArmSDKArm.init_arm_motors
  xarm_sdk_init_gripper_motor → XArmSDKArm.init_gripper_motor
  xarm_sdk_enable_all         → XArmSDKArm.enable_all
  xarm_sdk_disable_all        → XArmSDKArm.disable_all
  xarm_sdk_refresh_all        → XArmSDKArm.refresh_all
  xarm_sdk_recv_all           → XArmSDKArm.recv_all
  xarm_sdk_set_callback_mode_state_all → XArmSDKArm.set_callback_mode_state_all
  xarm_sdk_get_arm_joint_states → XArmSDKArm.get_arm_positions / get_arm_velocities
  xarm_sdk_arm_mit_control    → XArmSDKArm.arm_mit_control
  xarm_sdk_gripper_mit_control → XArmSDKArm.gripper_mit_control
  xarm_sdk_gripper_open       → XArmSDKArm.gripper_open
  xarm_sdk_gripper_close      → XArmSDKArm.gripper_close
  xarm_sdk_destroy            → XArmSDKArm.destroy
"""

import ctypes
import os
from ctypes import POINTER, c_char_p, c_float, c_int, c_uint32, c_void_p


# ──────────────────────────────────────────────────────────────
# C 结构体定义（与 xarm_can_sdk.h 中的定义对应）
# ──────────────────────────────────────────────────────────────

class MitParam(ctypes.Structure):
    """xarm_sdk_mit_param_t：MIT 控制命令。"""
    _fields_ = [
        ("pos",    c_float),   # 目标关节角（弧度）
        ("vel",    c_float),   # 目标关节速度（弧度/秒），位置控制时设为 0
        ("kp",     c_float),   # 位置增益
        ("kd",     c_float),   # 速度增益
        ("torque", c_float),   # 前馈力矩（Nm），通常设为 0
    ]


class JointState(ctypes.Structure):
    """xarm_sdk_joint_state_t：电机当前状态反馈。"""
    _fields_ = [
        ("pos",    c_float),   # 当前关节角（弧度）
        ("vel",    c_float),   # 当前关节速度（弧度/秒）
        ("torque", c_float),   # 当前力矩估计（Nm）
    ]


# 电机型号常量（与 xarm_can_sdk.h 中的枚举对应）
MOTOR_TYPE_DM4310    = 0
MOTOR_TYPE_DM4340    = 1
MOTOR_TYPE_DM6006    = 2
MOTOR_TYPE_DM8006    = 3
MOTOR_TYPE_DM8009    = 4
MOTOR_TYPE_DM10010L  = 5
MOTOR_TYPE_DM10010   = 6
MOTOR_TYPE_DM1015    = 7
MOTOR_TYPE_DMH3510   = 8
MOTOR_TYPE_DM_J4310_2EC = 9

# 错误码
XARM_SDK_OK                  = 0
XARM_SDK_ERR_INVALID_ARGUMENT = -2
XARM_SDK_ERR_INVALID_STATE   = -3
XARM_SDK_ERR_EXCEPTION       = -4

# 默认关节数
ARM_JOINT_COUNT = 7


# ──────────────────────────────────────────────────────────────
# SDK 库路径查找
# ──────────────────────────────────────────────────────────────

def find_sdk_lib(hint: str = None) -> str:
    """
    自动定位 libxarm_can_sdk.so 文件路径。

    查找优先级：
      1. 参数 hint（显式指定路径）
      2. 环境变量 XARM_CAN_SDK_LIB
      3. publish/xarm_can/package/lib/libxarm_can_sdk.so（工作区根目录下）
      4. xarm_can/build/ 中的 cmake 构建产物

    Args:
        hint: 可选的显式路径

    Returns:
        str: .so 文件的绝对路径

    Raises:
        FileNotFoundError: 找不到 .so 文件时
    """
    candidates = []

    if hint:
        candidates.append(hint)

    env_path = os.environ.get("XARM_CAN_SDK_LIB")
    if env_path:
        candidates.append(env_path)

    # 相对于此文件向上查找项目根目录
    this_dir = os.path.dirname(os.path.abspath(__file__))
    # 此文件：xarm_teleop/xarm_teleop_sdk/utils/
    # 项目根：../../../
    project_root = os.path.abspath(os.path.join(this_dir, "..", "..", "..", ".."))

    candidates += [
        os.path.join(project_root, "publish", "xarm_can", "package", "lib", "libxarm_can_sdk.so"),
        os.path.join(project_root, "xarm_can", "build", "libxarm_can_sdk.so"),
        os.path.join(project_root, "xarm_can", "sdk", "package", "lib", "libxarm_can_sdk.so"),
    ]

    for path in candidates:
        if path and os.path.isfile(path):
            return os.path.abspath(path)

    raise FileNotFoundError(
        "找不到 libxarm_can_sdk.so。请通过以下方式之一指定路径：\n"
        "  1. 设置环境变量：export XARM_CAN_SDK_LIB=/path/to/libxarm_can_sdk.so\n"
        "  2. 运行 build_publish_all.sh 生成发布包\n"
        "  3. 在 hw_config.yaml 中添加 can.sdk_lib_path 字段\n"
        f"  已搜索路径：{candidates}"
    )


def _bind_api(lib: ctypes.CDLL) -> None:
    """绑定 C API 函数签名，确保 ctypes 参数/返回值类型检查正确。"""
    lib.xarm_sdk_get_version.restype = c_char_p
    lib.xarm_sdk_get_version.argtypes = []

    lib.xarm_sdk_create.argtypes = [c_char_p, c_int, POINTER(c_void_p)]
    lib.xarm_sdk_create.restype = c_int

    lib.xarm_sdk_destroy.argtypes = [c_void_p]
    lib.xarm_sdk_destroy.restype = c_int

    lib.xarm_sdk_init_arm_motors.argtypes = [
        c_void_p, POINTER(c_int), POINTER(c_uint32), POINTER(c_uint32), c_int
    ]
    lib.xarm_sdk_init_arm_motors.restype = c_int

    lib.xarm_sdk_init_gripper_motor.argtypes = [c_void_p, c_int, c_uint32, c_uint32]
    lib.xarm_sdk_init_gripper_motor.restype = c_int

    lib.xarm_sdk_enable_all.argtypes = [c_void_p]
    lib.xarm_sdk_enable_all.restype = c_int

    lib.xarm_sdk_disable_all.argtypes = [c_void_p]
    lib.xarm_sdk_disable_all.restype = c_int

    lib.xarm_sdk_set_zero_all.argtypes = [c_void_p]
    lib.xarm_sdk_set_zero_all.restype = c_int

    lib.xarm_sdk_refresh_all.argtypes = [c_void_p]
    lib.xarm_sdk_refresh_all.restype = c_int

    lib.xarm_sdk_recv_all.argtypes = [c_void_p, c_int]
    lib.xarm_sdk_recv_all.restype = c_int

    lib.xarm_sdk_set_callback_mode_state_all.argtypes = [c_void_p]
    lib.xarm_sdk_set_callback_mode_state_all.restype = c_int

    lib.xarm_sdk_get_arm_joint_states.argtypes = [c_void_p, POINTER(JointState), c_int]
    lib.xarm_sdk_get_arm_joint_states.restype = c_int

    lib.xarm_sdk_get_gripper_state.argtypes = [c_void_p, POINTER(JointState)]
    lib.xarm_sdk_get_gripper_state.restype = c_int

    lib.xarm_sdk_arm_mit_control.argtypes = [c_void_p, POINTER(MitParam), c_int]
    lib.xarm_sdk_arm_mit_control.restype = c_int

    lib.xarm_sdk_gripper_mit_control.argtypes = [c_void_p, POINTER(MitParam)]
    lib.xarm_sdk_gripper_mit_control.restype = c_int

    lib.xarm_sdk_gripper_open.argtypes = [c_void_p, c_float, c_float]
    lib.xarm_sdk_gripper_open.restype = c_int

    lib.xarm_sdk_gripper_close.argtypes = [c_void_p, c_float, c_float]
    lib.xarm_sdk_gripper_close.restype = c_int

    lib.xarm_sdk_get_last_error.argtypes = [c_char_p, c_int]
    lib.xarm_sdk_get_last_error.restype = c_int


def _get_last_error(lib: ctypes.CDLL) -> str:
    buf = ctypes.create_string_buffer(512)
    lib.xarm_sdk_get_last_error(buf, len(buf))
    return buf.value.decode("utf-8", errors="replace")


def _check_ok(lib: ctypes.CDLL, ret: int, step: str) -> None:
    if ret == XARM_SDK_OK:
        return
    raise RuntimeError(
        f"[xarm_can SDK] {step} 失败（ret={ret}）: {_get_last_error(lib)}"
    )


# ──────────────────────────────────────────────────────────────
# 主封装类
# ──────────────────────────────────────────────────────────────

class XArmSDKArm:
    """
    单臂 xarm_can SDK 封装。

    封装了一个 CAN 接口对应的完整控制句柄，
    提供关节电机和夹爪电机的初始化、使能、MIT 控制接口。

    用法：
        arm = XArmSDKArm(lib_path="/path/to/libxarm_can_sdk.so", can_if="can0")
        arm.init_arm_motors(
            motor_types=[0]*7,
            send_ids=[0x01,0x02,0x03,0x04,0x05,0x06,0x07],
            recv_ids=[0x11,0x12,0x13,0x14,0x15,0x16,0x17],
        )
        arm.init_gripper_motor(motor_type=0, send_id=0x08, recv_id=0x18)
        arm.enable_all()
        arm.recv_all()
        arm.set_callback_mode_state_all()

        # 控制循环中
        pos = arm.get_arm_positions()
        vel = arm.get_arm_velocities()
        arm.arm_mit_control(
            positions=[0.0]*7,
            velocities=[0.0]*7,
            kp_list=[260.0]*7,
            kd_list=[15.0]*7,
        )
        arm.gripper_mit_control(pos=0.0, kp=10.0, kd=0.5)

        # 关闭
        arm.disable_all()
        arm.destroy()
    """

    # 共享同一个 ctypes.CDLL 实例（库只加载一次）
    _shared_lib: ctypes.CDLL = None
    _shared_lib_path: str = None

    def __init__(
        self,
        lib_path: str,
        can_if: str,
        enable_fd: bool = False,
        joint_count: int = ARM_JOINT_COUNT,
    ):
        """
        创建单臂控制句柄。

        Args:
            lib_path:    libxarm_can_sdk.so 的绝对路径
            can_if:      CAN 接口名，如 "can0"
            enable_fd:   是否使用 CAN FD 模式（需硬件支持）
            joint_count: 关节数量，默认 7
        """
        # 同一进程中复用同一个 CDLL 实例
        if (XArmSDKArm._shared_lib is None or
                XArmSDKArm._shared_lib_path != lib_path):
            lib = ctypes.CDLL(lib_path)
            _bind_api(lib)
            XArmSDKArm._shared_lib = lib
            XArmSDKArm._shared_lib_path = lib_path

        self._lib = XArmSDKArm._shared_lib
        self._can_if = can_if
        self._joint_count = joint_count
        self._handle = c_void_p()

        ret = self._lib.xarm_sdk_create(
            can_if.encode("utf-8"),
            1 if enable_fd else 0,
            ctypes.byref(self._handle),
        )
        _check_ok(self._lib, ret, f"xarm_sdk_create(can_if={can_if})")

        # 预分配状态数组（避免每步 malloc）
        self._arm_states = (JointState * joint_count)()
        self._gripper_state = JointState()
        self._motor_types_init = False
        self._gripper_init = False

    # ── 初始化 ──────────────────────────────────────────────────

    def init_arm_motors(
        self,
        motor_types: list,
        send_ids: list,
        recv_ids: list,
    ) -> None:
        """
        初始化关节电机映射。

        Args:
            motor_types: 每个关节的电机型号（整数常量，如 MOTOR_TYPE_DM4310=0）
            send_ids:    每个关节的 CAN 发送 ID（十六进制，如 0x01-0x07）
            recv_ids:    每个关节的 CAN 接收 ID（十六进制，如 0x11-0x17）
        """
        count = len(motor_types)
        if count != len(send_ids) or count != len(recv_ids):
            raise ValueError("motor_types, send_ids, recv_ids 长度必须相同")

        c_types  = (c_int    * count)(*motor_types)
        c_sends  = (c_uint32 * count)(*send_ids)
        c_recvs  = (c_uint32 * count)(*recv_ids)

        ret = self._lib.xarm_sdk_init_arm_motors(
            self._handle, c_types, c_sends, c_recvs, count
        )
        _check_ok(self._lib, ret, "xarm_sdk_init_arm_motors")
        self._joint_count = count
        self._arm_states = (JointState * count)()
        self._motor_types_init = True

    def init_gripper_motor(
        self,
        motor_type: int,
        send_id: int,
        recv_id: int,
    ) -> None:
        """
        初始化夹爪电机映射。

        Args:
            motor_type: 电机型号常量（如 MOTOR_TYPE_DM4310=0）
            send_id:    CAN 发送 ID（如 0x08）
            recv_id:    CAN 接收 ID（如 0x18）
        """
        ret = self._lib.xarm_sdk_init_gripper_motor(
            self._handle, motor_type, c_uint32(send_id), c_uint32(recv_id)
        )
        _check_ok(self._lib, ret, "xarm_sdk_init_gripper_motor")
        self._gripper_init = True

    # ── 使能/失能 ────────────────────────────────────────────────

    def enable_all(self) -> None:
        """使能所有电机（关节 + 夹爪）。"""
        ret = self._lib.xarm_sdk_enable_all(self._handle)
        _check_ok(self._lib, ret, "xarm_sdk_enable_all")

    def disable_all(self) -> None:
        """失能所有电机（关节 + 夹爪），电机变为无扭矩状态。"""
        ret = self._lib.xarm_sdk_disable_all(self._handle)
        _check_ok(self._lib, ret, "xarm_sdk_disable_all")

    def set_zero_all(self) -> None:
        """将所有电机当前位置设为零点（谨慎使用）。"""
        ret = self._lib.xarm_sdk_set_zero_all(self._handle)
        _check_ok(self._lib, ret, "xarm_sdk_set_zero_all")

    # ── CAN 通信 ─────────────────────────────────────────────────

    def refresh_all(self) -> None:
        """向所有电机发送状态查询请求（需配合 recv_all 使用）。"""
        ret = self._lib.xarm_sdk_refresh_all(self._handle)
        _check_ok(self._lib, ret, "xarm_sdk_refresh_all")

    def recv_all(self, timeout_us: int = 2000) -> None:
        """
        接收所有待处理的 CAN 反馈帧（更新内部状态缓存）。

        Args:
            timeout_us: 每帧等待超时（微秒），默认 2000μs = 2ms
        """
        self._lib.xarm_sdk_recv_all(self._handle, timeout_us)

    def set_callback_mode_state_all(self) -> None:
        """
        将所有电机的回调模式设为 STATE（上报位置/速度/力矩）。
        必须在 enable_all 之后调用。
        """
        ret = self._lib.xarm_sdk_set_callback_mode_state_all(self._handle)
        _check_ok(self._lib, ret, "xarm_sdk_set_callback_mode_state_all")

    # ── 状态读取 ─────────────────────────────────────────────────

    def get_arm_positions(self) -> list:
        """
        读取所有关节电机的当前位置。

        Returns:
            list[float]: 关节角列表（弧度），长度为 joint_count
        """
        ret = self._lib.xarm_sdk_get_arm_joint_states(
            self._handle, self._arm_states, self._joint_count
        )
        if ret != XARM_SDK_OK:
            return [0.0] * self._joint_count
        return [self._arm_states[i].pos for i in range(self._joint_count)]

    def get_arm_velocities(self) -> list:
        """
        读取所有关节电机的当前速度。

        Returns:
            list[float]: 关节速度列表（弧度/秒），长度为 joint_count
        """
        ret = self._lib.xarm_sdk_get_arm_joint_states(
            self._handle, self._arm_states, self._joint_count
        )
        if ret != XARM_SDK_OK:
            return [0.0] * self._joint_count
        return [self._arm_states[i].vel for i in range(self._joint_count)]

    def get_arm_states(self) -> list:
        """
        读取所有关节电机的完整状态（位置、速度、力矩）。

        Returns:
            list[tuple]: [(pos, vel, torque), ...] 长度为 joint_count
        """
        ret = self._lib.xarm_sdk_get_arm_joint_states(
            self._handle, self._arm_states, self._joint_count
        )
        if ret != XARM_SDK_OK:
            return [(0.0, 0.0, 0.0)] * self._joint_count
        return [
            (self._arm_states[i].pos,
             self._arm_states[i].vel,
             self._arm_states[i].torque)
            for i in range(self._joint_count)
        ]

    def get_gripper_state(self) -> tuple:
        """
        读取夹爪电机的当前状态。

        Returns:
            tuple: (pos, vel, torque)
        """
        ret = self._lib.xarm_sdk_get_gripper_state(
            self._handle, ctypes.byref(self._gripper_state)
        )
        if ret != XARM_SDK_OK:
            return (0.0, 0.0, 0.0)
        return (
            self._gripper_state.pos,
            self._gripper_state.vel,
            self._gripper_state.torque,
        )

    def get_gripper_position(self) -> float:
        """读取夹爪电机当前位置（弧度）。"""
        return self.get_gripper_state()[0]

    # ── 控制指令 ─────────────────────────────────────────────────

    def arm_mit_control(
        self,
        positions: list,
        velocities: list = None,
        kp_list: list = None,
        kd_list: list = None,
        torques: list = None,
    ) -> None:
        """
        向所有关节电机发送 MIT 控制指令。

        Args:
            positions:  目标关节角列表（弧度），长度为 joint_count
            velocities: 目标关节速度列表（弧度/秒），位置控制时可传 None（全零）
            kp_list:    各关节位置增益，None 时使用默认值（全 8.0）
            kd_list:    各关节速度增益，None 时使用默认值（全 0.8）
            torques:    各关节前馈力矩（Nm），None 时为全零
        """
        n = len(positions)
        if velocities is None:
            velocities = [0.0] * n
        if kp_list is None:
            kp_list = [8.0] * n
        if kd_list is None:
            kd_list = [0.8] * n
        if torques is None:
            torques = [0.0] * n

        CmdArray = MitParam * n
        cmds = CmdArray()
        for i in range(n):
            cmds[i].pos    = float(positions[i])
            cmds[i].vel    = float(velocities[i])
            cmds[i].kp     = float(kp_list[i])
            cmds[i].kd     = float(kd_list[i])
            cmds[i].torque = float(torques[i])

        ret = self._lib.xarm_sdk_arm_mit_control(self._handle, cmds, n)
        _check_ok(self._lib, ret, "xarm_sdk_arm_mit_control")

    def gripper_mit_control(
        self,
        pos: float,
        kp: float,
        kd: float,
        vel: float = 0.0,
        torque: float = 0.0,
    ) -> None:
        """
        向夹爪电机发送 MIT 控制指令。

        Args:
            pos:    目标位置（弧度）
            kp:     位置增益
            kd:     速度增益
            vel:    目标速度（弧度/秒），通常设为 0
            torque: 前馈力矩（Nm），通常设为 0
        """
        cmd = MitParam()
        cmd.pos    = float(pos)
        cmd.vel    = float(vel)
        cmd.kp     = float(kp)
        cmd.kd     = float(kd)
        cmd.torque = float(torque)

        ret = self._lib.xarm_sdk_gripper_mit_control(
            self._handle, ctypes.byref(cmd)
        )
        _check_ok(self._lib, ret, "xarm_sdk_gripper_mit_control")

    def gripper_open(self, kp: float = 50.0, kd: float = 1.0) -> None:
        """
        发送夹爪张开指令（快捷接口）。

        Args:
            kp: 位置增益（默认 50）
            kd: 速度增益（默认 1）
        """
        ret = self._lib.xarm_sdk_gripper_open(self._handle, c_float(kp), c_float(kd))
        _check_ok(self._lib, ret, "xarm_sdk_gripper_open")

    def gripper_close(self, kp: float = 50.0, kd: float = 1.0) -> None:
        """
        发送夹爪闭合指令（快捷接口）。

        Args:
            kp: 位置增益（默认 50）
            kd: 速度增益（默认 1）
        """
        ret = self._lib.xarm_sdk_gripper_close(self._handle, c_float(kp), c_float(kd))
        _check_ok(self._lib, ret, "xarm_sdk_gripper_close")

    # ── 生命周期 ─────────────────────────────────────────────────

    def destroy(self) -> None:
        """销毁句柄，释放 CAN 连接资源。通常在程序退出前调用。"""
        if self._handle:
            self._lib.xarm_sdk_destroy(self._handle)
            self._handle = c_void_p()

    def __del__(self):
        """析构时自动释放句柄（保险机制）。"""
        try:
            self.destroy()
        except Exception:
            pass

    @classmethod
    def get_sdk_version(cls, lib_path: str) -> str:
        """
        获取 SDK 版本字符串（无需创建句柄）。

        Args:
            lib_path: libxarm_can_sdk.so 路径

        Returns:
            str: 版本字符串，如 "1.0.0"
        """
        lib = ctypes.CDLL(lib_path)
        lib.xarm_sdk_get_version.restype = c_char_p
        return lib.xarm_sdk_get_version().decode("utf-8", errors="replace")
