#!/usr/bin/env bash
set -euo pipefail

ARM_SIDE=${1:-right_arm}
CAN_IF=${2:-}
ARM_TYPE="v10"

if [[ "$ARM_SIDE" != "right_arm" && "$ARM_SIDE" != "left_arm" ]]; then
	echo "[ERROR] Invalid arm_side: $ARM_SIDE"
	echo "Usage: $0 <arm_side: right_arm|left_arm> [can_if]"
	exit 1
fi

if [[ -z "$CAN_IF" ]]; then
	CAN_IF=$([[ "$ARM_SIDE" == "right_arm" ]] && echo "can0" || echo "can1")
fi

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
PKG_ROOT=$(cd "$SCRIPT_DIR/.." && pwd)
WS_DIR=$(cd "$PKG_ROOT/../.." && pwd)
PKG_PARENT2=$(cd "$PKG_ROOT/../.." 2>/dev/null && pwd || true)
PREBUILT_CANDIDATE_A="$WS_DIR/prebuilt/xarm_teleop"
PREBUILT_CANDIDATE_B="$WS_DIR"
PREBUILT_CANDIDATE_C="$PKG_PARENT2"
MODULES_ROOT_CANDIDATE=$(cd "$WS_DIR/../.." 2>/dev/null && pwd || true)
PUBLISH_SDK_ROOT_A=$(cd "$PKG_ROOT/../../../xarm_can/package" 2>/dev/null && pwd || true)
PUBLISH_SDK_ROOT_B=$(cd "$MODULES_ROOT_CANDIDATE/../xarm_can/package" 2>/dev/null && pwd || true)

ROS_SETUP="/opt/ros/${ROS_DISTRO:-humble}/setup.bash"
if [[ -f "$ROS_SETUP" ]]; then
	set +u
	# shellcheck source=/dev/null
	source "$ROS_SETUP"
	set -u
fi
for setup in \
	"$WS_DIR/install/setup.bash" \
	"$MODULES_ROOT_CANDIDATE/install/setup.bash" \
	"$MODULES_ROOT_CANDIDATE/../install/setup.bash" \
	"$MODULES_ROOT_CANDIDATE/../../install/setup.bash"; do
	if [[ -f "$setup" ]]; then
		set +u
		# shellcheck source=/dev/null
		source "$setup"
		set -u
	fi
done

add_ld_path() {
	local p="$1"
	if [[ -d "$p" ]]; then
		export LD_LIBRARY_PATH="$p${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
	fi
}

add_ld_path "$WS_DIR/install/xarm_teleop/lib"
add_ld_path "$PREBUILT_CANDIDATE_A/lib"
add_ld_path "$PREBUILT_CANDIDATE_B/lib"
add_ld_path "$PREBUILT_CANDIDATE_C/lib"
add_ld_path "$WS_DIR/src/xarm_can/sdk/package/lib"
if [[ -n "$PUBLISH_SDK_ROOT_A" ]]; then
	add_ld_path "$PUBLISH_SDK_ROOT_A/lib"
fi
if [[ -n "$PUBLISH_SDK_ROOT_B" ]]; then
	add_ld_path "$PUBLISH_SDK_ROOT_B/lib"
fi

BIN_PATH=""
for p in \
	"$WS_DIR/install/xarm_teleop/lib/xarm_teleop/gravity_comp" \
	"$PREBUILT_CANDIDATE_A/bin/gravity_comp" \
	"$PREBUILT_CANDIDATE_B/bin/gravity_comp" \
	"$PREBUILT_CANDIDATE_C/bin/gravity_comp"; do
	if [[ -f "$p" ]]; then
		BIN_PATH="$p"
		break
	fi
done
if [[ -z "$BIN_PATH" ]]; then
	echo "[ERROR] gravity_comp not found in install or prebuilt directories."
	exit 1
fi

CONFIG_DIR=""
for p in \
	"$WS_DIR/install/xarm_teleop/share/xarm_teleop/config" \
	"$PREBUILT_CANDIDATE_A/share/xarm_teleop/config" \
	"$PREBUILT_CANDIDATE_B/share/xarm_teleop/config" \
	"$PREBUILT_CANDIDATE_C/share/xarm_teleop/config" \
	"$PKG_ROOT/config"; do
	if [[ -d "$p" ]]; then
		CONFIG_DIR="$p"
		break
	fi
done
if [[ -z "$CONFIG_DIR" ]]; then
	echo "[ERROR] config directory not found."
	exit 1
fi

XACRO_PATH=""
for p in \
	"$WS_DIR/src/xarm_description/urdf/robot/${ARM_TYPE}.urdf.xacro" \
	"$WS_DIR/install/xarm_description/share/xarm_description/urdf/robot/${ARM_TYPE}.urdf.xacro" \
	"$MODULES_ROOT_CANDIDATE/src/xarm_description/urdf/robot/${ARM_TYPE}.urdf.xacro"; do
	if [[ -f "$p" ]]; then
		XACRO_PATH="$p"
		break
	fi
done
if [[ -z "$XACRO_PATH" ]]; then
	echo "[ERROR] xacro not found: ${ARM_TYPE}.urdf.xacro"
	exit 1
fi

TMPDIR=$(mktemp -d /tmp/xarm_teleop_gravity_XXXXXX)
trap 'rm -rf "$TMPDIR"' EXIT

URDF_PATH="$TMPDIR/${ARM_TYPE}_gravity.urdf"

echo "[INFO] Generating URDF using xacro..."
xacro "$XACRO_PATH" bimanual:=true -o "$URDF_PATH"

echo "[INFO] Launching gravity compensation..."
"$BIN_PATH" "$ARM_SIDE" "$CAN_IF" "$URDF_PATH" "$CONFIG_DIR"
