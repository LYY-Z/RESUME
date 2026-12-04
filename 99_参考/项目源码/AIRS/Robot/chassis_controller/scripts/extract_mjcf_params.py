#!/usr/bin/env python3
import sys
import mujoco as mjc
import argparse
import numpy as np
from pathlib import Path
from transforms3d import quaternions
import yaml


def _get_subtree_body_ids(model, root_id: int):
    """获取以 root_id 为根的所有 body ID（包括自身）"""
    subtree = []
    stack = [root_id]
    while stack:
        bid = stack.pop()
        subtree.append(bid)
        # 查找所有直接子 body
        for i in range(model.nbody):
            if model.body_parentid[i] == bid:
                stack.append(i)
    return subtree

def extract_body_subtree_physics(xml_path: str, root_body_name: str, pitch_axis: str = "y"):
    """
    提取 body 子树的聚合物理参数（质量、质心、惯量）。
    所有结果均相对于 root_body 的 local frame。
    """
    model = mjc.MjModel.from_xml_path(xml_path)
    data = mjc.MjData(model)
    mjc.mj_forward(model, data)

    root_id = mjc.mj_name2id(model, mjc.mjtObj.mjOBJ_BODY, root_body_name)
    subtree_ids = _get_subtree_body_ids(model, root_id)

    # Root body 的 world 到 local 的变换
    root_pos_world = data.xpos[root_id]
    root_quat_world = data.xquat[root_id]
    root_rot_world_to_local = quaternions.quat2mat(root_quat_world)
    root_rot_local_to_world = root_rot_world_to_local.T.copy()

    total_mass = 0.0
    total_com_world = np.zeros(3)        # Σ m_i * com_i (world)
    total_I_world_origin = np.zeros((3, 3))  # Σ I_i about world origin

    for bid in subtree_ids:
        m_i = model.body_mass[bid]
        if m_i == 0:
            continue

        # --- 质心计算 ---
        ipos_local = model.body_ipos[bid]  # com relative to body origin (local)
        body_pos_world = data.xpos[bid]
        body_quat_world = data.xquat[bid]
        R_body = quaternions.quat2mat(body_quat_world)
        com_i_world = body_pos_world + R_body @ ipos_local

        total_mass += m_i
        total_com_world += m_i * com_i_world

        # --- 惯量计算：绕 world 原点 ---
        I_local_diag = model.body_inertia[bid]
        I_local = np.diag(I_local_diag)  # about body origin, in local frame
        I_body_world = R_body @ I_local @ R_body.T  # about body origin, in world frame

        # 平行轴：从 body origin → world origin
        r = body_pos_world  # vector from world origin to body origin
        I_world_origin = I_body_world + m_i * (np.dot(r, r) * np.eye(3) - np.outer(r, r))
        total_I_world_origin += I_world_origin

    if total_mass == 0:
        raise ValueError(f"Zero mass in subtree of '{root_body_name}'")

    # 整体质心（world）
    com_world = total_com_world / total_mass

    # 总惯量绕 world 原点 → 平移到 root body 原点
    r_root = root_pos_world
    I_root_origin_world = total_I_world_origin - total_mass * (
        np.dot(r_root, r_root) * np.eye(3) - np.outer(r_root, r_root)
    )

    # 转换到 root body local frame
    I_root_origin_local = root_rot_world_to_local @ I_root_origin_world @ root_rot_local_to_world

    # 质心在 root local frame
    com_local = root_rot_world_to_local @ (com_world - root_pos_world)

    l_com = np.linalg.norm(com_local)

    # 提取旋转轴惯量
    I_scalar_x = I_root_origin_local[0, 0]
    I_scalar_y = I_root_origin_local[1, 1]

    return {
        "m": float(total_mass),
        "com_local": com_local,
        "l_com": float(l_com),
        "I_origin_scalar_x": float(I_scalar_x),
        "I_origin_scalar_y": float(I_scalar_y),
        "I_origin_matrix": I_root_origin_local
    }


if __name__ == "__main__":
    ws_dir = Path(__file__).parent.parent.parent.resolve()
    mdoel_params_path = ws_dir / 'chassis_controller/config/model_params.yaml'

    parser = argparse.ArgumentParser(description='extract MJCF parameters for LQR controller')
    parser.add_argument('--robot', default='BWR1-1', help='robot name')
    args = parser.parse_args(sys.argv[1:])
    xml_path = str(ws_dir / 'mujoco_rl_env/ballbotgym/assets' / f'{args.robot}.xml')

    print("Load MJCF from:", xml_path)

    # 假设你的 XML 中有：
    torso_name = "torso"
    ball_name = "ball"

    # 提取小车：通常只关心质量
    ball_info = extract_body_subtree_physics(xml_path, ball_name)
    m_ball = ball_info["m"]

    # 提取连杆（如 "torso"），假设绕 y 轴旋转
    torso_info = extract_body_subtree_physics(xml_path, torso_name, pitch_axis="y")

    print(f"Ball mass: {m_ball:.4f} kg")
    print(f"Torso mass: {torso_info['m']:.4f} kg")
    print(f"Torso COM local: {torso_info['com_local']}")
    print(f"Torso l_com: {torso_info['l_com']:.4f} m")
    print(f"Torso Ix: {torso_info['I_origin_scalar_x']:.6f} kg·m²")
    print(f"Torso Iy: {torso_info['I_origin_scalar_y']:.6f} kg·m²")


    # 传递给你的 LQR 控制器    
    with open(mdoel_params_path, 'r') as f:
        params = yaml.load(f, Loader=yaml.FullLoader)

    params['m'] = round(m_ball, 4)
    params['M'] = round(torso_info['m'], 4)
    params['l'] = round(torso_info['l_com'], 4)
    params['Ixx'] = round(torso_info['I_origin_scalar_x'], 4)
    params['Iyy'] = round(torso_info['I_origin_scalar_y'], 4)

    with open(mdoel_params_path, 'w') as f:
        yaml.dump(params, f, default_flow_style=False, allow_unicode=True)
