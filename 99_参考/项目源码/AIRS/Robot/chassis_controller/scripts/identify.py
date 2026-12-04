#!/usr/bin/env python
import numpy as np
import pandas as pd
from scipy.optimize import least_squares
import matplotlib.pyplot as plt

# ========================
# 1. 用户配置区（修改这里）
# ========================
CSV_FILE = "/home/ylk/Projects/bwr/src/chassis_controller/saves/state/robot_data_1767004941.csv"  # 替换为你的CSV路径

# 已知几何/物理常量（若已标定）
R = 0.08  # 轮半径 [m]，必须提供！
g = 9.81  # 重力加速度

# 初始猜测（非常重要！需根据实际系统设定）
# 顺序: [m, M, l, Jw, I, tau_s, tau_c, b]
x0 = np.array([
    3.0,   # m: 轮子质量 (kg)
    15.0,   # M: 摆杆质量 (kg)
    0.4,  # l: 摆杆质心到轮轴距离 (m)
    1e-4,  # Jw: 单轮转动惯量 (kg·m²)
    1e-3,  # I: 摆杆绕质心转动惯量 (kg·m²)
    0.01,  # tau_s: 静摩擦 (N·m)
    0.005, # tau_c: 库仑摩擦 (N·m)
    0.001  # b: 粘滞系数 (N·m·s)
])

# 参数边界（防止无物理意义的解）
lb = [0.1, 1.0, 0.02, 1e-6, 1e-6, 1e-4, 1e-4, 1e-6]
ub = [5.0, 50.0, 2.0, 1e-2, 1e-1, 0.1, 0.1, 0.1]

# 是否绘制结果
PLOT = True

# ========================
# 2. 摩擦力模型
# ========================
def compute_friction_torque(omega, tau_cmd, tau_s, tau_c, b, R):
    """
    计算实际作用在轮子上的净力矩 tau_net = tau_cmd - tau_fric
    omega: 轮子角速度 = v / R
    """
    # 静摩擦判断（轮子静止且指令力矩不足）
    stationary = np.abs(omega) < 1e-4
    tau_net = np.empty_like(tau_cmd)

    # 动态区域：库仑 + 粘滞
    moving = ~stationary
    sign_omega = np.sign(omega[moving])
    tau_fric_moving = tau_c + b * omega[moving]
    tau_net[moving] = tau_cmd[moving] - sign_omega * tau_fric_moving

    # 静止区域
    if np.any(stationary):
        # 未突破静摩擦：净力矩为0
        not_broken = np.abs(tau_cmd[stationary]) <= tau_s
        tau_net[stationary][not_broken] = 0.0

        # 突破静摩擦：进入动摩擦
        broken = ~not_broken
        if np.any(broken):
            idx_broken = np.where(stationary)[0][broken]
            sign_cmd = np.sign(tau_cmd[idx_broken])
            # 假设突破瞬间速度方向与指令一致
            tau_fric_static = tau_c + b * (sign_cmd * 1e-5)  # 微小速度
            tau_net[idx_broken] = tau_cmd[idx_broken] - sign_cmd * tau_fric_static

    return tau_net

# ========================
# 3. 动力学残差函数
# ========================
def dynamics_residuals(params, data, R, g):
    """
    计算两个动力学方程的残差
    params: [m, M, l, Jw, I, tau_s, tau_c, b]
    data: DataFrame with columns ['v', 'a', 'theta', 'omega', 'alpha', 'tau_cmd']
          其中 a = dv/dt, alpha = domega/dt 由数据预处理得到
    """
    m, M, l, Jw, I, tau_s, tau_c, b = params
    v = data['base_vel_x'].values       # x_dot
    a = data['base_acc_x'].values       # x_ddot
    theta = data['imu_ori_p'].values
    omega = data['imu_ang_vel_y'].values  # theta_dot
    alpha = data['ang_acc_y'].values  # theta_ddot
    tau_cmd = -data['chassis_tq_y'].values

    # 计算摩擦后的净力矩
    wheel_omega = v / R
    tau_net = compute_friction_torque(wheel_omega, tau_cmd, tau_s, tau_c, b, R)

    # 方程1: x方向
    eq1 = (m + Jw / R**2 + M) * a \
          + M * l * alpha * np.cos(theta) \
          - M * l * omega**2 * np.sin(theta) \
          - tau_net / R

    # 方程2: theta方向
    eq2 = M * l * a * np.cos(theta) \
          + (M * l**2 + I) * alpha \
          - M * g * l * np.sin(theta)

    # 合并残差（可加权）
    residuals = np.concatenate([eq1, eq2])
    return residuals

# ========================
# 4. 主程序
# ========================
def main():
    # 读取数据
    df = pd.read_csv(CSV_FILE)
    print("原始数据列名:", df.columns.tolist())
    
    # 预处理：计算加速度 a = dv/dt, alpha = domega/dt
    # 假设数据按时间排序且等间隔
    dt = df['timestamp'].iloc[1] - df['timestamp'].iloc[0]  # 时间步长
    a = np.gradient(df['base_vel_x'].values, dt)
    alpha = np.gradient(df['imu_ang_vel_y'].values, dt)
    
    df['base_acc_x'] = a
    df['ang_acc_y'] = alpha

    # 可选：滤波（例如移动平均）以减少数值微分噪声
    # window = 5
    # df['a'] = df['a'].rolling(window=window, center=True).mean().fillna(method='bfill').fillna(method='ffill')
    # df['alpha'] = df['alpha'].rolling(window=window, center=True).mean().fillna(method='bfill').fillna(method='ffill')

    # 执行最小二乘辨识
    print("开始参数辨识...")
    res = least_squares(
        dynamics_residuals,
        x0,
        args=(df, R, g),
        bounds=(lb, ub),
        method='trf',
        loss='huber',  # 对异常值鲁棒
        f_scale=0.1
    )

    print("\n辨识完成！")
    param_names = ['m', 'M', 'l', 'Jw', 'I', 'tau_s', 'tau_c', 'b']
    estimates = res.x
    for name, val in zip(param_names, estimates):
        print(f"{name:6s} = {val:.6f}")

    # 计算参数标准差（近似置信度）
    # J: Jacobian at solution
    J = res.jac
    residuals = res.fun
    n_data = len(residuals)
    n_param = len(estimates)
    dof = n_data - n_param  # 自由度
    mse = np.sum(residuals**2) / dof  # 均方误差
    try:
        cov = mse * np.linalg.inv(J.T @ J)  # 协方差矩阵
        std = np.sqrt(np.diag(cov))         # 标准差
        print("\n参数标准差（越小越可信）:")
        for name, s in zip(param_names, std):
            print(f"{name:6s} ± {s:.6f}")
    except np.linalg.LinAlgError:
        print("\n警告：协方差矩阵奇异，无法计算标准差（可能参数不可辨识或数据不足）")
        std = np.full_like(estimates, np.nan)

    # 绘图：残差分布
    if PLOT:
        plt.figure(figsize=(12, 5))
        plt.subplot(1, 2, 1)
        plt.plot(residuals[:len(df)], label='Eq1 (x-direction)', alpha=0.7)
        plt.plot(residuals[len(df):], label='Eq2 (theta-direction)', alpha=0.7)
        plt.title('Dynamics Residuals')
        plt.xlabel('Sample')
        plt.ylabel('Residual')
        plt.legend()
        plt.grid(True)

        plt.subplot(1, 2, 2)
        plt.hist(residuals, bins=50, alpha=0.7)
        plt.title('Residual Distribution')
        plt.xlabel('Residual')
        plt.ylabel('Frequency')
        plt.grid(True)
        plt.tight_layout()
        plt.show()

    # 保存结果
    result_df = pd.DataFrame({
        'Parameter': param_names,
        'Estimate': estimates,
        'StdDev': std
    })
    result_df.to_csv('identified_parameters.csv', index=False)
    print("\n结果已保存到 'identified_parameters.csv'")

if __name__ == "__main__":
    main()