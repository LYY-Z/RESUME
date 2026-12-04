#!/usr/bin/env python3
import pygame
import rospy
from geometry_msgs.msg import Twist
from std_srvs.srv import SetBool

class XboxController:
    """Xbox手柄控制器类"""
    
    def __init__(self, joystick_id=0):
        """初始化手柄"""
        pygame.init()
        pygame.joystick.init()
        
        # 确保有可用手柄
        if pygame.joystick.get_count() == 0:
            raise RuntimeError("未检测到手柄设备")
        
        self.joystick = pygame.joystick.Joystick(joystick_id)
        self.joystick.init()
        
        rospy.loginfo(f"已连接手柄: {self.joystick.get_name()}")
        
        # 摇杆轴映射（根据Xbox手柄布局）
        self.AXIS_LEFT_Y = 1      # 左摇杆Y轴 - 前后移动
        self.AXIS_LEFT_X = 0      # 左摇杆X轴 - 左右移动
        self.AXIS_RIGHT_X = 3     # 右摇杆X轴 - 偏航
        
        # 按键映射（常见Xbox手柄映射，可能需按实际设备微调）
        self.BUTTON_A = 0         # A键
        self.BUTTON_B = 1         # B键
        self.BUTTON_LB = 4        # L1 (Left Bumper)
        
        # 死区阈值（避免摇杆回中时的微小漂移）
        self.deadzone = rospy.get_param('~deadzone', 0.1)
        
    def read_axes(self):
        """读取摇杆轴数据并应用死区处理"""
        pygame.event.pump()  # 强制更新手柄状态
        
        # 读取原始轴数据
        left_y = -self.joystick.get_axis(self.AXIS_LEFT_Y)    # 前后
        left_x = -self.joystick.get_axis(self.AXIS_LEFT_X)     # 左右
        right_x = -self.joystick.get_axis(self.AXIS_RIGHT_X)  # 偏航
        
        # 应用死区
        left_y = self.apply_deadzone(left_y)
        left_x = self.apply_deadzone(left_x)
        right_x = self.apply_deadzone(right_x)
        
        return left_y, left_x, right_x

    def get_button(self, button_id):
        """读取指定按钮状态（0或1）"""
        return self.joystick.get_button(button_id)

    def is_combo_pressed(self, main_button, modifier_button):
        """判断组合键是否按下（如 L1 + A）"""
        return self.get_button(main_button) and self.get_button(modifier_button)

    def apply_deadzone(self, value):
        """应用死区处理"""
        if abs(value) < self.deadzone:
            return 0.0
        return value


class JoyControlNode:
    """ROS节点类，用于发布手柄控制指令"""
    
    def __init__(self):
        """初始化ROS节点"""
        rospy.init_node('joystick_node', anonymous=True)
        
        # 创建手柄控制器
        self.controller = XboxController()
        self.pub = rospy.Publisher('/cmd_vel', Twist, queue_size=10)
        
        # 创建服务客户端（等待服务可用，最多等待5秒）
        rospy.loginfo("等待 /enable_controller 服务...")
        try:
            rospy.wait_for_service('/enable_controller', timeout=5.0)
            self.enable_srv = rospy.ServiceProxy('/enable_controller', SetBool)
            rospy.loginfo("服务 /enable_controller 已连接")
        except rospy.ROSException as e:
            self.enable_srv = None
            rospy.logwarn("服务 /enable_controller 不可用！请检查 controller_manager 或相关节点。")
        
        # 发布频率 (Hz)
        self.rate = rospy.Rate(rospy.get_param('~rate', 10))
        
        # 缩放因子参数
        self.linear_scale = rospy.get_param('~linear_scale', 0.1)
        self.angular_scale = rospy.get_param('~angular_scale', 0.5)
        
        # 控制指令
        self.cmd_msg = Twist()
        
        # 用于防抖：避免重复快速触发 service
        self.last_service_call_time = rospy.Time.now()
        self.service_debounce = rospy.Duration(0.3)  # 至少间隔0.3秒

    def call_service(self, enable):
        """调用 /enable_controller 服务"""
        now = rospy.Time.now()
        if now - self.last_service_call_time < self.service_debounce:
            return  # 防抖：忽略太频繁的请求
        
        if self.enable_srv is not None:
            try:
                resp = self.enable_srv(data=enable)
                if resp.success:
                    rospy.loginfo(f"✅ 控制器 {'启用' if enable else '禁用'} 成功: {resp.message}")
                else:
                    rospy.logwarn(f"⚠️ 控制器 {'启用' if enable else '禁用'} 失败: {resp.message}")
            except rospy.ServiceException as e:
                rospy.logerr(f"❌ 调用服务失败: {e}")
            finally:
                self.last_service_call_time = now

    def publish_control(self):
        """主发布循环"""
        rospy.loginfo("开始发布控制指令...")
        rospy.loginfo("左摇杆 - 前后/左右移动 | 右摇杆 - 偏航")
        rospy.loginfo("组合键: [L1 + A] 启用控制器, [L1 + B] 禁用控制器")
        rospy.loginfo(f"缩放因子: 线性={self.linear_scale}, 角速度={self.angular_scale}")
        
        while not rospy.is_shutdown():
            try:
                # 读取手柄数据
                linear_y, linear_x, angular_z = self.controller.read_axes()
                
                # 填充消息（使用节点自身的缩放因子）
                self.cmd_msg.linear.x = linear_y * self.linear_scale      # 前后速度
                self.cmd_msg.linear.y = linear_x * self.linear_scale      # 左右速度
                self.cmd_msg.angular.z = angular_z * self.angular_scale  # 角速度
                
                # 发布消息
                self.pub.publish(self.cmd_msg)
                
                # 🔑 新增：检测组合键并调用服务
                if self.controller.is_combo_pressed(self.controller.BUTTON_LB, self.controller.BUTTON_A):
                    self.call_service(True)   # L1 + A → enable=True
                elif self.controller.is_combo_pressed(self.controller.BUTTON_LB, self.controller.BUTTON_B):
                    self.call_service(False)  # L1 + B → enable=False

                # 可选：调试输出
                if rospy.get_param('~debug', False):
                    rospy.loginfo_throttle(1.0, 
                        f"控制指令: linear.x={self.cmd_msg.linear.x:.3f}, linear.y={self.cmd_msg.linear.y:.3f}, angular.z={self.cmd_msg.angular.z:.3f}")
                
                self.rate.sleep()
                
            except pygame.error as e:
                rospy.logerr(f"手柄连接错误: {e}")
                break
            except Exception as e:
                rospy.logerr(f"发生错误: {e}")
                break
    
    def shutdown(self):
        """关闭手柄连接"""
        pygame.quit()
        rospy.loginfo("手柄控制节点已关闭")


def main():
    """主函数"""
    try:        
        # 创建ROS节点
        node = JoyControlNode()
        
        # 设置关闭回调
        rospy.on_shutdown(node.shutdown)
        
        # 开始发布控制指令
        node.publish_control()
        
    except RuntimeError as e:
        rospy.logerr(str(e))
    except Exception as e:
        rospy.logerr(f"初始化失败: {e}")
    finally:
        pygame.quit()


if __name__ == '__main__':
    main()