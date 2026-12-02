#!/bin/bash
TAG="my_kernel_build: "

## ------env init export------
export MY_SOURCE_HOME="$(dirname "$(readlink -f "${0}")")"

export MY_PROJECT_HOME=`realpath ${MY_SOURCE_HOME}/../../`
export MY_BSP_HOME=`realpath ${MY_SOURCE_HOME}/../`

export MY_LIBC_DIR=${MY_PROJECT_HOME}/.lib/x-tools/aarch64-none-linux-gnu
export CROSS_COMPILE_AARCH64_PATH=${MY_LIBC_DIR}/
export CROSS_COMPILE_AARCH64=${MY_LIBC_DIR}/bin/aarch64-none-linux-gnu-
export CROSS_COMPILE=${MY_LIBC_DIR}/bin/aarch64-none-linux-gnu-

export INSTALL_MOD_PATH=${MY_BSP_HOME}/rootfs/
source ${MY_BSP_HOME}/my_bsp.conf
export KERNEL_HEADERS=${MY_BSP_HOME}/source/kernel_output/kernel/${KERNEL_SRC_DIR}
ENABLE_RT=${MY_IS_BUILD_RT_KERNEL}

export WORK_DIR=${MY_PROJECT_HOME}

cd ${MY_SOURCE_HOME}

if [ ! -d kernel_output/ ]; then
	echo "Error: Not found kernel_output dir, exit!"
	exit 1
fi

KERNEL_DEF_CONFIG="defconfig"
source_dir="kernel/${KERNEL_SRC_DIR}/"
# Disable RT if it is enabled previously
if [ "$ENABLE_RT" -eq 0 ] && grep -q "CONFIG_PREEMPT_RT=y" "${source_dir}/arch/arm64/configs/${KERNEL_DEF_CONFIG}"; then
	./generic_rt_build.sh "disable"
fi
# Enable RT
if [ "$ENABLE_RT" -eq 1 ]; then
	./generic_rt_build.sh "enable"
fi

## Sync codes
echo "${TAG}sync source, pwd=`pwd`"
for file in `ls kernel_output/`; do
	if [ ! -d "$file" ]; then
		echo "do sync $file, but $file is not exist, ignore!"
		continue
	fi
	echo "do sync $file, rsync -a $file kernel_output/"
	rsync -a $file kernel_output/
done

## Build Kernel
### rsync -a "kernel/${KERNEL_SRC_DIR}" "${KERNEL_OUT_DIR}/kernel/"
cd ${WORK_DIR}/Linux_for_Tegra/source/kernel_output/
make -C kernel V=s
sudo -E make install -C kernel
echo "${TAG}cp Image, pwd=`pwd`"
cp -v kernel/${KERNEL_SRC_DIR}/arch/arm64/boot/Image ${WORK_DIR}/Linux_for_Tegra/kernel/Image

## Build the Nvidia Out-of-Tree Kernel Modules
### rsync -a "${list}" "${KERNEL_OUT_DIR}"
cd ${WORK_DIR}/Linux_for_Tegra/source/kernel_output/
make modules V=s
sudo -E make modules_install
cd ${WORK_DIR}/Linux_for_Tegra
sudo ./tools/l4t_update_initrd.sh

## Build DTB
cd ${WORK_DIR}/Linux_for_Tegra/source/kernel_output/
make dtbs

## jetpack6.2, jetpack7.0
if [ -d devicetree/generic-dtbs/ ]; then
	echo "$0: copy devicetree dtbs, ${MY_JETPACK_VERSION}"
	cp -v devicetree/generic-dtbs/* ${WORK_DIR}/Linux_for_Tegra/kernel/dtb/
fi

echo "$0: done"
