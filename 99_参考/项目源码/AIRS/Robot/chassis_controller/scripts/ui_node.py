#!/usr/bin/env python
import sys
import yaml
import time
import warnings
import numpy as np
import mujoco as mjc
from transforms3d import euler, quaternions
from collections import deque
from pathlib import Path
from pynput import keyboard
import threading

import rospy
from sensor_msgs.msg import Imu, JointState
from geometry_msgs.msg import Pose2D, Twist
from chassis_controller.msg import semotorCommand
from chassis_controller.srv import SetPidParams, SetPidParamsRequest, SetOtherParams, SetOtherParamsRequest
from std_srvs.srv import SetBool, SetBoolRequest

from PyQt5.QtWidgets import QApplication, QMainWindow, QWidget, QVBoxLayout, QHBoxLayout, QSplitter, QLabel, QGroupBox, QPushButton, QFormLayout, QDoubleSpinBox, QScrollArea, QAction, QStatusBar, QLineEdit
from PyQt5.QtCore import Qt, QTimer, pyqtSignal, QObject, QThread, QDateTime
from PyQt5.QtGui import QPainter, QSurfaceFormat, QColor, QPen
from PyQt5.QtOpenGL import QGLWidget
from PyQt5.QtChart import QChart, QChartView, QLineSeries, QValueAxis, QDateTimeAxis

# --- 0. Setting ---
warnings.filterwarnings("ignore", category=DeprecationWarning)

format = QSurfaceFormat()
format.setDepthBufferSize(24)
format.setStencilBufferSize(8)
format.setSamples(4)
format.setSwapInterval(1)
format.setSwapBehavior(format.DoubleBuffer)
format.setVersion(2, 0)
format.setRenderableType(format.OpenGL)
format.setProfile(QSurfaceFormat.CompatibilityProfile)
QSurfaceFormat.setDefaultFormat(format)

# --- 1. ROS Data Reception and Processing ---
class HistoryBuffer:
    def __init__(self, maxlen=2000): # Increased buffer size for smoother plots
        self.buffer = deque(maxlen=maxlen)
    
    def push(self, value):
        self.buffer.append(value)
    
    def get_data(self):
        return list(self.buffer)


class RobotStateReceiver(QObject):
    imu_updated = pyqtSignal(object)
    joint_state_updated = pyqtSignal(object)
    controller_vel_updated = pyqtSignal(object)
    controller_pos_updated = pyqtSignal(object)

    def __init__(self):
        super().__init__()
        self._is_destroyed = False
        self.last_imu_data = None
        self.raw_imu_data = None
        self.last_joint_state_data = None
        self.last_joint_command_data = None
        self.last_controller_vel_data = None
        self.last_controller_pos_data = None
        self._tmp_yaw = 0.0
        self.yaw_bias = 0.0
        
        rospy.Subscriber("/imu/data", Imu, self._imu_callback)
        rospy.Subscriber("/chassis_state_topic", JointState, self._joint_state_callback)
        rospy.Subscriber("/chassis_cmd_topic", semotorCommand, self._joint_command_callback)
        rospy.Subscriber("/controller_vel", Pose2D, self._controller_vel_callback)
        rospy.Subscriber("/controller_pos", Pose2D, self._controller_pos_callback)

    def _imu_callback(self, msg: Imu):
        if self._is_destroyed:
            return

        self.last_imu_data = {
            'timer': msg.header.stamp.secs * 1000 + msg.header.stamp.nsecs // 1000000,
            'orientation': (msg.orientation.w, msg.orientation.x, msg.orientation.y, msg.orientation.z),
            'angular_velocity': (msg.angular_velocity.x, msg.angular_velocity.y, msg.angular_velocity.z),
            'linear_acceleration': (msg.linear_acceleration.x, msg.linear_acceleration.y, msg.linear_acceleration.z)
        }
        self.imu_updated.emit(self.last_imu_data)

    def _joint_state_callback(self, msg: JointState):
        if self._is_destroyed:
            return
        
        self.last_joint_state_data = {
            'timer': msg.header.stamp.secs * 1000 + msg.header.stamp.nsecs // 1000000,
            'position': msg.position,
            'velocity': msg.velocity,
            'effort': msg.effort
        }
        self.joint_state_updated.emit(self.last_joint_state_data)
    
    def _joint_command_callback(self, msg: semotorCommand):
        if self._is_destroyed:
            return
        
        self.last_joint_command_data = {
            'timer': int(time.time() * 1000),
            'position': msg.p_des,
            'velocity': msg.v_des,
            'effort': msg.t_ff
        }

    def _controller_vel_callback(self, msg: Pose2D):
        if self._is_destroyed:
            return
        
        self.last_controller_vel_data = {
            'timer': int(time.time() * 1000),
            'velocity': [msg.x, msg.y],
        }
        self.controller_vel_updated.emit(self.last_controller_vel_data)

    def _controller_pos_callback(self, msg: Pose2D):
        if self._is_destroyed:
            return
        
        self.last_controller_pos_data = {
            'timer': int(time.time() * 1000),
            'position': [msg.x, msg.y],
        }
        self.controller_pos_updated.emit(self.last_controller_pos_data)

    def reset_yaw_bias(self):
        self.yaw_bias = self._tmp_yaw

    def deleteLater(self):
        self._is_destroyed = True
        super().deleteLater()

# --- 2. Mujoco Viewer ---
class MujocoSimulationThread(QThread):
    def __init__(self, model, data, parent=None):
        super().__init__(parent)
        self.model = model
        self.data = data
        self.running = True

    def run(self):
        while self.running:
            mjc.mj_forward(self.model, self.data)
            time.sleep(0.05)

    def stop(self):
        self.running = False
        self.wait()


class MujocoViewport(QGLWidget):
    def __init__(self, model, data, cam, opt, scn):
        super().__init__()
        self.model = model
        self.data = data
        self.cam = cam
        self.opt = opt
        self.scn = scn

        self.width = 0
        self.height = 0
        self.__last_pos = None

        self.runtime = deque(maxlen=1000)
        self.render_timer = QTimer()
        self.render_timer.setInterval(int(1/60*1000))
        self.render_timer.timeout.connect(self.update)
        self.render_timer.start()

        # Default view        
        self.cam.azimuth = 90
        self.cam.elevation = -20
        self.cam.lookat[2] = 0.5
        self.cam.distance = 2.5

    def mousePressEvent(self, event):
        self.__last_pos = event.pos()

    def mouseMoveEvent(self, event):
        if event.buttons() & 2: # Qt.RightButton
            action = mjc.mjtMouse.mjMOUSE_MOVE_V
        elif event.buttons() & 1: # Qt.LeftButton
            action = mjc.mjtMouse.mjMOUSE_ROTATE_V
        elif event.buttons() & 4: # Qt.MiddleButton
            action = mjc.mjtMouse.mjMOUSE_ZOOM
        else:
            return
        pos = event.pos()
        dx = pos.x() - self.__last_pos.x()
        dy = pos.y() - self.__last_pos.y()
        mjc.mjv_moveCamera(self.model, action, dx / self.height, dy / self.height, self.scn, self.cam)
        self.__last_pos = pos

    def wheelEvent(self, event):
        mjc.mjv_moveCamera(self.model, mjc.mjtMouse.mjMOUSE_ZOOM, 0, -0.0005 * event.angleDelta().y(), self.scn, self.cam)

    def initializeGL(self):
        self.con = mjc.MjrContext(self.model, mjc.mjtFontScale.mjFONTSCALE_100)

    def resizeGL(self, w, h):
        self.width = w
        self.height = h

    def paintGL(self):
        mjc.mjv_updateScene(self.model, self.data, self.opt, None, self.cam, mjc.mjtCatBit.mjCAT_ALL, self.scn)
        viewport = mjc.MjrRect(0, 0, self.width, self.height)
        mjc.mjr_render(viewport, self.scn, self.con)


class MujocoSimulationWidget(QWidget):
    """区域1: 仿真渲染区域"""
    def __init__(self, xml_path):
        super().__init__()
        self.xml_path = xml_path
        self.model = None
        self.data = None
        self.viewport = None
        self.sim_thread = None
        self.init_mujoco()
        self.init_ui()

    def init_mujoco(self):
        self.model = mjc.MjModel.from_xml_path(self.xml_path)
        self.data = mjc.MjData(self.model)
        
        self.cam = mjc.MjvCamera()
        self.cam.type = mjc.mjtCamera.mjCAMERA_FREE
        self.cam.fixedcamid = -1
        for i in range(3):
            self.cam.lookat[i] = np.median(self.data.geom_xpos[:, i])
        self.cam.distance = self.model.stat.extent
        self.cam.elevation = -45

        self.opt = mjc.MjvOption()
        self.opt.frame = mjc.mjtFrame.mjFRAME_WORLD

        self.scn = mjc.MjvScene(self.model, maxgeom=10000)
        self.scn.flags[mjc.mjtRndFlag.mjRND_SHADOW] = False
        self.scn.flags[mjc.mjtRndFlag.mjRND_REFLECTION] = False

        wheel_names = ["wheel_joint_1", "wheel_joint_2", "wheel_joint_3"]
        base_free_joint_name = "base_free_joint"
        ball_free_joint_name = "ball_free_joint"
        self.base_joint_id = mjc.mj_name2id(self.model, mjc.mjtObj.mjOBJ_JOINT, base_free_joint_name)
        self.ball_joint_id = mjc.mj_name2id(self.model, mjc.mjtObj.mjOBJ_JOINT, ball_free_joint_name)
        self.joint_ids = [mjc.mj_name2id(self.model, mjc.mjtObj.mjOBJ_JOINT, name) for name in wheel_names]

        self.sim_thread = MujocoSimulationThread(self.model, self.data)
        self.sim_thread.start()

    def init_ui(self):
        layout = QVBoxLayout()

        # 标题
        title_label = QLabel("数字孪生仿真")
        title_label.setAlignment(Qt.AlignmentFlag.AlignCenter)
        title_label.setStyleSheet("font-weight: bold; font-size: 14px;")
        layout.addWidget(title_label)
        
        if self.model:
            self.viewport = MujocoViewport(self.model, self.data, self.cam, self.opt, self.scn)
            layout.addWidget(self.viewport, 1)

        else:
            label = QLabel("初始化 MuJoCo 失败，请检查相关 XML 文件")
            label.setAlignment(Qt.AlignmentFlag.AlignCenter)
            label.setStyleSheet("background-color: lightcoral; border: 1px solid gray;")
            layout.addWidget(label, 1)
        
        self.setLayout(layout)

    def update_from_robot_state(self, imu_data=None, joint_state_data=None, pos_data=None):
        if self.data:
            if self.base_joint_id != -1:
                if imu_data is not None:
                    # Base orientation from IMU
                    qpos_start_idx = self.model.jnt_qposadr[self.base_joint_id]
                    ros_q = imu_data['orientation']
                    self.data.qpos[qpos_start_idx+3: qpos_start_idx+7] = ros_q
                    

                if pos_data is not None:
                    ros_p = pos_data['position']
                    # Base position from Evaluation
                    qpos_start_idx = self.model.jnt_qposadr[self.base_joint_id]
                    self.data.qpos[qpos_start_idx: qpos_start_idx+2] = ros_p

                    # Ball position from Evaluation
                    qpos_start_idx = self.model.jnt_qposadr[self.ball_joint_id]
                    self.data.qpos[qpos_start_idx: qpos_start_idx+2] = ros_p

                    # Ball orientation from IMU
                    dist = np.linalg.norm(ros_p)/0.11
                    if dist > 1e-3:
                        ros_q = quaternions.axangle2quat([-ros_p[1], ros_p[0], 0.0], dist)
                        self.data.qpos[qpos_start_idx+3: qpos_start_idx+7] = ros_q

            if joint_state_data is not None:
                # Wheel position from joint state feedback
                for idx, joint_id in enumerate(self.joint_ids):
                    if joint_id != -1:
                        qpos_idx = self.model.jnt_qposadr[joint_id]
                        self.data.qpos[qpos_idx] = joint_state_data['position'][idx]


    def closeEvent(self, event):
        if self.sim_thread:
            self.sim_thread.stop()
        event.accept()


# --- 3. Chart Plotter ---
class PlottingWidget(QWidget):
    """区域2: 实时绘图区域"""
    def __init__(self, chart_config_path: str):
        super().__init__()

        with open(chart_config_path, 'r') as f:
            self.chart_config = yaml.load(f, Loader=yaml.FullLoader)

        self.init_ui()
        # 初始化历史数据缓冲区，用于存储原始数据
        self.pos_history = HistoryBuffer()
        self.vel_history = HistoryBuffer()
        self.pose_history = HistoryBuffer()
        self.ang_vel_history = HistoryBuffer()
        self.lin_acc_history = HistoryBuffer()
        self.joint_vel_history = HistoryBuffer()

        # --- Initialize Charts ---
        self.charts = {}
        for cf in self.chart_config:
            cf["parent_layout"] = self.plot_layouts[cf["chart_name"]]
            self._add_chart(**cf)

        # --- Initialize Update Timer ---
        self.plot_update_timer = QTimer(self)
        self.plot_update_timer.timeout.connect(self._update_all_charts)
        self.plot_update_timer.start(100) # 1000ms interval = 1Hz

        # Use a fixed window size for the X-axis
        self.window_width_ms = rospy.get_param("~window_width") * 1000  # ms

    def _add_chart(self, chart_name, data_source_name, series_names, parent_layout, unit, max_abs):
        """Helper to create and add a single chart to the UI"""
        # 1. Create QChartView (This handles the chart internally)
        chart_view = QChartView()
        chart_view.setRenderHint(QPainter.Antialiasing) # Optional anti-aliasing
        chart_view.setContentsMargins(0, 0, 0, 0)  # 减少视图边距
        chart_view.setMinimumHeight(256)  # 设置最小高度

        # 2. Create QChart
        chart = QChart()
        # chart.setTitle(chart_name)
        # chart.setAnimationOptions(QChart.SeriesAnimations) # Optional animation
        chart.setAnimationOptions(QChart.NoAnimation)  # No animation
        chart.legend().setVisible(True)
        chart.legend().setAlignment(Qt.AlignRight)
        chart.setContentsMargins(0, 0, 0, 0)  # 减少图表边距

        # 3. Create QLineSeries instances and add to chart
        series_list = []
        default_colors = [
            QColor("#CC5511"),  # 橙红
            QColor("#009988"),   # 青绿
            QColor("#0077BB"),  # 蓝
            QColor("#EE7733"),  # 亮橙红
            QColor("#00CCAA"),  # 亮青绿
            QColor("#44AADD")  # 亮蓝
        ]
        for i, name in enumerate(series_names):
            series = QLineSeries()
            series.setUseOpenGL(True)  # 启用硬件加速
            series.setName(name)

            # 设置颜色
            pen = QPen()
            pen.setColor(default_colors[i % len(default_colors)])  # 循环使用颜色
            series.setPen(pen)

            chart.addSeries(series) # Add series to chart
            series_list.append(series)

        # 4. Create Axes
        # Use QDateTimeAxis for X-axis to handle time and scrolling
        axis_x = QDateTimeAxis()
        axis_x.setFormat("mm:ss") # Display only minutes:seconds
        # axis_x.setTitleText("Time")
        axis_x.setTickCount(11)
        # axis_x.setGridLineColor(Qt.gray) # Optional

        # Use QValueAxis for Y-axis
        axis_y = QValueAxis()
        axis_y.setTitleText(unit)
        axis_y.setRange(-max_abs, max_abs) # Example range
        axis_y.setTickCount(7)

        # 5. Add Axes to Chart
        chart.addAxis(axis_x, Qt.AlignBottom)
        chart.addAxis(axis_y, Qt.AlignLeft)

        # 6. Attach Series to Axes
        for series in series_list:
            series.attachAxis(axis_x)
            series.attachAxis(axis_y)

        # 7. Set the chart to the chart_view
        chart_view.setChart(chart)

        # 8. Add chart_view to the parent layout in the UI
        parent_layout.addWidget(chart_view) # This is the crucial line!

        # 9. Store references in self.charts
        # We store the chart_view, not the chart directly, as chart_view handles the display
        self.charts[chart_name] = {
            "chart_view": chart_view, # Store the view
            "chart": chart,           # Store the chart object for potential direct manipulation
            "data_source": data_source_name,
            "series_list": series_list,
            "axis_x": axis_x,
            "axis_y": axis_y,
            "data_buffer": getattr(self, data_source_name, None) # Store reference to buffer for updating
        }

    def init_ui(self):
        layout = QVBoxLayout()
        
        # 标题
        title_label = QLabel("实时状态")
        title_label.setAlignment(Qt.AlignmentFlag.AlignCenter)
        title_label.setStyleSheet("font-weight: bold; font-size: 14px;")
        layout.addWidget(title_label)

        # Create scroll area to contain all plot groups
        self.scroll_area = QScrollArea()
        self.scroll_area.setWidgetResizable(True)
        self.scroll_area.setHorizontalScrollBarPolicy(Qt.ScrollBarAsNeeded)  # 允许水平滚动
        self.scroll_area.setVerticalScrollBarPolicy(Qt.ScrollBarAsNeeded)   # 允许垂直滚动
        
        # Create a central widget for the scroll area
        scroll_content = QWidget()
        scroll_layout = QVBoxLayout(scroll_content)
        scroll_layout.setSpacing(2)  # 设置布局间距
        scroll_layout.setContentsMargins(2, 2, 2, 2)  # 设置布局边距
        
        # Create plot layouts (for the 5 groups)
        self.plot_widgets = {}
        self.plot_layouts = {} # Store the actual QVBoxLayout for each plot group
        self.info_fields = {}
        
        for config in self.chart_config:
            name = config['chart_name']
            plot_group = QGroupBox(name)

            # Main vertical layout for the group: chart + info row
            group_main_layout = QVBoxLayout()
            # group_main_layout.setContentsMargins(4, 4, 4, 4)
            # group_main_layout.setSpacing(4)
            
            # --- Info row: three labeled read-only text fields ---
            info_layout = QHBoxLayout()
            # info_layout.setSpacing(8)
            
            fields = []
            for lbl in config['series_names']:
                label_widget = QLabel(lbl)
                # label_widget.setSizePolicy(QSizePolicy.Fixed, QSizePolicy.Preferred)
                field = QLineEdit()
                field.setReadOnly(True)
                # field.setFixedWidth(80)  # Optional: fix width for compactness
                # field.setStyleSheet("QLineEdit { background-color: #f0f0f0; }")  # Visual cue for readonly
                
                info_layout.addWidget(label_widget)
                info_layout.addWidget(field)
                fields.append(field)
            
            self.info_fields[name] = fields  # Save for later update

            # --- Plot layout (for chart) ---
            plot_layout = QVBoxLayout() # This layout will hold the QChartView
            plot_layout.setSpacing(0)  # 设置布局内组件间距为0
            plot_layout.setContentsMargins(2, 2, 2, 2)  # 设置布局边距
            self.plot_layouts[name] = plot_layout # Store it to add chart_view later

            # Add info row and plot layout to group
            group_main_layout.addLayout(info_layout)
            group_main_layout.addLayout(plot_layout)

            plot_group.setLayout(group_main_layout)
            # plot_group.setLayout(plot_layout)
            self.plot_widgets[name] = plot_group
            
            # Add each plot group to the scroll layout
            scroll_layout.addWidget(plot_group)

        # Set the scroll content widget
        scroll_content.setLayout(scroll_layout)
        self.scroll_area.setWidget(scroll_content)
        
        # Add scroll area to main layout
        layout.addWidget(self.scroll_area)
        self.setLayout(layout)

    def update_plots(self, imu_data=None, joint_state_data=None, joint_command_data=None, vel_data=None, pos_data=None):
        # Update HistoryBuffer objects with the correct format 
        if joint_state_data is not None:
            if joint_command_data is not None:
                self.joint_vel_history.push((joint_state_data['timer'], joint_state_data['velocity'] + joint_command_data['velocity']))
            
            else:
                self.joint_vel_history.push((joint_state_data['timer'], joint_state_data['velocity'] + (0.0, 0.0, 0.0)))
        
        if imu_data is not None:
            imu_time = imu_data['timer']
            euler_angle = euler.quat2euler(imu_data['orientation'])
            self.pose_history.push((imu_time, euler_angle))
            self.ang_vel_history.push((imu_time, imu_data['angular_velocity']))
            self.lin_acc_history.push((imu_time, imu_data['linear_acceleration']))

        if vel_data is not None:
            self.vel_history.push((vel_data['timer'], vel_data['velocity']))

        if pos_data is not None:
            self.pos_history.push((pos_data['timer'], pos_data['position']))

    def update_text_series(self, chart_name: str, series_name: str, value: float):
        """
        Update a specific series field in a plot group.

        Args:
            chart_name (str): Name of the plot group, e.g., "3D Pose"
            series_name (str): Series identifier, e.g., "X", "Y", or "Z"
            value (float): Value to display (will be converted to string)
        """
        if chart_name in self.info_fields.keys():
            if series_name in self.info_fields[chart_name].keys():
                self.info_fields[chart_name][series_name].setText(str(round(value, 3)))

    def _update_all_charts(self):
        current_time = QDateTime.currentMSecsSinceEpoch()
        window_start = current_time - self.window_width_ms

        for chart_name, chart_obj in self.charts.items():
            data_buffer = chart_obj["data_buffer"]
            series_list = chart_obj["series_list"]
            axis_x = chart_obj["axis_x"]

            if not data_buffer or not series_list:
                continue

            all_data = data_buffer.get_data()  # [(t, values), ...]，假设按 t 递增排序
            if not all_data:
                continue

            # === 1. 获取上次绘制的最大时间戳 ===
            last_drawn_time = chart_obj.get("last_drawn_time", -1)

            # === 2. 找出窗口内且未绘制的新点 ===
            new_points = []
            for point in all_data:
                t = point[0]
                if t <= last_drawn_time:
                    continue  # 已绘制过
                if t < window_start:
                    continue  # 在窗口左侧，不绘制（但理论上不会出现，因buffer应已裁剪）
                new_points.append(point)

            if not new_points:
                # 没有新点，但仍需检查是否要滚动X轴或移除旧点
                pass
            else:
                # === 3. 增量添加新点 ===
                for point in new_points:
                    t, values = point[0], point[1]
                    if not isinstance(values, (list, tuple)):
                        values = [values]
                    for i, value in enumerate(values):
                        if i < len(series_list):
                            series_list[i].append(t, value)
                            self.info_fields[chart_name][i].setText(str(round(value, 3)))

                # 更新 last_drawn_time
                chart_obj["last_drawn_time"] = new_points[-1][0]

            # === 4. 移除窗口外的旧点（防止 series 过长）===
            for series in series_list:
                while series.count() > 0:
                    first_point = series.at(0)
                    if first_point.x() < window_start:
                        series.remove(0)
                    else:
                        break

            # === 5. 更新X轴（可加判断避免冗余）===
            min_time = QDateTime.fromMSecsSinceEpoch(window_start)
            max_time = QDateTime.fromMSecsSinceEpoch(current_time)
            axis_x.setMin(min_time)
            axis_x.setMax(max_time)
    

# --- 4. Controller Gain Setting ---
class PIDControlWidget(QWidget):
    statusMessageRequested = pyqtSignal(str, int)  # 消息内容 + 超时时间（毫秒）

    def __init__(self):
        super().__init__()

        self.controller_names = [
            "XLoop", 
            "YLoop", 
            "RollLoop", 
            "PitchLoop", 
            "YawLoop", 
            "WheelVelocityLoop"
        ]

        self.init_ui()
        
        # ROS 服务
        self.service_clients = {}
        for name in self.controller_names:
            service_name = f"/{name}/set_parameters"
            self.service_clients[name] = rospy.ServiceProxy(service_name, SetPidParams)
        self.service_client_other = rospy.ServiceProxy('/other/set_parameters', SetOtherParams)

    def init_ui(self):
        main_layout = QVBoxLayout()
        title_label = QLabel("PID 控制器调参")
        title_label.setAlignment(Qt.AlignmentFlag.AlignCenter)
        title_label.setStyleSheet("font-weight: bold; font-size: 14px;")
        main_layout.addWidget(title_label)

        controls_layout = QHBoxLayout()

        # PID 控制器组
        self.pid_inputs = {}
        for i, controller_name in enumerate(self.controller_names):
            controller_group = QGroupBox(controller_name)
            controller_layout = QVBoxLayout()

            form_layout = QFormLayout()

            p_spinbox = QDoubleSpinBox()
            i_spinbox = QDoubleSpinBox()
            d_spinbox = QDoubleSpinBox()
            i_clamp_spinbox = QDoubleSpinBox()
            o_clamp_spinbox = QDoubleSpinBox()

            for spinbox in [p_spinbox, i_spinbox, i_clamp_spinbox, o_clamp_spinbox]:
                spinbox.setRange(-10000.0, 10000.0)
                spinbox.setSingleStep(0.1)
                spinbox.setValue(0.0)
            d_spinbox.setRange(-10000.0, 10000.0)
            d_spinbox.setSingleStep(0.01)
            d_spinbox.setValue(0.0)

            form_layout.addRow("Kp", p_spinbox)
            form_layout.addRow("Ki", i_spinbox)
            form_layout.addRow("Kd", d_spinbox)
            form_layout.addRow("积分限", i_clamp_spinbox)
            form_layout.addRow("输出限", o_clamp_spinbox)

            submit_button = QPushButton("提交")
            submit_button.clicked.connect(lambda checked, idx=i: self.on_submit_clicked(idx))

            controller_layout.addLayout(form_layout)
            controller_layout.addWidget(submit_button)
            
            controller_group.setLayout(controller_layout)
            controls_layout.addWidget(controller_group)

            self.pid_inputs[controller_name] = {
                'Kp': p_spinbox, 
                'Ki': i_spinbox, 
                'Kd': d_spinbox, 
                'i_clamp': i_clamp_spinbox, 
                'o_clamp': o_clamp_spinbox, 
                'submit_button': submit_button
            }

        # 其他控制器
        controller_group = QGroupBox("其他控制器")
        controller_layout = QVBoxLayout()

        form_layout = QFormLayout()

        t2v_spinbox = QDoubleSpinBox()
        tff_g_spinbox = QDoubleSpinBox()
        tff_a_spinbox = QDoubleSpinBox()

        for spinbox in [t2v_spinbox, tff_g_spinbox, tff_a_spinbox]:
            spinbox.setRange(-10000.0, 10000.0)
            spinbox.setValue(0.0)
            
        t2v_spinbox.setSingleStep(0.1)
        tff_g_spinbox.setSingleStep(0.01)
        tff_a_spinbox.setSingleStep(0.01)

        form_layout.addRow("t2v", t2v_spinbox)
        form_layout.addRow("tff_g", tff_g_spinbox)
        form_layout.addRow("tff_a", tff_a_spinbox)

        submit_button = QPushButton("提交")
        submit_button.clicked.connect(lambda checked, idx=len(self.controller_names): self.on_submit_clicked(idx))

        controller_layout.addLayout(form_layout)
        controller_layout.addWidget(submit_button)
        
        controller_group.setLayout(controller_layout)
        controls_layout.addWidget(controller_group)

        self.other_inputs = {
            't2v': t2v_spinbox, 
            'tff_g': tff_g_spinbox, 
            'tff_a': tff_a_spinbox, 
        }
        self.controller_names.append("Others")

        main_layout.addLayout(controls_layout)
        self.setLayout(main_layout)


    def on_submit_clicked(self, controller_index):
        controller_name = self.controller_names[controller_index]
        if controller_name == 'Others':
            
            t2v = self.other_inputs['t2v'].value()
            tff_g = self.other_inputs['tff_g'].value()
            tff_a = self.other_inputs['tff_a'].value()

            self.statusMessageRequested.emit(f"尝试设置其他参数: t2v={t2v}, tff_g={tff_g}, tff_a={tff_a}", 0)

            try:
                req = SetOtherParamsRequest()
                req.t2v = t2v
                req.tff_g = tff_g
                req.tff_a = tff_a

                res = self.service_client_other(req)

                if res.success:
                    self.statusMessageRequested.emit(f"参数: t2v={t2v}, tff_g={tff_g}, tff_a={tff_a}设置成功！", 0)

                else:
                    self.statusMessageRequested.emit(f"ROS Service: 设置其他参数响应返回失败: {res.message}", 0)

            except rospy.ServiceException as e:
                self.statusMessageRequested.emit(f"ROS Service: 设置其他参数调用失败: {e}", 0)

        else:
            Kp = self.pid_inputs[controller_name]['Kp'].value()
            Ki = self.pid_inputs[controller_name]['Ki'].value()
            Kd = self.pid_inputs[controller_name]['Kd'].value()
            i_clamp = self.pid_inputs[controller_name]['i_clamp'].value()
            o_clamp = self.pid_inputs[controller_name]['o_clamp'].value()

            self.statusMessageRequested.emit(f"尝试设置 PID 参数：'{controller_name}': Kp={Kp}, Ki={Ki}, Kd={Kd}, i_clamp={i_clamp}, o_clamp={o_clamp}", 0)

            client = self.service_clients.get(controller_name)
            if client is None:
                self.statusMessageRequested.emit(f"错误: ROS Service: '{controller_name}' 未找到!", 0)
                return

            try:
                req = SetPidParamsRequest()
                req.p = Kp
                req.i = Ki
                req.d = Kd
                req.i_clamp = i_clamp
                req.o_clamp = o_clamp

                res = client(req)

                if res.success:
                    self.statusMessageRequested.emit(f"PID 参数: '{controller_name}' Kp={Kp}, Ki={Ki}, Kd={Kd}, i_clamp={i_clamp}, o_clamp={o_clamp} 设置成功！", 0)

                else:
                    self.statusMessageRequested.emit(f"ROS Service: '{controller_name}' 响应返回失败: {res.message}", 0)

            except rospy.ServiceException as e:
                self.statusMessageRequested.emit(f"ROS Service: '{controller_name}' 调用失败: {e}", 0)




# --- 5. Keyboard Controller ---
class KeyboardController(QObject):
    """
    WASD 平动，QE 转动，ESC 退出。
    """
    velocity_updated = pyqtSignal(float, float, float)  # x, y, theta

    def __init__(self, parent=None, translation_speed=0.05, rotation_speed=0.1):
        super().__init__(parent)
        self.KEY_MAPPING_TRANSLATION = {
            'a': np.array([0.0, 1.0]),   # 左
            'd': np.array([0.0, -1.0]),  # 右
            's': np.array([-1.0, 0.0]),  # 下
            'w': np.array([1.0, 0.0]),   # 上
        }

        self.KEY_MAPPING_ROTATION = {
            'q': 1.0,  # 逆
            'e': -1.0,  # 顺
        }

        # 变量
        self.xy_sum = np.zeros(2)
        self.theta_sum = 0.0

        # 发布频率 (Hz)
        self.rate = rospy.get_param('~rate')
        
        # 缩放因子参数
        self.translation_speed = rospy.get_param('~linear_scale')
        self.rotation_speed = rospy.get_param('~angular_scale')

        # 线程锁，保护共享变量
        self.key_lock = threading.Lock()
        self.current_translation_keys = set()
        self.current_rotation_keys = set()

        # Qt 定时器用于定期检查按键状态
        self.timer = QTimer(self)
        self.timer.timeout.connect(self._check_and_emit)
        self.timer.start(1000 // self.rate)  # 检查周期

        # 退出标志
        self.exit_flag = False
        self.listener = None

        # 启动 pynput 监听器
        self.listener = keyboard.Listener(on_press=self.on_press, on_release=self.on_release)
        self.listener.start()

        # 发布 ROS 话题 和 UI信号
        self.cmd_vel_pub = rospy.Publisher('/cmd_vel', Twist, queue_size=1)

    def on_press(self, key):
        """当按键被按下时调用"""
        try:
            # 检查平动键
            if key.char in self.KEY_MAPPING_TRANSLATION:
                with self.key_lock:
                    self.current_translation_keys.add(key.char)
            # 检查转动键
            elif key.char in self.KEY_MAPPING_ROTATION:
                with self.key_lock:
                    self.current_rotation_keys.add(key.char)
        except AttributeError:
            pass # 忽略特殊键

        # 检查是否按下 ESC 键以退出
        if key == keyboard.Key.esc:
            self.exit_flag = True
            self.exit_signal.emit()
            return False  # 停止 pynput 监听

    def on_release(self, key):
        """当按键被释放时调用"""
        try:
            if key.char in self.KEY_MAPPING_TRANSLATION:
                with self.key_lock:
                    self.current_translation_keys.discard(key.char)
            elif key.char in self.KEY_MAPPING_ROTATION:
                with self.key_lock:
                    self.current_rotation_keys.discard(key.char)
        except AttributeError:
            pass # 忽略特殊键

    def _check_and_emit(self):
        """由 QTimer 调用，检查按键状态并发射信号"""
        if self.exit_flag:
            self._cleanup()
            return

        with self.key_lock:
            active_translation_keys = self.current_translation_keys.copy()
            active_rotation_keys = self.current_rotation_keys.copy()

        # --- 计算平动 ---
        self.xy_sum *= 0.0
        for key in active_translation_keys:
            inc = self.KEY_MAPPING_TRANSLATION[key]
            self.xy_sum += inc

        if np.sum(np.abs(self.xy_sum)) > 1.5:
            # 计算单位向量
            self.xy_sum = self.xy_sum / np.linalg.norm(self.xy_sum)
        self.xy_sum *= self.translation_speed

        # --- 计算转动 ---
        self.theta_sum = 0.0
        for key in active_rotation_keys:
            inc_theta = self.KEY_MAPPING_ROTATION[key]
            self.theta_sum += inc_theta * self.rotation_speed

        # 发布命令
        cmd_vel_msg = Twist()
        cmd_vel_msg.linear.x = self.xy_sum[0]
        cmd_vel_msg.linear.y = self.xy_sum[1]
        cmd_vel_msg.angular.z = self.theta_sum
        self.cmd_vel_pub.publish(cmd_vel_msg)

        # 发布UI信号
        self.velocity_updated.emit(float(self.xy_sum[0]), float(self.xy_sum[1]), float(self.theta_sum))

    def _cleanup(self):
        """清理资源"""
        if self.timer.isActive():
            self.timer.stop()
        if self.listener and self.listener.running:
            self.listener.stop()
            self.listener.join()


class KeyboardControlWidget(QWidget):
    def __init__(self, controller: KeyboardController, parent=None):
        super().__init__(parent)
        self.controller = controller

        # 标题
        title_label = QLabel("速度控制")
        title_label.setAlignment(Qt.AlignmentFlag.AlignCenter)
        title_label.setStyleSheet("font-weight: bold; font-size: 14px;")

        # 用法
        method_label = QLabel("使用说明：WASD 控制平动，QE 控制旋转")
        method_label.setAlignment(Qt.AlignmentFlag.AlignCenter)
        method_label.setStyleSheet("font-size: 12px;")

        # 目标速度显示
        self.x_edit = QLineEdit("0.000")
        self.y_edit = QLineEdit("0.000")
        self.theta_edit = QLineEdit("0.000")

        for edit in (self.x_edit, self.y_edit, self.theta_edit):
            edit.setReadOnly(True)               # 禁止编辑
            edit.setAlignment(Qt.AlignmentFlag.AlignLeft)     # 右对齐更美观

        layout = QFormLayout()
        layout.addRow(title_label)
        layout.addRow(method_label)
        layout.addRow("目标速度 X:", self.x_edit)
        layout.addRow("目标速度 Y:", self.y_edit)
        layout.addRow("目标角速度 θ:", self.theta_edit)
        self.setLayout(layout)

        # 连接信号
        self.controller.velocity_updated.connect(self._update_display)

    def _update_display(self, x, y, theta):
        self.x_edit.setText(f"{x:.4f}")
        self.y_edit.setText(f"{y:.4f}")
        self.theta_edit.setText(f"{theta:.4f}")
        

# --- N. Main Window ---
class MainWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self.ws_dir = Path(__file__).parent.parent.parent.resolve()

        self.robot_path = Path(rospy.get_param('~mjcf_path'))
        if not self.robot_path.exists():
            rospy.logerr(f"Robot model not found at {self.robot_path}")
            raise FileNotFoundError(f"Robot model not found at {self.robot_path}")

        self.save_dir = self.ws_dir / 'chassis_controller/saves'
        self.save_state_dir = self.save_dir / 'state'
        self.save_pid_dir = self.save_dir / 'pid'
        self.load_pid_params_path = self.ws_dir / 'chassis_controller/config/pid_params.yaml'
        self.plot_chart_path = self.ws_dir / 'chassis_controller/config/plot_chart.yaml'
        Path.mkdir(self.save_state_dir, parents=True, exist_ok=True)
        Path.mkdir(self.save_pid_dir, parents=True, exist_ok=True)

        self.data_imu_log_file = None
        self.data_joint_state_log_file = None
        self.is_recording = False
        self.controller_enabled = True

        self.init_ui()
        self.init_ros()

    def init_ui(self):
        self.setWindowTitle("Robot State Monitor & Control")
        self.setGeometry(100, 100, 1920, 1080)

        # --- ToolBar Setup ---
        self.toolbar = self.addToolBar("Main Toolbar")
        self.toolbar.setMovable(False)

        # --- StatusBar Setup ---
        self.setStatusBar(QStatusBar())

        # --- Central Widget Setup ---
        central_widget = QWidget()
        self.setCentralWidget(central_widget)

        # 创建主布局
        main_layout = QVBoxLayout(central_widget)

        # ------ 区域划分 ------
        # top_bottom_splitter = QSplitter()
        # top_bottom_splitter.setOrientation(Qt.Vertical)
        # top_bottom_splitter = QHBoxLayout()

        # --- 顶部区域 (仿真和绘图) ---
        top_row = QWidget()
        top_layout = QHBoxLayout()
        # mujoco 仿真
        self.mujoco_widget = MujocoSimulationWidget(str(self.robot_path))
        top_layout.addWidget(self.mujoco_widget, 1)
        # 实时绘图
        self.plotting_widget = PlottingWidget(self.plot_chart_path)
        top_layout.addWidget(self.plotting_widget, 1)

        top_row.setLayout(top_layout)

        # --- 底部区域 (PID 和键盘控制) ---
        bottom_row = QWidget()
        bottom_layout = QHBoxLayout()
        # PID 调参
        self.pid_widget = PIDControlWidget()
        self.pid_widget.statusMessageRequested.connect(self.showStatusMessage)
        bottom_layout.addWidget(self.pid_widget, 7)
        # 键盘控制
        self.keyboard_controller = KeyboardController(parent=self)
        self.keyboard_widget = KeyboardControlWidget(self.keyboard_controller)
        bottom_layout.addWidget(self.keyboard_widget, 1)

        bottom_row.setLayout(bottom_layout)

        # 添加到主布局
        main_layout.addWidget(top_row, 1)
        main_layout.addWidget(bottom_row)

        # Create toobar actions (actions are corrsponding to some widget, so initialized after them)
        # The record action will be toggled between start/stop
        self.record_action = QAction("开始录制", self)
        self.record_action.triggered.connect(self.toggle_recording)
        self.toolbar.addAction(self.record_action)

        # The PID controller will be start
        self.enable_controller_action = QAction("使能控制器", self)
        self.enable_controller_action.setToolTip("使能控制器，重置控制参数")
        self.enable_controller_action.triggered.connect(self.enable_controller)
        self.toolbar.addAction(self.enable_controller_action)

        # The PID controller will be stop
        self.disable_controller_action = QAction("去使能控制器", self)
        self.enable_controller_action.setToolTip("去使能控制器，停止动作")
        self.disable_controller_action.triggered.connect(self.disable_controller)
        self.toolbar.addAction(self.disable_controller_action)

        # Save PID action remains static
        self.save_pid_action = QAction("保存控制器参数", self)
        self.save_pid_action.setToolTip("保存控制器参数到文件（注意ROS主从时无法在主机保存）")
        self.save_pid_action.triggered.connect(self.save_pid_params)
        self.toolbar.addAction(self.save_pid_action)

        # Load PID action remains static
        self.load_pid_action = QAction("加载控制器参数", self)
        self.load_pid_action.setToolTip("从文件加载控制器参数到UI（注意ROS主从时无法从主机加载）")
        self.load_pid_action.triggered.connect(self.load_pid_params)
        self.toolbar.addAction(self.load_pid_action)
        self.load_pid_params()

    def init_ros(self):
        # 初始化ROS节点
        if not rospy.core.is_initialized():
            rospy.init_node('pyqt_ui_node', anonymous=True)
        
        # 创建ROS消息接收器
        self.robot_state_receiver = RobotStateReceiver()

        # 创建ROS服务
        self.enable_controller_srv = rospy.ServiceProxy("/enable_controller", SetBool)
        
        # 连接自定义信号到槽函数
        self.robot_state_receiver.imu_updated.connect(self.on_imu_received)
        self.robot_state_receiver.joint_state_updated.connect(self.on_joint_state_received)
        self.robot_state_receiver.controller_vel_updated.connect(self.on_controller_vel_received)
        self.robot_state_receiver.controller_pos_updated.connect(self.on_controller_pos_received)
        
        # 启动一个定时器，定期处理ROS回调，避免阻塞Qt事件循环
        # self.ros_timer = QTimer()
        # self.ros_timer.timeout.connect(rospy.rostime.wallsleep)
        # self.ros_timer.start(10) # 每10ms检查一次

    def showStatusMessage(self, message: str, timeout: int = 0):
        self.statusBar().showMessage(message, timeout)

    def on_imu_received(self, imu_data):
        # 更新Mujoco仿真
        self.mujoco_widget.update_from_robot_state(imu_data=imu_data)
        # 更新绘图
        self.plotting_widget.update_plots(imu_data=imu_data)
        # 记录数据
        if self.is_recording and self.data_imu_log_file:
            try:
                self.data_imu_log_file.write(f"{imu_data['timer']},{imu_data['orientation'][0]},{imu_data['orientation'][1]},{imu_data['orientation'][2]},{imu_data['orientation'][3]},{imu_data['angular_velocity'][0]},{imu_data['angular_velocity'][1]},{imu_data['angular_velocity'][2]},{imu_data['linear_acceleration'][0]},{imu_data['linear_acceleration'][1]},{imu_data['linear_acceleration'][2]}\n")
                self.data_imu_log_file.flush()
            except IOError as e:
                self.statusBar().showMessage(f"写入IMU数据到文件时出错：{e}")

    def on_joint_state_received(self, joint_state_data):
        # 更新Mujoco仿真
        self.mujoco_widget.update_from_robot_state(joint_state_data=joint_state_data)
        # 更新绘图
        self.plotting_widget.update_plots(joint_state_data=joint_state_data, joint_command_data=self.robot_state_receiver.last_joint_command_data)
        # 记录数据
        if self.is_recording and self.data_joint_state_log_file:
            try:                
                self.data_joint_state_log_file.write(f"{joint_state_data['timer']},{joint_state_data['velocity'][0]},{joint_state_data['velocity'][1]},{joint_state_data['velocity'][2]},{joint_state_data['effort'][0]},{joint_state_data['effort'][1]},{joint_state_data['effort'][2]}\n")
                self.data_joint_state_log_file.flush()
            except IOError as e:
                self.statusBar().showMessage(f"写入关节数据到文件时出错：{e}")

    def on_controller_vel_received(self, vel_data):
        # 更新绘图
        self.plotting_widget.update_plots(vel_data=vel_data)

    def on_controller_pos_received(self, pos_data):
        # 更新Mujoco仿真
        self.mujoco_widget.update_from_robot_state(pos_data=pos_data)
        # 更新绘图
        self.plotting_widget.update_plots(pos_data=pos_data)

    def toggle_recording(self):
        """Toggle between starting and stopping recording."""
        if self.is_recording:
            self.stop_recording()
        else:
            self.start_recording()

    def start_recording(self):
        """Start recording IMU and JointState data to a new file."""
        if self.is_recording:
            self.statusBar().showMessage("录制已处于激活状态。")
            return

        timestamp_str = time.strftime("%Y%m%d_%H%M%S")
        imu_filename = Path(self.save_state_dir) / f"imu_data_{timestamp_str}.csv"
        joint_state_filename = Path(self.save_state_dir) / f"joint_state_data_{timestamp_str}.csv"
        
        try:
            self.data_imu_log_file = open(imu_filename, 'a', buffering=1)
            self.data_imu_log_file.write("Time,OrX,OrY,OrZ,OrW,AngVelX,AngVelY,AngVelZ,AccX,AccY,AccZ,\n")
            self.data_joint_state_log_file = open(joint_state_filename, 'a', buffering=1)
            self.data_joint_state_log_file.write("Time,Vel1,Vel2,Vel3,Tq1,Tq2,Tq3,\n")
            
            self.is_recording = True
            # Update the action's text and tooltip
            self.record_action.setText("停止录制")
            self.record_action.setToolTip("结束数据录制")
            self.statusBar().showMessage(f"开始将数据录制到 {imu_filename} 与 {joint_state_filename}。")

        except IOError as e:
            self.statusBar().showMessage(f"无法打开文件 {imu_filename} 或 {joint_state_filename} 进行写入：{e}")

    def stop_recording(self):
        """Stop recording and close the file."""
        if not self.is_recording:
            self.statusBar().showMessage("录制未激活。")
            return

        if self.data_imu_log_file:
            self.data_imu_log_file.close()
            self.data_imu_log_file = None
        if self.data_joint_state_log_file:
            self.data_joint_state_log_file.close()
            self.data_joint_state_log_file = None
        
        self.is_recording = False
        # Update the action's text and tooltip
        self.record_action.setText("开始录制")
        self.record_action.setToolTip("将ROS数据写入 CSV 文件")
        self.statusBar().showMessage("数据录制已停止。")

    # def toggle_controller(self):
    #     """Toggle between enable and disable contoller."""
    #     if self.controller_enabled:
    #         self.disable_controller()
    #     else:
    #         self.enable_controller()

    def enable_controller(self):
        """Enable controller."""        
        try:
            req = SetBoolRequest()
            req.data = True

            res = self.enable_controller_srv(req)
            if res.success:
                self.robot_state_receiver.reset_yaw_bias()
                self.controller_enabled = True
                self.statusBar().showMessage("控制器已成功使能。")

            else:
                self.statusBar().showMessage(f"控制器启用失败，ROS服务返回：{res.message}")

        except rospy.ServiceException as e:
            self.statusBar().showMessage(f"控制器启用失败，错误：{e}")

    def disable_controller(self):
        """Disnable controller."""        
        try:
            req = SetBoolRequest()
            req.data = False

            res = self.enable_controller_srv(req)
            if res.success:
                self.robot_state_receiver.yaw_bias = 0.0
                self.controller_enabled = False
                self.statusBar().showMessage("控制器已成功去使能。")

            else:
                self.statusBar().showMessage(f"控制器禁用失败，ROS服务返回：{res.message}")

        except rospy.ServiceException as e:
            self.statusBar().showMessage(f"控制器禁用失败，错误：{e}")

    def save_pid_params(self):
        """Save current PID parameters from the UI to a timestamped YAML file."""
        timestamp_str = time.strftime("%Y%m%d_%H%M%S")
        # Use Path for filename construction as requested
        filename = Path(self.save_pid_dir) / f"pid_params_{timestamp_str}.yaml"

        # Prepare the data structure for YAML
        pid_data = {
            "saved_at": time.strftime("%Y-%m-%d %H:%M:%S"),
            "controllers": {}
        }
        for controller_name, spinboxes in self.pid_widget.pid_inputs.items():
            Kp = spinboxes['Kp'].value()
            Ki = spinboxes['Ki'].value()
            Kd = spinboxes['Kd'].value()
            i_clamp = spinboxes['i_clamp'].value()
            o_clamp = spinboxes['o_clamp'].value()
            pid_data["controllers"][controller_name] = {
                "Kp": Kp,
                "Ki": Ki,
                "Kd": Kd,
                "i_clamp": i_clamp,
                "o_clamp": o_clamp
            }

        t2v = self.pid_widget.other_inputs['t2v'].value()
        tff_g = self.pid_widget.other_inputs['tff_g'].value()
        tff_a = self.pid_widget.other_inputs['tff_a'].value()
        pid_data["controllers"]["Others"] = {
            "t2v": t2v,
            "tff_g": tff_g,
            "tff_a": tff_a
        }

        try:
            # Use yaml.dump to write the dictionary to the file
            with open(filename, 'w') as f:
                yaml.dump(pid_data, f, default_flow_style=False, allow_unicode=True)
            with open(self.load_pid_params_path, 'w') as f:
                yaml.dump(pid_data, f, default_flow_style=False, allow_unicode=True)
            self.statusBar().showMessage(f"PID参数已保存至 {filename} 和 {self.load_pid_params_path}")

        except IOError as e:
            self.statusBar().showMessage(f"无法将PID参数写入文件 {filename} 或 {self.load_pid_params_path}：{e}")
            
    def load_pid_params(self):
        """
        Load PID parameters from a YAML file and update the spinboxes in the PIDControlWidget.
        """
        try:
            with open(self.load_pid_params_path, 'r') as f:
                loaded_data = yaml.safe_load(f)

            # Check if the loaded data has the expected structure
            if not isinstance(loaded_data, dict) or 'controllers' not in loaded_data:
                self.statusBar().showMessage(f"无效的 YAML 格式 {self.load_pid_params_path}: 没有 controllers 字段")
                return

            saved_controllers = loaded_data['controllers']
            current_controllers = self.pid_widget.pid_inputs

            # Iterate through the loaded parameters
            for controller_name, pid_values in saved_controllers.items():
                if controller_name == 'Others':
                    if not isinstance(pid_values, dict) or not all(k in pid_values for k in ['t2v', 'tff_g', 'tff_a']):
                        self.statusBar().showMessage(f"路径: {self.load_pid_params_path} 中不存在控制参数: '{controller_name}'.")
                        continue
                                        
                    # Update the spinbox values, using 0.0 as default if a key is missing
                    self.pid_widget.other_inputs['t2v'].setValue(pid_values.get('t2v', 0.0))
                    self.pid_widget.other_inputs['tff_g'].setValue(pid_values.get('tff_g', 0.0))
                    self.pid_widget.other_inputs['tff_a'].setValue(pid_values.get('tff_a', 0.0))

                else:
                    if controller_name not in current_controllers:
                        # If a controller exists in the file but not in the current UI, log it
                        self.statusBar().showMessage(f"控制器: '{controller_name}' 未找到 UI.")
                        continue
                    if not isinstance(pid_values, dict) or not all(k in pid_values for k in ['Kp', 'Ki', 'Kd', 'i_clamp', 'o_clamp']):
                        self.statusBar().showMessage(f"路径: {self.load_pid_params_path} 中不存在控制参数: '{controller_name}'.")
                        continue

                    # Get the spinbox references for the current controller
                    spinboxes = current_controllers[controller_name]
                    
                    # Update the spinbox values, using 0.0 as default if a key is missing
                    spinboxes['Kp'].setValue(pid_values.get('Kp', 0.0))
                    spinboxes['Ki'].setValue(pid_values.get('Ki', 0.0))
                    spinboxes['Kd'].setValue(pid_values.get('Kd', 0.0))
                    spinboxes['i_clamp'].setValue(pid_values.get('i_clamp', 1.0))
                    spinboxes['o_clamp'].setValue(pid_values.get('o_clamp', 1.0))

            self.statusBar().showMessage(f"从文件 {self.load_pid_params_path} 中加载控制参数成功！")

        except FileNotFoundError:
            self.statusBar().showMessage(f"文件: {self.load_pid_params_path} 未找到")
        except yaml.YAMLError as e:
            self.statusBar().showMessage(f"YAML 文件 {self.load_pid_params_path} 解析错误: {e}")
        except IOError as e:
            self.statusBar().showMessage(f"无法读取文件: {self.load_pid_params_path}: {e}")
        except Exception as e:
            self.statusBar().showMessage(f"加载文件 {self.load_pid_params_path} 时遇到未知错误: {e}")

    def closeEvent(self, event):
        if hasattr(self, 'robot_state_receiver'):
            self.robot_state_receiver.deleteLater()  # 安全销毁
        event.accept()

def main():    
    rospy.init_node('ui_node', anonymous=True)

    QApplication.setAttribute(Qt.AA_UseDesktopOpenGL)
    app = QApplication(sys.argv)
    window = MainWindow()
    window.show()
    sys.exit(app.exec_())

if __name__ == '__main__':
    try:
        main()
        rospy.spin()
    except rospy.ROSInterruptException:
        pass