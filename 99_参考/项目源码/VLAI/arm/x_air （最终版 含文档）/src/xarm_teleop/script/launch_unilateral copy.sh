#!/bin/bash
#
# Copyright 2025 Enactic, Inc.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# ========= Configuration =========
ARM_SIDE=${1:-right_arm} # Required: left_arm or right_arm
LEADER_CAN_IF=$2         # Optional: leader CAN interface
FOLLOWER_CAN_IF=$3       # Optional: follower CAN interface
ARM_TYPE="v10"           # Fixed for now
URDF_DIR="/tmp/openarm"

# Validate arm side
if [[ "$ARM_SIDE" != "right_arm" && "$ARM_SIDE" != "left_arm" ]]; then
    echo "[ERROR] Invalid arm_side: $ARM_SIDE"
    echo "Usage: $0 <arm_side: right_arm|left_arm> [leader_can_if] [follower_can_if]"
    exit 1
fi

# Set default CAN interfaces if not provided
if [ -z "$LEADER_CAN_IF" ]; then
    if [ "$ARM_SIDE" = "right_arm" ]; then
        LEADER_CAN_IF="can0"
    else
        LEADER_CAN_IF="can2"
    fi
fi

if [ -z "$FOLLOWER_CAN_IF" ]; then
    if [ "$ARM_SIDE" = "right_arm" ]; then
        FOLLOWER_CAN_IF="can1"
    else
        FOLLOWER_CAN_IF="can3"
    fi
fi

# File paths
LEADER_URDF_PATH="$URDF_DIR/${ARM_TYPE}_leader.urdf"
FOLLOWER_URDF_PATH="$URDF_DIR/${ARM_TYPE}_follower.urdf"
XACRO_FILE="$ARM_TYPE.urdf.xacro"
WS_DIR=~/Documents/vlai/x_series/x_air_chage
XACRO_PATH="$WS_DIR/src/xarm_description/urdf/robot/$XACRO_FILE"
# BIN_PATH=~/ros2_ws/src/xarm_teleop/build/unilateral_control
BIN_PATH=~/Documents/vlai/x_series/x_air_chage/build/xarm_teleop/unilateral_control
# Check workspace
if [ ! -d "$WS_DIR" ]; then
    echo "[ERROR] Could not find workspace at: $WS_DIR" >&2
    echo "We assume the default ROS 2 workspace is ~/xarm_ros2_ws." >&2
    echo "If you are using a different workspace, please update WS_DIR in this launch script." >&2
    exit 1
fi

# Check xarm_description package
if [ ! -d "$WS_DIR/src/xarm_description" ]; then
    echo "[ERROR] Could not find package: $WS_DIR/src/xarm_description" >&2
    echo "Please make sure to clone xarm_description into $WS_DIR/src/" >&2
    exit 1
fi

# Check xacro
if [ ! -f "$XACRO_PATH" ]; then
    echo "[ERROR] Could not find ${XACRO_FILE} under $WS_DIR/src/xarm_description/urdf/robot/" >&2
    exit 1
fi

# ================================

# Check binary
if [ ! -f "$BIN_PATH" ]; then
    echo "[ERROR] Compiled binary not found at: $BIN_PATH"
    exit 1
fi

# Source ROS 2
# shellcheck source=/dev/null
source "$WS_DIR/install/setup.bash"

# Check URDF files
echo "[INFO] Checking pre-generated URDF files..."
if [ ! -f "$LEADER_URDF_PATH" ]; then
    echo "[ERROR] Leader URDF not found at: $LEADER_URDF_PATH"
    exit 1
fi
if [ ! -f "$FOLLOWER_URDF_PATH" ]; then
    echo "[ERROR] Follower URDF not found at: $FOLLOWER_URDF_PATH"
    exit 1
fi

# Run binary
echo "[INFO] Launching unilateral control..."
"$BIN_PATH" "$LEADER_URDF_PATH" "$FOLLOWER_URDF_PATH" "$ARM_SIDE" "$LEADER_CAN_IF" "$FOLLOWER_CAN_IF"
