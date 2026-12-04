# 头部控制系统 - ROS用户手册

## 1. 部署与启动

### 1.1 编译安装

```bash
cd ~/catkin_ws/src
# 确保 robot_head_control 包已在此目录
cd ~/catkin_ws
catkin_make
source devel/setup.bash
```

###  1.2 配置参数

**文件**: `config/head_control.yaml`

| 参数 | 类型 | 默认值 | 说明 |
|------|------|--------|------|
| `port` | string | /dev/head | 串口设备 |
| `baud` | int | 115200 | 波特率(勿修改) |
| `sync_ears` | bool | true | 左耳灯效控制自动同步到右耳 |


### 1.3 启动节点

```bash
roslaunch robot_head_control head_control.launch
```

---

## 2. 话题接口

### 2.1 订阅话题 (发布控制指令)

| 话题 | 类型 | 说明 |
|------|------|------|
| `/head_control/ear_led_command` | String | 耳朵LED控制(JSON) |
| `/head_control/ear_motor_command` | String | 耳朵舵机控制(JSON) |

### 2.2 发布话题 (接收反馈)

| 话题 | 类型 | 说明 |
|------|------|------|
| `/head_control/status` | String | ACK应答 |
| `/head_control/ear_led_state` | String | LED状态报告(JSON) |
| `/head_control/ear_motor_state` | String | 舵机状态报告(JSON) |
| `/head_control/nose_state` | Bool | 鼻子触摸状态 |

---

## 3. LED控制指令

### 3.1 三种控制方式

#### 方式1: 仅效果(使用默认值)

```json
{
    "region": "区域名称",
    "effect": "效果名称"
}
```

**默认值**:
- `speed`: 50
- `color`: [255, 255, 255] (白色)

#### 方式2: 效果+自定义参数

```json
{
    "region": "区域名称",
    "effect": "效果名称",
    "speed": 0-100,
    "color": [R, G, B]
}
```

#### 方式3: 自定义颜色(逐点设置)

```json
{
    "region": "区域名称",
    "effect": "custom",
    "start_index": 起始位置,  // 可选,默认0
    "rgb_data": [R1,G1,B1, R2,G2,B2, ...]
}
```

### 3.2 LED参数详解

**区域 (region) - 必填**

| 值 | 说明 | LED数量 |
|----|------|---------|
| `"left"` | 左耳 | 1 |
| `"right"` | 右耳 | 1 |
| `"all"` | 两耳 | 2 |

**效果 (effect) - 必填**

| 值 | 说明 | 需要color | 需要speed | 默认color | 默认speed |
|----|------|-----------|-----------|-----------|-----------|
| `"off"` | 关闭 | - | - | - | - |
| `"static"` | 纯色 | 可选 | - | [255,255,255] | - |
| `"breathing"` | 呼吸 | 可选 | 可选 | [255,255,255] | 50 |
| `"flowing"` | 流水 | 可选 | 可选 | [255,255,255] | 50 |
| `"marquee"` | 跑马灯 | 可选 | 可选 | [255,255,255] | 50 |
| `"rainbow"` | 彩虹 | - | 可选 | - | 50 |
| `"custom"` | 自定义 | 必填(rgb_data) | - | - | - |

### 3.3 LED命令行示例

**两耳白色呼吸(使用默认)**
```bash
rostopic pub /head_control/ear_led_command std_msgs/String \
  "data: '{\"region\":\"all\",\"effect\":\"breathing\"}'"
```

**左耳红色纯色**
```bash
rostopic pub /head_control/ear_led_command std_msgs/String \
  "data: '{\"region\":\"left\",\"effect\":\"static\",\"color\":[255,0,0]}'"
```

**右耳蓝色呼吸灯,快速**

```bash
rostopic pub /head_control/ear_led_command std_msgs/String \
  "data: '{\"region\":\"right\",\"effect\":\"breathing\",\"speed\":80,\"color\":[0,0,255]}'"
```

**两耳彩虹,慢速**

```bash
rostopic pub /head_control/ear_led_command std_msgs/String \
  "data: '{\"region\":\"all\",\"effect\":\"rainbow\",\"speed\":30}'"
```

**左耳自定义颜色(第一个LED)**

```bash
rostopic pub /head_control/ear_led_command std_msgs/String \
  "data: '{\"region\":\"left\",\"effect\":\"custom\",\"rgb_data\":[255,0,0]}'"
```

---

## 4. 舵机控制指令

### 4.1 指令格式

```json
{
    "ear": "left|right",
    "axis": "pitch|yaw",
    "angle": 0-100,
    "speed": 0-100  #可选， 默认50
}
```

### 4.2 舵机参数详解

**耳朵 (ear)**

| 值 | 说明 |
|----|------|
| `"left"` | 左耳 |
| `"right"` | 右耳 |

**轴向 (axis)**

| 值 | 说明 | 功能 |
|----|------|------|
| `"pitch"` | 俯仰轴，0是最下 | 上下摆动 |
| `"yaw"` | 偏航轴，0是最里 | 左右摆动 |

**角度 (angle)**

- **范围**: 0-100
- **中位**: 50
- **说明**: 相对行程百分比 (0为机械最小限位，100为机械最大限位)

**速度 (speed)**
- **范围**: 0-100
- **默认**: 50
- **说明**: 0最慢, 100最快

### 4.3 舵机命令行示例

**左耳俯仰轴上扬(使用默认速度)**

```bash
rostopic pub /head_control/ear_motor_command std_msgs/String \
  "data: '{\"ear\":\"left\",\"axis\":\"pitch\",\"angle\":80}'"
```

**右耳偏航轴左转,快速**

```bash
rostopic pub /head_control/ear_motor_command std_msgs/String \
  "data: '{\"ear\":\"right\",\"axis\":\"yaw\",\"angle\":30,\"speed\":80}'"
```

**左耳归中位**

```bash
rostopic pub /head_control/ear_motor_command std_msgs/String \
  "data: '{\"ear\":\"left\",\"axis\":\"pitch\",\"angle\":50,\"speed\":50}'"
```

**右耳俯仰轴下垂,慢速**

```bash
rostopic pub /head_control/ear_motor_command std_msgs/String \
  "data: '{\"ear\":\"right\",\"axis\":\"pitch\",\"angle\":10,\"speed\":30}'"
```

---

## 5. Python测试代码

**位置**: `scripts/test_head_command.py`

**运行**:
```bash
rosrun robot_head_control test_head_command.py
```

**测试内容**:
1. LED效果: 纯色/呼吸/流水/跑马灯/彩虹/自定义
2. 舵机运动: 4个舵机(左右耳×俯仰偏航)全方位测试
3. 耳朵同步: 左耳控制自动同步到右耳(sync_ears=true时)
4. 鼻子触摸: 监测鼻子传感器状态

---

## 6. 反馈数据格式

### 6.1 ACK应答 (/head_control/status)

**格式**: 字符串

**示例**:
```
"ACK: Cmd=0x03 Status=OK"
"ACK: Cmd=0x01 Status=OK"
"ACK: Cmd=0x04 Status=OK"
```

### 6.2 LED状态报告 (/head_control/ear_led_state)

**格式**: JSON字符串

**字段**:
- `region`: 区域("left"/"right"/"all")
- `effect`: 效果名称
- `mode`: 效果ID

**示例**:
```json
"{\"region\": \"left\", \"mode\": 1, \"effect\": \"static\"}"
"{\"region\": \"all\", \"mode\": 5, \"effect\": \"rainbow\"}"
```

### 6.3 舵机状态报告 (/head_control/ear_motor_state)

**格式**: JSON字符串

**字段**:
- `ear`: 耳朵("left"/"right")
- `axis`: 轴向("pitch"/"yaw")
- `angle`: 当前角度(0-100)

**示例**:
```json
"{\"ear\": \"left\", \"axis\": \"pitch\", \"angle\": 50}"
"{\"ear\": \"right\", \"axis\": \"yaw\", \"angle\": 30}"
```

### 6.4 鼻子状态 (/head_control/nose_state)

**格式**: Bool

**值**:
- `True`: 触摸中
- `False`: 未触摸

---

## 7. 耳朵同步功能

### 7.1 功能说明

**配置**: `sync_ears: true` (默认开启)

**效果**: 当发送左耳LED指令时,右耳自动执行相同效果

**示例**:
```bash
# 发送左耳指令
rostopic pub /head_control/ear_led_command std_msgs/String \
  "data: '{\"region\":\"left\",\"effect\":\"breathing\",\"color\":[255,0,0]}'"

# sync_ears=true时,左右耳同时红色呼吸
```

### 7.2 禁用同步

修改 `config/head_control.yaml`:
```yaml
sync_ears: false
```

重启节点生效。

---

## 8. 快速参考

### 8.1 LED最小指令

```json
{"region": "left", "effect": "breathing"}
```

### 8.2 舵机最小指令

```json
{"ear": "left", "axis": "pitch", "angle": 50}
```
