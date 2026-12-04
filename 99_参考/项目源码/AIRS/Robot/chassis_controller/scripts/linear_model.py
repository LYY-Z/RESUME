#!/usr/bin/env python3
from pathlib import Path
import numpy as np
import control
import yaml


class BalanceBotDynamics(object):
    def __init__(self, m, R, J_w, M, l, I, g=9.81):
        """
        初始化平衡车参数
        :param m: 轮子质量 (kg)
        :param R: 轮子半径 (m)
        :param J_w: 轮子绕轴转动惯量 (kg·m²)
        :param M: 摆杆质量 (kg)
        :param l: 摆杆质心到轮轴距离 (m)
        :param I: 摆杆绕质心转动惯量 (kg·m²)
        :param g: 重力加速度 (m/s²), 默认 9.81
        """
        self.m = m
        self.R = R
        self.J_w = J_w
        self.M = M
        self.l = l
        self.I = I
        self.g = g
        
        # 计算线性化所需的常量
        self.A11 = m + J_w / R**2 + M
        self.A12 = M * l
        self.A22 = M * l**2 + I
        self.delta = self.A11 * self.A22 - self.A12**2  # 行列式 Δ
    
    def linearize(self):
        """计算线性化系统的A、B矩阵"""
        # 预计算常用项
        M, l, g, delta = self.M, self.l, self.g, self.delta
        A11, A12, A22 = self.A11, self.A12, self.A22
        
        # 构建A矩阵 (4x4)
        A = np.zeros((4, 4))
        A[0, 1] = 1.0  # dx/dt = x_v
        A[1, 2] = - (M**2 * g * l**2) / delta  # d(x_v)/dt 与 θ 的关系项
        A[2, 3] = 1.0  # dθ/dt = θ_v
        A[3, 2] = (A11 * M * g * l) / delta  # d(θ_v)/dt 与 θ 的关系项
        
        # 构建B矩阵 (4x1)
        B = np.zeros((4, 1))
        B[1, 0] = A22 / (delta * self.R)    # d(x_v)/dt 与 τ 的关系
        B[3, 0] = -A12 / (delta * self.R)   # d(θ_v)/dt 与 τ 的关系
        
        return A, B
    

class BWRDynamics(object):
    def __init__(self, m, R, J_w, M, l, Ixx, Iyy, r, theta, g=9.81, **kwargs):
        """
        初始化平衡车参数
        :param m: 球轮质量 (kg)
        :param R: 球轮半径 (m)
        :param J_w: 轮子绕轴转动惯量 (kg·m²)
        :param M: 摆杆质量 (kg)
        :param l: 摆杆质心到轮轴距离 (m)
        :param Ixx: 摆杆绕x轴质心转动惯量 (kg·m²)
        :param Iyy: 摆杆绕y轴质心转动惯量 (kg·m²)
        :param r: 全向轮半径 (m)
        :param theta: 接触点纬度 (degree)
        :param g: 重力加速度 (m/s²), 默认 9.81
        """
        self.model_x = BalanceBotDynamics(m, R, J_w, M, l, Ixx, g)
        self.model_y = BalanceBotDynamics(m, R, J_w, M, l, Iyy, g)
        self.R = R
        self.r = r
        self.theta = theta

    def linearize(self):
        """计算线性化系统的A、B矩阵"""

        Ax, Bx = self.model_x.linearize()
        Ay, By = self.model_y.linearize()

        return Ax, Bx, Ay, By
    
    def kinematics(self):
        theta = np.radians(self.theta)  # 接触点纬度
        st, ct = np.sin(theta), np.cos(theta)
        ik = -(self.R/self.r) * np.array([
            [st*np.cos(0.0), st*np.sin(0.0), -ct],
            [st*np.cos(2*np.pi/3), st*np.sin(2*np.pi/3), -ct],
            [st*np.cos(4*np.pi/3), st*np.sin(4*np.pi/3), -ct]
        ])
        fk = np.linalg.inv(ik)

        return fk, ik
    
    def design_lqr(self, Ax, Bx, Ay, By, Q, R):
        """
        设计LQR控制器
        :param Q: 状态权重矩阵 (nxn)
        :param R: 控制权重矩阵 (mxm)
        :return: LQR增益矩阵 K (mxn)
        """
        Q = np.diag(Q)
        R = np.diag(R)
        Kx, _, _ = control.lqr(Ax, Bx, Q, R)
        Ky, _, _ = control.lqr(Ay, By, Q, R)

        return Kx.flatten(), Ky.flatten()


# 示例使用
if __name__ == "__main__":
    ws_dir = Path(__file__).parent.parent.parent.resolve()
    lqr_params_path = ws_dir / 'chassis_controller/config/lqr_params.yaml'
    model_params_path = ws_dir / 'chassis_controller/config/model_params.yaml'
    # 系统参数
    with open(model_params_path, 'r') as f:
        params = yaml.load(f, Loader=yaml.FullLoader)
    with open(lqr_params_path, 'r') as f:
        lqr_params = yaml.load(f, Loader=yaml.FullLoader)
        Q = lqr_params['Q']
        R = lqr_params['R']
    
    # 初始化系统
    bot = BWRDynamics(**params)
    Ax, Bx, Ay, By = bot.linearize()
    fk, ik = bot.kinematics()

    params['Ax'] = Ax.round(6).tolist()
    params['Bx'] = Bx.round(6).tolist()
    params['Ay'] = Ay.round(6).tolist()
    params['By'] = By.round(6).tolist()
    params['fk'] = fk.round(6).tolist()
    params['ik'] = ik.round(6).tolist()

    Kx, Ky = bot.design_lqr(Ax, Bx, Ay, By, Q, R)

    print('LQR 控制增益：')
    print('Kx = ', Kx.round(4))
    print('Ky = ', Ky.round(4))

    print('调整为可用的 LQR 控制增益：')
    Kx[0] *= 0.5
    Kx[1] *= 2.0
    Ky[0] *= 0.5
    Ky[1] *= 2.0
    print('Kx = ', Kx.round(4))
    print('Ky = ', Ky.round(4))

    print('调整为 PID 控制增益：')
    kp_x = Kx[0] / Kx[2]
    kv_x = Kx[1] / Kx[2]
    k_theta_x = -Kx[2]
    k_omega_x = -Kx[3]
    kp_y = Ky[0] / Ky[2]
    kv_y = Ky[1] / Ky[2]
    k_theta_y = -Ky[2]
    k_omega_y = -Ky[3]
    print('x: kp = %.4f, kv = %.4f, k_theta = %.4f, k_omega = %.4f]' % (kp_x, kv_x, k_theta_x, k_omega_x))
    print('y: kp = %.4f, kv = %.4f, k_theta = %.4f, k_omega = %.4f]' % (kp_y, kv_y, k_theta_y, k_omega_y))

    with open(model_params_path, 'w') as f:
        yaml.dump(params, f, default_flow_style=False, allow_unicode=True)
    
    