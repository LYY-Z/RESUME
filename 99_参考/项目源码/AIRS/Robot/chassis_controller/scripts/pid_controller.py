from typing import Union
import numpy as np

# Use ROS
import rospy
from chassis_controller.srv import SetPidParams, SetPidParamsResponse, SetPidParamsRequest


class PIDController(object):
    def __init__(self, kp:float, ki=0.0, kd=0.0, dt=0.01, max_intg=np.inf, max_output=np.inf, is_angle=False, ros_service_name=None):
        """
        初始化PID控制器
        Args:
            kp: 比例增益
            ki: 积分增益
            kd: 微分增益
            dt: 采样时间
            max_intg: 积分项最大值
            max_output: 输出最大值
            is_angle: 是否为角度控制
            ros_service_name: 使用的 PID 增益设置 ROS 服务名称
        """
        self.kp = kp
        self.ki = ki
        self.kd = kd
        self.dt = dt
        self.max_intg = max_intg
        self.max_output = max_output
        self.is_angle = is_angle
        self.i_error = 0.0
        self.last_error = 0.0
        self.ros_service_name = ros_service_name

        # Use ROS
        if self.ros_service_name:
            rospy.Service(ros_service_name, SetPidParams, self._set_pid_params)
        # Use ROS

    def reset(self):
        self.i_error = 0.0

    def __call__(self, 
            x:Union[float, np.ndarray], 
            xd:Union[float, np.ndarray]=None, 
            tx:Union[float, np.ndarray]=0.0, 
            txd:Union[float, np.ndarray]=0.0
        ) -> float:
        """
        计算PID结果

        Args:
            x: 当前位置
            xd: 微分项
            tx: 目标位置
            txd: 目标微分项

        Returns:
            float: 控制输出
        """
        # Get error
        error = tx - x
        if self.is_angle:
            error = (error + np.pi) % (2 * np.pi) - np.pi

        # Get integral error
        self.i_error += error * self.dt
        self.i_error = np.clip(self.i_error, -self.max_intg, self.max_intg)

        # Get differential error
        if xd is not None:
            d_error = txd - xd
        else:
            d_error = (error - self.last_error) / self.dt
        self.last_error = error

        # Get output
        output = self.kp * error + self.ki * self.i_error + self.kd * d_error

        return np.clip(output, -self.max_output, self.max_output)
    
    # Use ROS
    def _set_pid_params(self, req: SetPidParamsRequest):
        """
        设置 PID 参数的ROS服务回调函数

        Args:
            req: 设置 PID 参数的 ROS Service 请求对象.

        Returns:
            SetPidParamsResponse: 返回的响应.
        """
        try:
            rospy.loginfo(f"收到新的 PID 增益：Kp={req.p}, Ki={req.i}, Kd={req.d}, 积分上限={req.i_clamp}, 输出上限={req.o_clamp}")
            self.kp = req.p
            self.ki = req.i
            self.kd = req.d
            self.max_intg = req.i_clamp
            self.max_output = req.o_clamp
            self.reset()  # 每次收到新的控制增益时，重置积分项和前一个误差值
            
            return SetPidParamsResponse(success=True)
        
        except Exception as e:
            return SetPidParamsResponse(success=False, message=str(e))
    # Use ROS
