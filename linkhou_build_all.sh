#!/bin/bash

## linkhou_build_all.sh — based on my_build_all.sh
## RT control via linkhou_rt_build.sh + MY_IS_BUILD_RT_KERNEL (my_bsp.conf)
## Does NOT use generic_rt_build.sh for enable/disable.

## ------user configs------
CLEAN_BUILD=0
BUILD_DTB_ONLY=0
RESET_SUDO=1
PREPARE_INSTALL=0

## ------env init export------
export MY_SOURCE_HOME="$(dirname "$(readlink -f "${0}")")"
export MY_BSP_HOME=`realpath ${MY_SOURCE_HOME}/../`
export MY_PROJECT_HOME=`realpath ${MY_SOURCE_HOME}/../../`

export MY_LIBC_DIR=${MY_PROJECT_HOME}/compile_tools/x-tools/aarch64-none-linux-gnu
export CROSS_COMPILE_AARCH64_PATH=${MY_LIBC_DIR}/
export CROSS_COMPILE_AARCH64=${MY_LIBC_DIR}/bin/aarch64-none-linux-gnu-
export CROSS_COMPILE=${MY_LIBC_DIR}/bin/aarch64-none-linux-gnu-

export INSTALL_MOD_PATH=${MY_BSP_HOME}/rootfs/
source ${MY_BSP_HOME}/my_bsp.conf
export KERNEL_HEADERS=${MY_BSP_HOME}/source/kernel_output/kernel/${KERNEL_SRC_DIR}
ENABLE_RT=${MY_IS_BUILD_RT_KERNEL}

cd ${MY_SOURCE_HOME}
echo "$0: MY_SOURCE_HOME=${MY_SOURCE_HOME}"

## ------normal env define------
TAG="linkhou_build_all"
LOG_DIR="${MY_SOURCE_HOME}/linkhou_build_log/"
LOG_PATH="${LOG_DIR}/linkhou_build_all.log"
BUILD_START_TIME=`date +%Y%m%d-%H:%M:%S`
BUILD_START_TIME_S=$(date +%s)

mkdir -p ${LOG_DIR}
[ -f ${LOG_PATH}.1 ] && mv ${LOG_PATH}.1 ${LOG_PATH}.2
[ -f ${LOG_PATH} ] && mv ${LOG_PATH} ${LOG_PATH}.1

## ------function define------
function LOG()
{
	echo -e "${TAG}: $@"
	echo -e "${TAG}: $@" >> ${LOG_PATH}
}

function PRINT_END_LOG()
{
	BUILD_END_TIME=`date +%Y%m%d-%H:%M:%S`
	BUILD_END_TIME_S=$(date +%s)
	local _SEC=$(( BUILD_END_TIME_S - BUILD_START_TIME_S ))

	LOG "=== build end, cost time=【$(( (_SEC%86400)/3600 )) hour $(( (_SEC%3600)/60 )) min $((_SEC%60)) secs】, 【ret=${1}】\n\t\tbuild time ${BUILD_START_TIME} ~ ${BUILD_END_TIME}\n"
}
function CMD_LOG()
{
	_LAST_RET=$?
	LOG "${TAG}: run cmd=[$@], ret=${_LAST_RET}"

	if [ ${_LAST_RET} -ne 0 ]; then
		LOG "${TAG}: run cmd=[$@] failed! exit.."
		PRINT_END_LOG ${_LAST_RET}
		exit 1
	fi
}

function usage
{
	cat <<EOM
Usage: ./linkhou_build_all.sh [OPTIONS]
Build kernel/modules with RT controlled by MY_IS_BUILD_RT_KERNEL via linkhou_rt_build.sh.
OPTIONS:
        -h              Displays this help
        -c              Clean build output directory and rootfs directory
        -K              Do not build kernel
        -M              Do not build kernel modules
        -b              Build dtb only and copy dtbs to ../kernel/dtb/
EOM
}

# define args
KERNEL_OUT_DIR="kernel_output"

# parse input parameters
function parse_input_param {
	while [ $# -gt 0 ]; do
		case ${1} in
			-h)
				usage
				exit 0
				;;
			-c)
				CLEAN_BUILD=1
				shift 1
				;;
			-K)
				NOT_BUILD_KERNEL=1
				RESET_SUDO=0
				shift 1
				;;
			-M)
				NOT_BUILD_MODULE=1
				shift 1
				;;
			-b)
				BUILD_DTB_ONLY=1
				NOT_BUILD_KERNEL=1
				NOT_BUILD_MODULE=1
				RESET_SUDO=0
				shift 1
				;;
			*)
				echo "${TAG}: Error: Invalid option ${1}"
				usage
				exit 1
				;;
		esac
	done
}

function install_rootfs()
{
	ROOTFS_DIR=${MY_BSP_HOME}/rootfs/
	if [ ! -d ${ROOTFS_DIR} ]; then
		echo "MY_ROOTFS_PACKAGE_PATH=${MY_ROOTFS_PACKAGE_PATH}"
		ROOTFS_PACKAGE_PATH="${MY_PROJECT_HOME}/${MY_ROOTFS_PACKAGE_PATH}"
		if [ -f ${ROOTFS_PACKAGE_PATH} ]; then
			TMP_ROOTFS_DIR=${MY_BSP_HOME}/tmp.rootfs/
			sudo rm -rf ${TMP_ROOTFS_DIR}
			mkdir -p ${TMP_ROOTFS_DIR}
			sudo tar xpvf ${ROOTFS_PACKAGE_PATH} -C ${TMP_ROOTFS_DIR}
			CMD_LOG "unzip rootfs package ${ROOTFS_PACKAGE_PATH}"
			sudo mv -v ${TMP_ROOTFS_DIR} ${ROOTFS_DIR}
			CMD_LOG "install rootfs ${ROOTFS_DIR}"
		else
			LOG "No such rootfs package file! ${ROOTFS_PACKAGE_PATH}"
			return 1
		fi
	fi
	return 0
}

function get_dt_convert_logpath()
{
	_DT_FILEPATH=${1}
	_DT_FILENAME=$(basename ${_DT_FILEPATH})
	_DT_DIRPATH=$(dirname ${_DT_FILEPATH})
	echo -n "${_DT_DIRPATH}/.${_DT_FILENAME}"
}

SRC_UID=$(stat -c '%u' "${MY_BSP_HOME}")
SRC_GID=$(stat -c '%g' "${MY_BSP_HOME}")
function convert_dtb2dts()
{
	local _DTB_FILEPATH=$1
	local _DTS_FILEPATH=$2
	local _CONV_LOG=${_DTB_FILEPATH}.dtb2dts.log
	_CONV_LOG=$(get_dt_convert_logpath ${_CONV_LOG})

	sudo dtc -s -@ -I dtb -O dts ${_DTB_FILEPATH} -o ${_DTS_FILEPATH} > ${_CONV_LOG} 2>&1
	if [ "$?" != "0" ]; then
		echo "convert dtb2dts failed! dtb=${_DTB_FILEPATH}"
		return 1
	fi

	sudo chown ${SRC_UID}:${SRC_GID} ${_DTS_FILEPATH}
	sudo rm -rf ${_CONV_LOG}
	return 0
}

function convert_dts2dtb()
{
	local _DTS_FILEPATH=$1
	local _DTB_FILEPATH=$2
	local _CONV_LOG=${_DTS_FILEPATH}.dts2dtb.log
	_CONV_LOG=$(get_dt_convert_logpath ${_CONV_LOG})

	sudo dtc -I dts -O dtb ${_DTS_FILEPATH} -o ${_DTB_FILEPATH} > ${_CONV_LOG} 2>&1
	if [ "$?" != "0" ]; then
		echo "convert dts2dtb failed! dts=${_DTS_FILEPATH}"
		return 1
	fi

	sudo chown ${SRC_UID}:${SRC_GID} ${_DTB_FILEPATH}
	sudo rm -rf ${_CONV_LOG}
	return 0
}

function update_tbcdtb()
{
	_TBCDTB_NAME=${1}
	_TBCDTB_BASENAME="${_TBCDTB_NAME%-nv.dtb}"
	_KERNEL_DTB_FILEPATH=../kernel/dtb/${_TBCDTB_NAME}
	_TBCDTB_FILEPATH=../kernel/dtb/${_TBCDTB_BASENAME}-nv-nopcie.dtb
	cp -afv ${_KERNEL_DTB_FILEPATH} ${_TBCDTB_FILEPATH}

	## Disable PCIE C2 in UEFI
	fdtput -t s ${_TBCDTB_FILEPATH} /bus@0/pcie@14160000 status disabled
	CMD_LOG "Update TBCDTB dtb, filepath=${_TBCDTB_FILEPATH}"

	convert_dtb2dts ${_TBCDTB_FILEPATH} ${_TBCDTB_FILEPATH}.dts
	CMD_LOG "convert TBCDTB dtb to dts, filepath=${_TBCDTB_FILEPATH}"
}

function copy_and_parse_dtbs()
{
	echo "$0: copy kernel image"
	cp -v kernel_output/kernel/${KERNEL_SRC_DIR}/arch/arm64/boot/Image ../kernel/Image

	if [ -d kernel_output/devicetree/generic-dtbs/ ]; then
		echo "$0: copy devicetree dtbs, ${MY_JETPACK_VERSION}"
		cp -v kernel_output/devicetree/generic-dtbs/* ../kernel/dtb/
	fi
	for _DTB_FILENAME in $(echo $MY_DTB_FILES_PATH); do
		_DTB_FILEPATH="../kernel/dtb/${_DTB_FILENAME}"
		CMD_LOG "dtb file=${_DTB_FILEPATH}"

		convert_dtb2dts ${_DTB_FILEPATH} ${_DTB_FILEPATH}.dts
		CMD_LOG "convert dtb to dts, filepath=${_DTB_FILEPATH}"

		update_tbcdtb ${_DTB_FILENAME}
	done

	for _DTB_FILENAME in $(echo $MY_DTB_SUPPORT_LIST); do
		_DTB_FILEPATH="../kernel/dtb/${_DTB_FILENAME}"
		CMD_LOG "dtb file=${_DTB_FILEPATH}"

		convert_dtb2dts ${_DTB_FILEPATH} ${_DTB_FILEPATH}.dts
		CMD_LOG "convert dtb to dts, filepath=${_DTB_FILEPATH}"

		update_tbcdtb ${_DTB_FILENAME}
	done
	CMD_LOG "Finish copy and parse dtbs"
	return 0
}

function generate_bsp_version_file()
{
	VERSION_R_PATH=${MY_BSP_HOME}/rootfs/etc/bsp_version
	VERSION_R2_PATH=${MY_BSP_HOME}/rootfs/etc/.bsp_version
	VERSION_PATH=${MY_BSP_HOME}/user_install/etc/bsp_version
	sudo touch ${VERSION_PATH}
	sudo chmod 777 ${VERSION_PATH}
	sudo cat>${VERSION_PATH}<<-EOF
	BSP Version Info
	---------------------------------------
	Product: ${MY_PRODUCT_NAME}
	Boardname: ${MY_MFI_BOARD_NAME}
	Image Version: ${MY_BSP_VERSION}
	BSP build time: `date +%Y%m%d-%H:%M:%S`
	EOF

	sudo cp -fpv ${VERSION_PATH} ${VERSION_R_PATH}
	sudo chmod 444 ${VERSION_R_PATH}
	sudo chown root:root ${VERSION_R_PATH}

	sudo cp -fpv ${VERSION_PATH} ${VERSION_R2_PATH}
	sudo chmod 444 ${VERSION_R2_PATH}
	sudo chown root:root ${VERSION_R2_PATH}
}

CAM_DTS_PATH="${MY_SOURCE_HOME}/hardware/nvidia/t23x/nv-public/nv-platform/camera-gmsl.dtsi"

CAMERA_DTBS_DIRPATH=${MY_BSP_HOME}/kernel/dtb/camera_dtbs
function prepare_build_camera_dtbs()
{
	sed -i "s/#define GMSL_CAMERA_TYPE_[^ ]*/#define GMSL_CAMERA_TYPE_DEFAULT/g" ${CAM_DTS_PATH}
}
function build_camera_dtbs()
{
	_CAMERA_NVBUILD_ARGS="${_NVBUILD_ARGS} -K -M"
	rm -rf ${CAMERA_DTBS_DIRPATH}/*
	mkdir -p ${CAMERA_DTBS_DIRPATH}

	for camera_name in ${MY_GMSL_CAMERA_SUPPORT_LIST}; do
		echo "found camera_name=${camera_name}"
		sed -i "s/#define GMSL_CAMERA_TYPE_[^ ]*/#define ${camera_name}/g" ${CAM_DTS_PATH}
		echo "Current GMSL_CAMERA_TYPE_=`cat ${CAM_DTS_PATH}|grep "#define GMSL_CAMERA_TYPE_"`"

		bash ./my_nvbuild.sh ${_CAMERA_NVBUILD_ARGS} >/dev/null
		CMD_LOG "nvbuild build camera dtbs, cmd=./my_nvbuild.sh ${_CAMERA_NVBUILD_ARGS}"
		copy_and_parse_dtbs
		CMD_LOG "copy_and_parse_dtbs"

		CAMERA_DTB_DIR=${CAMERA_DTBS_DIRPATH}/${camera_name}
		mkdir -p ${CAMERA_DTB_DIR}
		for dtb_name in ${MY_DTB_FILES_PATH}; do
			cp -vf ${MY_BSP_HOME}/kernel/dtb/${dtb_name} "${CAMERA_DTB_DIR}/kernel_${dtb_name}"
			fdtdump "${CAMERA_DTB_DIR}/kernel_${dtb_name}" 2>/dev/null |grep GMSL_CAMERA_TYPE
		done
	done
	sed -i "s/#define GMSL_CAMERA_TYPE_[^ ]*/#define GMSL_CAMERA_TYPE_DEFAULT/g" ${CAM_DTS_PATH}

	bash ./my_nvbuild.sh ${_NVBUILD_ARGS}
	CMD_LOG "nvbuild build, cmd=./my_nvbuild.sh ${_NVBUILD_ARGS}"

}

## Stub generic_rt_build.sh so my_nvbuild.sh / my_kernel_build.sh do not undo linkhou_rt_build.sh
function install_generic_rt_stub()
{
	if [ ! -f "${MY_SOURCE_HOME}/generic_rt_build.sh.linkhou_bak" ]; then
		cp -a "${MY_SOURCE_HOME}/generic_rt_build.sh" "${MY_SOURCE_HOME}/generic_rt_build.sh.linkhou_bak"
	fi
	cat > "${MY_SOURCE_HOME}/generic_rt_build.sh" << 'STUB'
#!/bin/bash
# Temporary stub installed by linkhou_build_all.sh — RT is managed by linkhou_rt_build.sh
echo "[linkhou] skip generic_rt_build.sh args=[$*] (handled by linkhou_rt_build.sh)"
exit 0
STUB
	chmod +x "${MY_SOURCE_HOME}/generic_rt_build.sh"
	LOG "installed generic_rt_build.sh stub"
}

function restore_generic_rt()
{
	if [ -f "${MY_SOURCE_HOME}/generic_rt_build.sh.linkhou_bak" ]; then
		mv -f "${MY_SOURCE_HOME}/generic_rt_build.sh.linkhou_bak" "${MY_SOURCE_HOME}/generic_rt_build.sh"
		LOG "restored generic_rt_build.sh"
	fi
}
trap restore_generic_rt EXIT

## ------main code------
LOG "$0: input params=[$@]"
parse_input_param "$@"

if [ "${RESET_SUDO}" == "1" ]; then
	sudo -K
fi
sudo echo "$0: running.. Prepare Build $MY_BOARD_NAME"
CMD_LOG "input sudo password"

if [ "${PREPARE_INSTALL}" == "1" ]; then
	sudo apt install -y git-core build-essential bc gcc make bison flex libncurses-dev libelf-dev libssl-dev
	sudo ./tools/l4t_flash_prerequisites.sh
fi

sudo echo "$0: running.. Start Build $MY_BOARD_NAME"
LOG "$0: running.. Start Build $MY_BOARD_NAME"
LOG "MY_IS_BUILD_RT_KERNEL=${MY_IS_BUILD_RT_KERNEL} ENABLE_RT=${ENABLE_RT}"

if [ ! -d "${MY_LIBC_DIR}" ]; then
	echo "${TAG}: libs ${MY_LIBC_DIR} not exisit! "
	exit 1
fi

LOG "INSTALL_MOD_PATH=$INSTALL_MOD_PATH"
LOG `ls -l nvidia-oot/drivers/net/ethernet/nvidia/nvethernet/nvethernetrm`

if [ "${CLEAN_BUILD}" == "1" ]; then
	sudo rm -rf ${MY_SOURCE_HOME}/kernel_output.last
	[ -d ${MY_SOURCE_HOME}/kernel_output ] && sudo mv -fv ${MY_SOURCE_HOME}/kernel_output ${MY_SOURCE_HOME}/kernel_output.last || true
	CMD_LOG "move kernel_output to kernel_output.last"

	sudo rm -rf ${MY_BSP_HOME}/rootfs.last
	[ -d ${MY_BSP_HOME}/rootfs ] && sudo mv -fv ${MY_BSP_HOME}/rootfs ${MY_BSP_HOME}/rootfs.last || true
	CMD_LOG "move rootfs to rootfs.last"
fi

if [ ! -d kernel_output ]; then
	mkdir kernel_output
fi

install_rootfs
CMD_LOG "install rootfs"

## 临时修改，开启nvpower.service会导致内核恐慌,后续排查后取消
sudo rm -f ${MY_BSP_HOME}/rootfs/etc/systemd/system/nvpower.service

## Apply / revert RT patches + defconfig via linkhou (before MY_ADD_KCONFIGS / nvbuild)
bash ./linkhou_rt_build.sh
CMD_LOG "linkhou_rt_build.sh (MY_IS_BUILD_RT_KERNEL=${MY_IS_BUILD_RT_KERNEL})"

install_generic_rt_stub
CMD_LOG "install_generic_rt_stub"

if [ "${MY_ADD_KCONFIGS}" != "" ]; then
	./kernel/${KERNEL_SRC_DIR}/scripts/config --file "./kernel/${KERNEL_SRC_DIR}/arch/arm64/configs/defconfig" ${MY_ADD_KCONFIGS}
	CMD_LOG "set Kernel configs=${MY_ADD_KCONFIGS}"
fi

_NVBUILD_ARGS="-o kernel_output"
if [ "${BUILD_DTB_ONLY}" == "1" ]; then
	_NVBUILD_ARGS="${_NVBUILD_ARGS} -K -M"
fi
_MY_KERNEL_BUILD_ARGS=""
if [ "${ENABLE_RT}" == "1" ]; then
	_NVBUILD_ARGS="${_NVBUILD_ARGS} -r"
	_MY_KERNEL_BUILD_ARGS="${_MY_KERNEL_BUILD_ARGS} -r"
	CMD_LOG "nvbuild build with RT (-r / IGNORE_PREEMPT_RT_PRESENCE)"
else
	LOG "nvbuild build without RT (non-PREEMPT_RT defconfig)"
fi

prepare_build_camera_dtbs

MY_DTB_SUPPORT_LIST="
tegra234-p3737-0000+p3701-0005-nv.dtb
tegra234-p3737-0000+p3701-0004-nv.dtb
"
bash ./my_nvbuild.sh ${_NVBUILD_ARGS}
CMD_LOG "nvbuild build, cmd=./my_nvbuild.sh ${_NVBUILD_ARGS}"

build_camera_dtbs

if [ "${BUILD_DTB_ONLY}" == "1" ]; then
	copy_and_parse_dtbs
	CMD_LOG "copy_and_parse_dtbs"

	LOG "$0: only build dtbs, done"
	LOG "$0: finish."
	PRINT_END_LOG ${_LAST_RET}
	exit 0
fi

./nvbuild.sh -i -o kernel_output
CMD_LOG "nvbuild install"

copy_and_parse_dtbs
CMD_LOG "copy_and_parse_dtbs"

cd ${MY_BSP_HOME}
sudo rm -f rootfs/dev/random
sudo rm -f rootfs/dev/urandom
sudo ./apply_binaries.sh --openrm
CMD_LOG "./apply_binaries.sh --openrm"

cd ${MY_SOURCE_HOME}
./my_kernel_build.sh ${_MY_KERNEL_BUILD_ARGS}
CMD_LOG "my_kernel_build.sh ${_MY_KERNEL_BUILD_ARGS}"

cd ${MY_SOURCE_HOME}
for BUILD_SH in `ls ${MY_SOURCE_HOME}/user_build_kmod/*sh`; do
	eval ${BUILD_SH}
	CMD_LOG "build user kmod ${BUILD_SH}"
done

if [ "${MY_CREATE_DEFAULT_USER}" == "1" ]; then
	cd ${MY_BSP_HOME}

	L4T_DEFAULT_USER_VAR=""
	if [ "${MY_CREATE_DEFAULT_USER_AUTOLOGIN}" == "1" ]; then
		L4T_DEFAULT_USER_VAR+=" --autologin"
	fi

	if [ "${MY_DEVICE_ACCOUNT_UID}" != "" ]; then
		USER_ID_STR="--uid ${MY_DEVICE_ACCOUNT_UID}"
	else
		USER_ID_STR=""
	fi

	sudo ./tools/l4t_create_default_user.sh -u ${MY_DEVICE_ACCOUNT_USERNAME} ${USER_ID_STR} -p ${MY_DEVICE_ACCOUNT_PASSWD} \
		--hostname ${MY_HOST_NAME:-ubuntu} --accept-license ${L4T_DEFAULT_USER_VAR};
	CMD_LOG "l4t_create_default_user ${MY_DEVICE_ACCOUNT_USERNAME} ${MY_DEVICE_ACCOUNT_PASSWD}, L4T_DEFAULT_USER_VAR=${L4T_DEFAULT_USER_VAR}"
fi

cd ${MY_BSP_HOME}
sudo ./user_install.sh
CMD_LOG "user_install.sh"

sudo tools/l4t_update_initrd.sh
CMD_LOG "l4t_update_initrd"

generate_bsp_version_file
CMD_LOG "generate bsp version file"


LOG "$0: finish."
PRINT_END_LOG ${_LAST_RET}
