#!/usr/bin/env python3
import pygame
import rospy
import threading
from geometry_msgs.msg import Twist
from std_srvs.srv import SetBool, SetBoolRequest
from pcl_msgs.srv import UpdateFilename, UpdateFilenameRequest


class GenericController:
    """通用手柄控制器类"""
    
    def __init__(self, joystick_id=0):
        """初始化手柄"""
        pygame.init()
        pygame.joystick.init()
        
        if pygame.joystick.get_count() == 0:
            raise RuntimeError("未检测到手柄设备")
        
        self.joystick = pygame.joystick.Joystick(joystick_id)
        self.joystick.init()
        rospy.loginfo(f"已连接手柄: {self.joystick.get_name()}")
        
        # 从 ROS 参数读取映射
        # 轴类
        self.AXIS_L_X = rospy.get_param("~axis_left_x", 0)  # 摇杆轴 LX
        self.AXIS_L_Y = rospy.get_param("~axis_left_y", 1)  # 摇杆轴 LY
        self.TRIGGER_L2 = rospy.get_param("~axis_trigger_left", 2)  # 扳机轴 L2
        self.AXIS_R_X = rospy.get_param("~axis_right_x", 3)  # 摇杆轴 RX
        self.AXIS_R_Y = rospy.get_param("~axis_right_y", 4)  # 摇杆轴 RY
        self.TRIGGER_R2 = rospy.get_param("~axis_trigger_right", 5)  # 扳机轴 R2
        # 按钮类
        self.BTN_R_DOWN = rospy.get_param("~button_face_bottom", 0)  # A / X
        self.BTN_R_RIGHT = rospy.get_param("~button_face_right", 1)  # B / O
        self.BTN_R_TOP = rospy.get_param("~button_face_top", 2)  # Y / △
        self.BTN_R_LEFT = rospy.get_param("~button_face_left", 3)  # X / □
        self.BTN_L1 = rospy.get_param("~button_shoulder_left", 4)  # L1
        self.BTN_R1 = rospy.get_param("~button_shoulder_right", 5)  # R1
        self.BTN_SELECT = rospy.get_param("~button_select", 6)  # View
        self.BTN_START = rospy.get_param("~button_start", 7)  # Menu
        self.BTN_GUIDE = rospy.get_param("~button_guide", 8)  # Xbox / PS
        self.BTN_L3 = rospy.get_param("~button_stick_left", 9)  # L3
        self.BTN_R3 = rospy.get_param("~button_stick_right", 10)  # R3

        self.deadzone = rospy.get_param("~deadzone", 0.1)

    def read_axes(self):
        pygame.event.pump()
        linear_y = -self.joystick.get_axis(self.AXIS_L_Y)
        linear_x = -self.joystick.get_axis(self.AXIS_L_X)
        angular_z = -self.joystick.get_axis(self.AXIS_R_X)
        linear_z = -self.joystick.get_axis(self.AXIS_R_Y)

        return (
            self.apply_deadzone(linear_y),
            self.apply_deadzone(linear_x),
            self.apply_deadzone(linear_z),
            self.apply_deadzone(angular_z)
        )
    
    def read_trigger(self):
        pygame.event.pump()
        # 从 [-1, 1] 归一化到 [0, 1]
        trigger_l2 = self.joystick.get_axis(self.TRIGGER_L2) / 2 + 0.5
        trigger_r2 = self.joystick.get_axis(self.TRIGGER_R2) / 2 + 0.5

        return (
            self.apply_deadzone(trigger_l2),
            self.apply_deadzone(trigger_r2)
        )

    def get_button(self, button_id):
        return self.joystick.get_button(button_id)
    
    def get_hat(self, hat_id=0):
        return self.joystick.get_hat(hat_id)

    def is_combo_pressed(self, main_button, modifier_button):
        return self.get_button(main_button) and self.get_button(modifier_button)

    def apply_deadzone(self, value):
        return 0.0 if abs(value) < self.deadzone else value


class JoyControlNode:
    def __init__(self):
        rospy.init_node('joystick_node', anonymous=True)
        self.controller = GenericController()
        self.pub = rospy.Publisher('/cmd_vel', Twist, queue_size=10)

        # 服务客户端
        self.enable_srv = None
        self.arm_action_srv = None

        rospy.loginfo("等待 /enable_controller 服务...")
        try:
            rospy.wait_for_service('/enable_controller', timeout=1.0)
            self.enable_srv = rospy.ServiceProxy('/enable_controller', SetBool)
            rospy.loginfo("服务 /enable_controller 已连接")
        except rospy.ROSException:
            rospy.logwarn("服务 /enable_controller 不可用！")

        rospy.loginfo("等待 /Arm/Action 服务...")
        try:
            rospy.wait_for_service('/Arm/Action', timeout=1.0)
            self.arm_action_srv = rospy.ServiceProxy('/Arm/Action', UpdateFilename)
            rospy.loginfo("服务 /Arm/Action 已连接")
        except rospy.ROSException:
            rospy.logwarn("服务 /Arm/Action 不可用！")

        self.rate = rospy.Rate(rospy.get_param('~rate', 10))
        self.linear_scale = rospy.get_param('~linear_scale', 0.1)
        self.angular_scale = rospy.get_param('~angular_scale', 0.4)

        self.cmd_msg = Twist()

        # 防抖
        self.last_enable_call_time = rospy.Time.now()
        self.last_arm_call_time = rospy.Time.now()
        self.service_debounce = rospy.Duration(rospy.get_param('~debounce', 0.3))

        # L3/R3 加速逻辑状态
        self.boost_active = False
        self.boost_scale = 2.0  # 加速的倍率
        self.boost_window_start = None
        self.boost_window_duration = rospy.Duration(rospy.get_param('~boost_duration', 1.0))
        self.has_started_moving_in_window = False

        # L1/R1 + 方向键的功能
        self.l1_up = rospy.get_param('~l1_up', '')
        self.l1_down = rospy.get_param('~l1_down', '')
        self.l1_left = rospy.get_param('~l1_left', '')
        self.l1_right = rospy.get_param('~l1_right', '')
        self.r1_up = rospy.get_param('~r1_up', '')
        self.r1_down = rospy.get_param('~r1_down', '')
        self.r1_left = rospy.get_param('~r1_left', '')
        self.r1_right = rospy.get_param('~r1_right', '')

        # ================== 临时功能 ==================
        from std_msgs.msg import String
        self.chat_pub = rospy.Publisher('/user_mood', String, queue_size=1)
        # ================== 临时功能 ==================

    def _enable_service_worker(self, enable):
        if self.enable_srv is None:
            try:
                rospy.wait_for_service('/enable_controller', timeout=1.0)
                self.enable_srv = rospy.ServiceProxy('/enable_controller', SetBool)
                rospy.loginfo("服务 /enable_controller 已重新连接")
            except rospy.ROSException:
                rospy.logwarn("服务 /enable_controller 不可用！")
                return

        try:
            req = SetBoolRequest(data=enable)
            resp = self.enable_srv(req)
            if resp.success:
                rospy.loginfo(f"控制器 {'启用' if enable else '禁用'} 成功: {resp.message}")
            else:
                rospy.logwarn(f"控制器 {'启用' if enable else '禁用'} 失败: {resp.message}")
        except rospy.ServiceException as e:
            rospy.logerr(f"/enable_controller 服务调用失败: {e}")

    def call_enable_service(self, enable):
        now = rospy.Time.now()
        if now - self.last_enable_call_time < self.service_debounce:
            return
        self.last_enable_call_time = now
        thread = threading.Thread(target=self._enable_service_worker, args=(enable,))
        thread.daemon = True
        thread.start()

    def _arm_service_worker(self, filename):
        if self.arm_action_srv is None:
            try:
                rospy.wait_for_service('/Arm/Action', timeout=1.0)
                self.arm_action_srv = rospy.ServiceProxy('/Arm/Action', UpdateFilename)
                rospy.loginfo("服务 /Arm/Action 已重新连接")
            except rospy.ROSException:
                rospy.logwarn("服务 /Arm/Action 不可用！")
                return

        try:
            req = UpdateFilenameRequest(filename=filename)
            resp = self.arm_action_srv(req)
            if resp.success:
                rospy.loginfo(f"机械臂动作 '{filename}' 执行成功")
            else:
                rospy.logwarn(f"机械臂动作 '{filename}' 执行失败")
        except rospy.ServiceException as e:
            rospy.logerr(f"/Arm/Action 服务调用失败: {e}")

    def call_arm_service(self, filename):
        if filename is None:
            return 
        if filename == "":
            return
        now = rospy.Time.now()
        if now - self.last_arm_call_time < self.service_debounce:
            return
        self.last_arm_call_time = now
        thread = threading.Thread(target=self._arm_service_worker, args=(filename,))
        thread.daemon = True
        thread.start()

    def publish_control(self):
        rospy.loginfo("开始发布手柄控制指令...")
        rospy.loginfo("左摇杆 - 前后/左右移动 | 右摇杆 - 偏航")
        rospy.loginfo("组合键: [L1 + A] 启用控制器, [L1 + B] 禁用控制器")
        rospy.loginfo("组合键: [R1 + 方向键] 触发机械臂动作")
        rospy.loginfo("推杆加速: 按下 L3 或 R3 后 1 秒内推杆 → 2 倍速度")

        while not rospy.is_shutdown():
            try:
                linear_y, linear_x, linear_z, angular_z = self.controller.read_axes()

                # === L3/R3 加速逻辑 ===
                # 按下L3或者R3后的1秒以内，如果连续推杆，则速度使用标准速度的2倍；
                # 若开始推杆晚于按下1秒后或虽然开始推杆早于按下1秒后，但后来又停止了推杆，则恢复1倍速度
                l3_pressed = self.controller.get_button(self.controller.BTN_L3)
                r3_pressed = self.controller.get_button(self.controller.BTN_R3)
                now = rospy.Time.now()

                # 按下 L3 或 R3 → 重置窗口
                if l3_pressed or r3_pressed:
                    if self.boost_window_start is None or (now - self.boost_window_start) > self.boost_window_duration:
                        self.boost_window_start = now
                        self.has_started_moving_in_window = False
                        self.boost_active = False

                in_window = (
                    self.boost_window_start is not None and
                    (now - self.boost_window_start) <= self.boost_window_duration
                )

                is_moving = any(abs(v) > 1e-4 for v in [linear_y, linear_x, angular_z])

                if in_window:
                    if not self.has_started_moving_in_window and is_moving:
                        self.has_started_moving_in_window = True
                        self.boost_active = True
                    elif self.has_started_moving_in_window and not is_moving:
                        self.boost_active = False
                else:
                    if self.has_started_moving_in_window and is_moving:
                        self.boost_active = True
                    elif not is_moving:
                        self.has_started_moving_in_window = False
                        self.boost_active = False

                speed_scale = self.boost_scale if self.boost_active else 1.0
                # === 结束加速逻辑 ===

                self.cmd_msg.linear.x = linear_y * self.linear_scale * speed_scale
                self.cmd_msg.linear.y = linear_x * self.linear_scale * speed_scale
                self.cmd_msg.linear.z = linear_z * self.linear_scale * speed_scale
                self.cmd_msg.angular.z = angular_z * self.angular_scale * speed_scale
                self.pub.publish(self.cmd_msg)

                # 组合键：L1 + A/B/X/Y
                if self.controller.is_combo_pressed(self.controller.BTN_R_DOWN, self.controller.BTN_L1):
                    self.call_enable_service(True)  # L1 + A: 使能
                elif self.controller.is_combo_pressed(self.controller.BTN_R_RIGHT, self.controller.BTN_L1):
                    self.call_enable_service(False)  # L1 + B: 去使能
                elif self.controller.is_combo_pressed(self.controller.BTN_R_LEFT, self.controller.BTN_L1):
                    from std_msgs.msg import String
                    self.chat_pub.publish(String(data=u'失落'))   # L1 + X: 发送一个心情
                elif self.controller.is_combo_pressed(self.controller.BTN_R_TOP, self.controller.BTN_L1):
                    print("L1 + Y")  # L1 + Y: 

                # R1 + 方向键
                if self.controller.get_button(self.controller.BTN_R1):
                    hat_x, hat_y = self.controller.get_hat(0)
                    if hat_x == -1:
                        self.call_arm_service(self.r1_left)  # R1 + ←: 挥左手打招呼 
                    elif hat_x == 1:
                        self.call_arm_service(self.r1_right)  # R1 + →: 伸右手握手  
                    elif hat_y == 1:
                        self.call_arm_service(self.r1_up)  # R1 + ↑: 双手拥抱 
                    elif hat_y == -1:
                        self.call_arm_service(self.r1_down)  # R1 + ↓: 双手前平举 

                # L1 + 方向键
                if self.controller.get_button(self.controller.BTN_L1):
                    hat_x, hat_y = self.controller.get_hat(0)
                    if hat_x == -1:
                        self.call_arm_service(self.l1_left)  # L1 + ←
                    elif hat_x == 1:
                        self.call_arm_service(self.l1_right)  # L1 + →
                    elif hat_y == 1:
                        self.call_arm_service(self.l1_up)  # L1 + ↑
                    elif hat_y == -1:
                        self.call_arm_service(self.l1_down)  # L1 + ↓

                self.rate.sleep()

                # L2 / R2 的处理
                # trigger_l2, trigger_r2 = self.controller.read_trigger() (0~1)
                # rospy.loginfo(f"{trigger_l2}, {trigger_r2}")


            except pygame.error as e:
                rospy.logerr(f"手柄连接错误: {e}")
                break
            except Exception as e:
                rospy.logerr(f"发生错误: {e}")
                break

    def shutdown(self):
        pygame.quit()
        rospy.loginfo("手柄控制节点已关闭")


def main():
    try:
        node = JoyControlNode()
        rospy.on_shutdown(node.shutdown)
        node.publish_control()
    except RuntimeError as e:
        rospy.logerr(str(e))
    except Exception as e:
        rospy.logerr(f"初始化失败: {e}")
    finally:
        pygame.quit()


if __name__ == '__main__':
    main()