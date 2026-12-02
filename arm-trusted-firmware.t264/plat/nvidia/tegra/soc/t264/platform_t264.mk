#
# Copyright (c) 2022-2025, NVIDIA Corporation. All rights reserved.
#
# SPDX-License-Identifier: BSD-3-Clause
#

ENABLE_SC7_MEM_DIGEST			:= 1
$(eval $(call add_define,ENABLE_SC7_MEM_DIGEST))

ENABLE_FSI_ERROR_REPORTING		:= 1
$(eval $(call add_define,ENABLE_FSI_ERROR_REPORTING))

DRAM_PATROLLING_SUPPORT			:= 1
$(eval $(call add_define,DRAM_PATROLLING_SUPPORT))

ENABLE_TEGRA_TRNG_POOL			:= 1
$(eval $(call add_define,ENABLE_TEGRA_TRNG_POOL))

RESET_TO_BL31				:= 1

COLD_BOOT_SINGLE_CPU			:= 1

# Enable harden-sls for SPECTRE SLS CVE-2020-13844 vulnerability.
HARDEN_SLS				:= 1

# platform settings
PLAT_BL31_BASE				:= 0xff40000
$(eval $(call add_define,PLAT_BL31_BASE))

PLATFORM_SOCKET_COUNT			:= 2
$(eval $(call add_define,PLATFORM_SOCKET_COUNT))

PLATFORM_CLUSTER_COUNT			:= 16
$(eval $(call add_define,PLATFORM_CLUSTER_COUNT))

PLATFORM_MAX_CPUS_PER_CLUSTER		:= 1
$(eval $(call add_define,PLATFORM_MAX_CPUS_PER_CLUSTER))

MAX_XLAT_TABLES				:= 75
$(eval $(call add_define,MAX_XLAT_TABLES))

MAX_MMAP_REGIONS			:= 80
$(eval $(call add_define,MAX_MMAP_REGIONS))

ENABLE_TEGRA_SMMU_PER_ERROR_INJECTION	?= 0
$(eval $(call add_define,ENABLE_TEGRA_SMMU_PER_ERROR_INJECTION))

# Enable workarounds for selected Neoverse-Poseidon errata
NEOVERSE_POSEIDON_H_INC			:= 1
$(eval $(call add_define, NEOVERSE_POSEIDON_H_INC))

# watchdog timer
ENABLE_WDT				:= 1
$(eval $(call add_define,ENABLE_WDT))

# Enable TSC CLK GLITCH WAR for T264
# Disabling for 7.0.4.0 release
# Bug 5384953
ENABLE_TSC_CLK_GLITCH_WAR		:= 0
$(eval $(call add_define,ENABLE_TSC_CLK_GLITCH_WAR))

# Flag to apply erratum 2970647 during CPU reset.
ERRATA_POSEIDON_2970647	:= 1

DYNAMIC_WORKAROUND_CVE_2018_3639	:= 1

CTX_INCLUDE_AARCH32_REGS		:= 0

HW_ASSISTED_COHERENCY			:= 1

ENABLE_SPE_FOR_LOWER_ELS		:= 1

ENABLE_BRBE_FOR_NS			:= 1

# Flag to apply erratum 3090385 workaround during reset.
ERRATA_POSEIDON_3090385			:= 1

# Flag to apply erratum 3604867 workaround during reset.
ERRATA_POSEIDON_3604867			:= 1

# Flag to apply erratum 3734562 workaround during reset.
ERRATA_POSEIDON_3734562			:= 1

# Flag to apply erratum 3864536 workaround during reset.
ERRATA_POSEIDON_3864536			:= 1

# Enable RAS support
RAS_EXTENSION				:= 1
HANDLE_EA_EL3_FIRST_NS			:= 1
ifeq (${RAS_EXTENSION},1)
	RAS_ERROR_INJECTION     	:= $(DEBUG)
$(eval $(call add_define,RAS_ERROR_INJECTION))
endif
GIC700_FMU_RAS_HANDLING 		:= 1
$(eval $(call add_define,GIC700_FMU_RAS_HANDLING))

# Enable non-secure access for trace registers
ENABLE_SYS_REG_TRACE_FOR_NS		:= 1

# Enable trace filter control for NS
ENABLE_TRF_FOR_NS			:= 1

# ENable trace buffer control for NS
ENABLE_TRBE_FOR_NS			:= 1

# Enable SDEI support
SDEI_SUPPORT				:= $(DEBUG)

# enable GICv4 support
GIC_ENABLE_V4_EXTN			:= 1
GIC_EXT_INTID				:= 1

GICV4_SUPPORT_GIC700_FMU		:= 1
$(eval $(call add_define, GICV4_SUPPORT_GIC700_FMU))

# enable Activity Monitor Unit
ENABLE_AMU				:= 1

# Enable SVE for Secure World
ENABLE_SVE_FOR_SWD			:= 1

# Position independent executable
ENABLE_PIE				:= 0

HANDLE_EA_EL3_FIRST			:= 1

# Enable MPAM for lower exceptions
ENABLE_MPAM_FOR_LOWER_ELS		:= 1

# Enable HCRX access from lower exceptions
ENABLE_FEAT_HCX				:= 1

CTX_INCLUDE_PAUTH_REGS			:= 1

ENABLE_DRAM_AUTH			:= 1
$(eval $(call add_define,ENABLE_DRAM_AUTH))

ENABLE_OESP_NOTIFICATION_SUPPORT	:= 1
$(eval $(call add_define,ENABLE_OESP_NOTIFICATION_SUPPORT))

# Flag to apply erratum 3312417 workaround during reset.
ERRATA_POSEIDON_3312417			:= 1

# Platform specific defines
TEGRA264_ENABLE_FAKE_SYSTEM_SUSPEND	:= 0
$(eval $(call add_define,TEGRA264_ENABLE_FAKE_SYSTEM_SUSPEND))

# Enable store-atomic to perform a near fill request
ENABLE_ATOMIC_STORE_NEAR		:= 1
$(eval $(call add_define,ENABLE_ATOMIC_STORE_NEAR))

# Enable boot profiler for release build
ENABLE_TEGRA_BOOT_PROFILER 		:= 1
$(eval $(call add_define,ENABLE_TEGRA_BOOT_PROFILER))

# include common makefiles
include plat/nvidia/tegra/common/tegra_common.mk

# platform files
PLAT_INCLUDES		+=	-Iplat/nvidia/tegra/include/t264	\
				-I${SOC_DIR}/drivers/include		\
				-Iinclude/lib/				\
				-Ilib/

BL31_SOURCES		+=	${TEGRA_GICv3_SOURCES}			\
				drivers/arm/gic/v3/gic600_multichip.c	\
				drivers/arm/dsu/ppu.c			\
				drivers/arm/pl011/aarch64/pl011_console.S \
				lib/cpus/aarch64/neoverse_poseidon.S 	\
				${TEGRA_DRIVERS}/bpmp_ipc/intf.c	\
				${TEGRA_DRIVERS}/bpmp_ipc/ivc.c		\
				${TEGRA_DRIVERS}/memctrl/memctrl_v2.c	\
				${TEGRA_DRIVERS}/psc/psc_mailbox.c	\
				$(SOC_DIR)/drivers/slc/slc_ctrl.c	\
				$(SOC_DIR)/drivers/tsc/tsc_sync.c	\
				${SOC_DIR}/plat_memctrl.c		\
				${SOC_DIR}/plat_psci_handlers.c		\
				${SOC_DIR}/plat_setup.c			\
				${SOC_DIR}/plat_secondary.c		\
				${SOC_DIR}/plat_sip_calls.c		\
				${SOC_DIR}/plat_timer.c			\
				${SOC_DIR}/plat_error_report.c		\
				${SOC_DIR}/plat_fiq_handler.c		\
				${SOC_DIR}/plat_shutdown.c		\
				$(SOC_DIR)/../../common/utc_console.S

ifeq ($(ENABLE_FSI_ERROR_REPORTING), 1)
BL31_SOURCES		+=	${TEGRA_DRIVERS}/fsi_sivc/sivc.c        \
				${TEGRA_DRIVERS}/fsi_sivc/tegra_sivc.c
endif

ifeq ($(ENABLE_TEGRA_RIST), 1)
BL31_SOURCES		+=	$(SOC_DIR)/drivers/rist/rist_ctrl.c	\
				$(SOC_DIR)/drivers/rist/rist_tid.c	\
				$(SOC_DIR)/plat_rist.c
endif

ifeq ($(RAS_EXTENSION), 1)
BL31_SOURCES		+=	lib/extensions/ras/ras_common.c	\
				lib/extensions/ras/std_err_record.c \
                                ${SOC_DIR}/plat_ras.c
endif

# include device tree helper library to parse the BL31 manifest
include lib/libfdt/libfdt.mk
BL31_SOURCES		+=	common/fdt_wrappers.c		\
				${LIBFDT_SRCS}

# SPM dispatcher
ifeq (${SPD},spmd)
BL31_SOURCES		+=	plat/common/plat_spmd_manifest.c
endif

ifeq ($(ENABLE_DRAM_AUTH), 1)
BL31_SOURCES		+=	${SOC_DIR}/plat_dram_auth.c
endif

# TRNG pool
ifeq (${ENABLE_TEGRA_TRNG_POOL},1)
BL31_SOURCES		+=	${SOC_DIR}/plat_trng_pool.c
endif

ifneq ($(ENABLE_STACK_PROTECTOR), 0)
BL31_SOURCES		+=	${SOC_DIR}/plat_stack_protector.c
endif

# watchdog timer
ifeq ($(ENABLE_WDT), 1)
BL31_SOURCES		+=	${TEGRA_DRIVERS}/watchdog/wdt.c
endif

ifeq ($(ENABLE_SC7_MEM_DIGEST), 1)
BL31_SOURCES		+=	$(SOC_DIR)/drivers/se/se.c	\
				${SOC_DIR}/plat_trampoline.S
endif

# Pointer Authentication
ifeq (${ENABLE_PAUTH},1)
BL31_SOURCES		+=	plat/nvidia/tegra/common/tegra_pauth.c	\
				lib/extensions/pauth/pauth_helpers.S
endif
