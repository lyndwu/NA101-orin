#!/bin/bash
#
# Build board DTBs with GMSL camera nodes excluded (GMSL_CAMERA_TYPE_DEFAULT),
# then stage base DTBs + camera DTSI sources for on-target merge.
#
# Usage:
#   ./linkhou_build_dtb_exclude_camera.sh [-h]
#

set -e

export MY_SOURCE_HOME="$(dirname "$(readlink -f "${0}")")"
export MY_BSP_HOME="$(realpath "${MY_SOURCE_HOME}/../")"
export MY_PROJECT_HOME="$(realpath "${MY_SOURCE_HOME}/../../")"

export MY_LIBC_DIR="${MY_PROJECT_HOME}/compile_tools/x-tools/aarch64-none-linux-gnu"
export CROSS_COMPILE_AARCH64_PATH="${MY_LIBC_DIR}/"
export CROSS_COMPILE_AARCH64="${MY_LIBC_DIR}/bin/aarch64-none-linux-gnu-"
export CROSS_COMPILE="${MY_LIBC_DIR}/bin/aarch64-none-linux-gnu-"

source "${MY_BSP_HOME}/my_bsp.conf"

TAG="linkhou_build_dtb_exclude_camera"
CAM_DTS_PATH="${MY_SOURCE_HOME}/hardware/nvidia/t23x/nv-public/nv-platform/camera-gmsl.dtsi"
PLATFORM_DTSI_DIR="${MY_SOURCE_HOME}/hardware/nvidia/t23x/nv-public/nv-platform"
DT_BINDINGS_SRC="${MY_SOURCE_HOME}/hardware/nvidia/tegra/nv-public/include/kernel/dt-bindings"

BASE_DTBS_DIR="${MY_BSP_HOME}/kernel/dtb/base_dtbs"
CAMERA_SRC_STAGE="${MY_BSP_HOME}/kernel/dtb/camera_dts"
# Camera merge toolkit lives in na101-camera (not BSP user_install).
NA101_CAM_PKG="$(cd "${MY_BSP_HOME}/../.." && pwd)/na101-camera/tool/gmsl-camera-na101"
if [ -d "${NA101_CAM_PKG}/board_opt_camera" ]; then
	BOARD_PKG_DIR="${NA101_CAM_PKG}/board_opt_camera"
	BASE_DTBS_CAM_DIR="${NA101_CAM_PKG}/base_dtbs"
else
	BOARD_PKG_DIR="${MY_BSP_HOME}/user_install/opt/vendor_test/camera"
	BASE_DTBS_CAM_DIR=""
fi

LOG_DIR="${MY_SOURCE_HOME}/linkhou_build_log"
LOG_PATH="${LOG_DIR}/linkhou_build_dtb_exclude_camera.log"
mkdir -p "${LOG_DIR}"
[ -f "${LOG_PATH}.1" ] && mv "${LOG_PATH}.1" "${LOG_PATH}.2"
[ -f "${LOG_PATH}" ] && mv "${LOG_PATH}" "${LOG_PATH}.1"

function LOG()
{
	echo -e "${TAG}: $*"
	echo -e "${TAG}: $*" >> "${LOG_PATH}"
}

function die()
{
	LOG "ERROR: $*"
	exit 1
}

function usage()
{
	cat <<EOM
Usage: ./linkhou_build_dtb_exclude_camera.sh [OPTIONS]
Build all platform DTBs without any GMSL camera fragment, then package:
  - base DTBs          -> kernel/dtb/base_dtbs/
  - camera DTSI sources -> kernel/dtb/camera_dts/
  - board merge toolkit -> na101-camera/.../board_opt_camera (+ base_dtbs/)

OPTIONS:
        -h              Show this help
EOM
}

while [ $# -gt 0 ]; do
	case "${1}" in
		-h|--help)
			usage
			exit 0
			;;
		*)
			die "Invalid option: ${1}"
			;;
	esac
done

cd "${MY_SOURCE_HOME}"
LOG "start, MY_SOURCE_HOME=${MY_SOURCE_HOME}"

[ -f "${CAM_DTS_PATH}" ] || die "missing ${CAM_DTS_PATH}"
[ -d "${MY_LIBC_DIR}" ] || die "toolchain missing: ${MY_LIBC_DIR}"

# Force no-camera macro so camera-gmsl.dtsi includes nothing.
sed -i "s/#define GMSL_CAMERA_TYPE_[^ ]*/#define GMSL_CAMERA_TYPE_DEFAULT/g" "${CAM_DTS_PATH}"
CUR_MACRO="$(grep -E '^#define GMSL_CAMERA_TYPE_' "${CAM_DTS_PATH}" | head -1)"
LOG "camera macro -> ${CUR_MACRO}"
echo "${CUR_MACRO}" | grep -q 'GMSL_CAMERA_TYPE_DEFAULT' \
	|| die "failed to set GMSL_CAMERA_TYPE_DEFAULT"

mkdir -p kernel_output
LOG "build DTBs only: ./my_nvbuild.sh -o kernel_output -K -M"
bash ./my_nvbuild.sh -o kernel_output -K -M

GENERIC_DTBS="${MY_SOURCE_HOME}/kernel_output/devicetree/generic-dtbs"
[ -d "${GENERIC_DTBS}" ] || die "missing ${GENERIC_DTBS}"

mkdir -p "${MY_BSP_HOME}/kernel/dtb"
cp -af "${GENERIC_DTBS}/." "${MY_BSP_HOME}/kernel/dtb/"
LOG "copied generic-dtbs -> ${MY_BSP_HOME}/kernel/dtb/"

rm -rf "${BASE_DTBS_DIR}"
mkdir -p "${BASE_DTBS_DIR}"

SRC_UID="$(stat -c '%u' "${MY_BSP_HOME}")"
SRC_GID="$(stat -c '%g' "${MY_BSP_HOME}")"

for dtb_name in ${MY_DTB_FILES_PATH}; do
	src="${MY_BSP_HOME}/kernel/dtb/${dtb_name}"
	[ -f "${src}" ] || die "built DTB not found: ${src}"

	# Verify no vendor camera type string leaked in.
	if fdtdump "${src}" 2>/dev/null | grep -q 'GMSL_CAMERA_TYPE'; then
		die "${dtb_name} still contains GMSL_CAMERA_TYPE; camera not excluded"
	fi

	cp -af "${src}" "${BASE_DTBS_DIR}/kernel_${dtb_name}"
	# Keep a decompiled copy for debug; board merge uses the DTB.
	dtc -s -@ -I dtb -O dts "${src}" -o "${BASE_DTBS_DIR}/kernel_${dtb_name}.dts" 2>/dev/null || true
	chown "${SRC_UID}:${SRC_GID}" "${BASE_DTBS_DIR}/kernel_${dtb_name}" \
		"${BASE_DTBS_DIR}/kernel_${dtb_name}.dts" 2>/dev/null || true
	LOG "staged base DTB: ${BASE_DTBS_DIR}/kernel_${dtb_name}"
done

# Stage independent camera DTSI files referenced by camera-gmsl.dtsi.
rm -rf "${CAMERA_SRC_STAGE}"
mkdir -p "${CAMERA_SRC_STAGE}"
cp -af "${CAM_DTS_PATH}" "${CAMERA_SRC_STAGE}/"
# All tegra234-camera*.dtsi under platform dir (board picks which to merge).
find "${PLATFORM_DTSI_DIR}" -maxdepth 1 -type f \( \
	-name 'tegra234-camera*.dtsi' -o -name 'camera-gmsl.dtsi' \
\) -exec cp -af {} "${CAMERA_SRC_STAGE}/" \;
LOG "staged camera sources -> ${CAMERA_SRC_STAGE}/ ($(ls -1 "${CAMERA_SRC_STAGE}" | wc -l) files)"

# Install board-side toolkit into na101-camera (tool installs to /opt at runtime).
mkdir -p "${BOARD_PKG_DIR}/camera_dts" \
	"${BOARD_PKG_DIR}/dt_includes/dt-bindings"

cp -af "${CAMERA_SRC_STAGE}/." "${BOARD_PKG_DIR}/camera_dts/"
cp -af "${DT_BINDINGS_SRC}/." "${BOARD_PKG_DIR}/dt_includes/dt-bindings/"

if [ -n "${BASE_DTBS_CAM_DIR}" ]; then
	mkdir -p "${BASE_DTBS_CAM_DIR}"
	cp -af "${BASE_DTBS_DIR}/." "${BASE_DTBS_CAM_DIR}/"
	LOG "SPE bases -> ${BASE_DTBS_CAM_DIR}"
else
	mkdir -p "${BOARD_PKG_DIR}/base_dtbs"
	cp -af "${BASE_DTBS_DIR}/." "${BOARD_PKG_DIR}/base_dtbs/"
fi

if [ -f "${BOARD_PKG_DIR}/merge_camera_dtb.sh" ]; then
	chmod +x "${BOARD_PKG_DIR}/merge_camera_dtb.sh"
fi
if [ -f "${BOARD_PKG_DIR}/dt_merge_rewrite_labels.py" ]; then
	chmod +x "${BOARD_PKG_DIR}/dt_merge_rewrite_labels.py"
fi

LOG "board package ready under ${BOARD_PKG_DIR}"
LOG "  camera_dts/    independent camera DTSI sources"
LOG "  dt_includes/   dt-bindings headers for on-board cpp"
LOG "  merge_camera_dtb.sh"
LOG "done. On board: sudo bash tools/gmsl_board_ui/install_board_opt_camera.sh"
exit 0
