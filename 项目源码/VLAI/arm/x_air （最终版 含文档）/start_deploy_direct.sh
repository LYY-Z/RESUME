#!/bin/bash

# XArm LeRobot 直接硬件部署启动脚本 - 无ROS2控制器延迟

set -e

# 颜色定义
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

echo -e "${GREEN}========================================${NC}"
echo -e "${GREEN}XArm 直接硬件部署系统${NC}"
echo -e "${GREEN}绕过ROS2控制器 - 最小延迟${NC}"
echo -e "${GREEN}========================================${NC}"

# 默认参数
POLICY_PATH="./outputs/train/pretrained_model"
FPS=100  # 推理频率 
CONTROL_FREQUENCY=100 # 硬件通信频率
DEVICE="cuda"
CAN_INTERFACE="can2"

# 解析参数
while [[ $# -gt 0 ]]; do
    case $1 in
        --policy-path)
            POLICY_PATH="$2"
            shift 2
            ;;
        --fps)
            FPS="$2"
            shift 2
            ;;
        --control-frequency)
            CONTROL_FREQUENCY="$2"
            shift 2
            ;;
        --device)
            DEVICE="$2"
            shift 2
            ;;
        --can-interface)
            CAN_INTERFACE="$2"
            shift 2
            ;;
        --help)
            echo "用法: $0 [选项]"
            echo ""
            echo "选项:"
            echo "  --policy-path PATH         策略模型路径 (默认: ./outputs/train/...)"
            echo "  --fps N                    推理频率 (默认: 10)"
            echo "  --control-frequency N      控制频率 (默认: 50)"
            echo "  --device DEVICE            推理设备 (cpu|cuda, 默认: cpu)"
            echo "  --can-interface IF         CAN接口 (默认: can0)"
            echo "  --help               显示此帮助信息"
            exit 0
            ;;
        *)
            echo -e "${RED}❌ 未知参数: $1${NC}"
            exit 1
            ;;
    esac
done

echo -e "${BLUE}📋 配置参数:${NC}"
echo -e "  策略路径: ${POLICY_PATH}"
echo -e "  推理频率: ${FPS} Hz"
echo -e "  控制频率: ${CONTROL_FREQUENCY} Hz"
echo -e "  推理设备: ${DEVICE}"
echo -e "  CAN接口: ${CAN_INTERFACE}"
echo ""

# 检查策略路径
if [ ! -d "$POLICY_PATH" ]; then
    echo -e "${RED}❌ 策略路径不存在: ${POLICY_PATH}${NC}"
    exit 1
fi

# 检查CAN接口
echo -e "${YELLOW}🔍 检查CAN接口...${NC}"
if ! ip link show $CAN_INTERFACE &> /dev/null; then
    echo -e "${RED}❌ CAN接口 ${CAN_INTERFACE} 不存在${NC}"
    echo -e "${YELLOW}💡 提示: 运行以下命令设置CAN接口:${NC}"
    echo -e "   sudo ip link set ${CAN_INTERFACE} type can bitrate 1000000 dbitrate 5000000 fd on"
    echo -e "   sudo ip link set ${CAN_INTERFACE} up"
    exit 1
fi

# 检查CAN接口状态
CAN_STATE=$(ip -details link show $CAN_INTERFACE | grep -oP 'state \K\w+' || echo "UNKNOWN")
if [ "$CAN_STATE" != "UP" ]; then
    echo -e "${YELLOW}⚠️  CAN接口状态: ${CAN_STATE}${NC}"
    echo -e "${YELLOW}正在启动CAN接口...${NC}"
    sudo ip link set $CAN_INTERFACE up
    sleep 1
fi

echo -e "${GREEN}✅ CAN接口 ${CAN_INTERFACE} 已就绪${NC}"

# 检查相机话题
echo -e "${YELLOW}🔍 检查相机话题...${NC}"
REQUIRED_TOPICS=(
    "/cam_chest/cam_chest/color/image_raw"
    "/cam_wrist_right/cam_wrist_right/color/image_rect_raw"
)

MISSING_TOPICS=()
for topic in "${REQUIRED_TOPICS[@]}"; do
    if ! ros2 topic list 2>/dev/null | grep -q "^${topic}$"; then
        MISSING_TOPICS+=("$topic")
    fi
done

if [ ${#MISSING_TOPICS[@]} -gt 0 ]; then
    echo -e "${RED}❌ 缺少以下相机话题:${NC}"
    for topic in "${MISSING_TOPICS[@]}"; do
        echo -e "   - $topic"
    done
    echo -e "${YELLOW}💡 提示: 先启动相机节点:${NC}"
    echo -e "   ros2 launch multi_realsense rs_multi_camera.launch.py"
    exit 1
fi

echo -e "${GREEN}✅ 相机话题已就绪${NC}"

# 激活conda环境
echo -e "${YELLOW}🔍 检查Python环境...${NC}"
if [ -n "$CONDA_DEFAULT_ENV" ] && [ "$CONDA_DEFAULT_ENV" = "lerobot" ]; then
    echo -e "${GREEN}✅ lerobot环境已激活${NC}"
else
    echo -e "${YELLOW}⚠️  激活 lerobot 环境...${NC}"
    if command -v conda &> /dev/null; then
        # 初始化conda
        eval "$(conda shell.bash hook)"
        # 激活lerobot环境
        conda activate lerobot
        if [ $? -eq 0 ]; then
            echo -e "${GREEN}✅ lerobot环境激活成功${NC}"
        else
            echo -e "${RED}❌ 无法激活lerobot环境${NC}"
            echo -e "${YELLOW}💡 提示: 确保已创建lerobot conda环境${NC}"
            exit 1
        fi
    else
        echo -e "${RED}❌ 未找到conda命令${NC}"
        exit 1
    fi
fi

# 验证关键Python包
echo -e "${YELLOW}🔍 验证Python环境依赖...${NC}"
python3 -c "import torch; import lerobot" 2>/dev/null
if [ $? -eq 0 ]; then
    echo -e "${GREEN}✅ Python依赖已就绪${NC}"
else
    echo -e "${RED}❌ Python依赖缺失${NC}"
    echo -e "${YELLOW}💡 确保已安装: torch, lerobot${NC}"
    exit 1
fi

# 验证 SDK 动态库
if [ -z "${XARM_SDK_ROOT:-}" ]; then
    XARM_SDK_ROOT="$PROJECT_ROOT/src/xarm_can/sdk/package"
fi
if [ ! -f "$XARM_SDK_ROOT/lib/libxarm_can_sdk.so" ]; then
    echo -e "${RED}❌ 未找到 xarm_can SDK 动态库${NC}"
    echo -e "${YELLOW}💡 请先构建SDK并设置 XARM_SDK_ROOT，当前检查路径: $XARM_SDK_ROOT/lib/libxarm_can_sdk.so${NC}"
    exit 1
fi
echo -e "${GREEN}✅ SDK动态库已就绪: $XARM_SDK_ROOT/lib/libxarm_can_sdk.so${NC}"

# 启动部署脚本
python3 src/lerobot_collector/xarm_deploy_direct.py \
    --policy-path "$POLICY_PATH" \
    --fps $FPS \
    --control-frequency $CONTROL_FREQUENCY \
    --device "$DEVICE" \
    --can-interface "$CAN_INTERFACE"

echo ""
echo -e "${GREEN}========================================${NC}"
echo -e "${GREEN}部署已结束${NC}"
echo -e "${GREEN}========================================${NC}"
