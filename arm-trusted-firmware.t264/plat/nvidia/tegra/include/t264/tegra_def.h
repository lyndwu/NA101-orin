/*
 * Copyright (c) 2022-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef __TEGRA_DEF_H__
#define __TEGRA_DEF_H__

#include <lib/utils_def.h>

/*******************************************************************************
 * Platform BL31 specific defines.
 ******************************************************************************/
#define BL31_SIZE			U(0xC0000)

/* Platform power domain constants*/
#define PLAT_MAX_PWR_LVL		MPIDR_AFFLVL2

#define PLATFORM_CORE_COUNT		(U(PLATFORM_CLUSTER_COUNT) * \
					 U(PLATFORM_MAX_CPUS_PER_CLUSTER) * \
					 U(PLATFORM_SOCKET_COUNT))

#define PLAT_NUM_PWR_DOMAINS		(PLATFORM_CORE_COUNT + \
					 (U(PLATFORM_CLUSTER_COUNT) * \
					  U(PLATFORM_SOCKET_COUNT)) + \
					 U(PLATFORM_SOCKET_COUNT) + \
					 U(1))

#define PLATFORM_MAX_CPUS_PER_SOCKET	(U(PLATFORM_CLUSTER_COUNT) * \
					 U(PLATFORM_MAX_CPUS_PER_CLUSTER))

/* Number of GICR frames */
#define PLATFORM_GICR_FRAME_COUNT	PLATFORM_CORE_COUNT

 /* Tegra CORE, CLUSTER and SOCKET affinity values */
#define TEGRA_CORE_AFFINITY		MPIDR_AFF1_SHIFT
#define TEGRA_CLUSTER_AFFINITY		MPIDR_AFF2_SHIFT
#define TEGRA_SOCKET_AFFINITY		MPIDR_AFF3_SHIFT

/*******************************************************************************
 * Remote chip address offset (1TB per chip)
 ******************************************************************************/
#define TEGRA_REMOTE_CHIP_MEM_OFFSET(n)	((ULL(1) << 40) * (n))

/*******************************************************************************
 * Chip specific page table and MMU setup constants
 ******************************************************************************/
#define PLAT_PHY_ADDR_SPACE_SIZE	(ULL(1) << 48)
#define PLAT_VIRT_ADDR_SPACE_SIZE	(ULL(1) << 48)

/*******************************************************************************
 * These values are used by the PSCI implementation during the `CPU_SUSPEND`
 * and `SYSTEM_SUSPEND` calls as the `state-id` field in the 'power state'
 * parameter.
 ******************************************************************************/
#define PSTATE_ID_CORE_POWERDN		U(7)
#define PSTATE_ID_SOC_POWERDN		U(2)

/*******************************************************************************
 * Platform power states (used by PSCI framework)
 *
 * - PLAT_MAX_RET_STATE should be less than lowest PSTATE_ID
 * - PLAT_MAX_OFF_STATE should be greater than the highest PSTATE_ID
 ******************************************************************************/
#define PLAT_MAX_RET_STATE		U(1)
#define PLAT_MAX_OFF_STATE		U(8)

/*******************************************************************************
 * Secure IRQ definitions
 ******************************************************************************/
#define TEGRA264_SGI_15_IRQ		U(15)
#define TEGRA264_SGI_14_IRQ		U(14)

/*******************************************************************************
 * Tegra Miscellanous register constants
 ******************************************************************************/
#define TEGRA_MISC_BASE			U(0x00100000)

/*******************************************************************************
 * Tegra Time Keeping Element register constants
 ******************************************************************************/
#define TEGRA_TOP_TKE_BASE		ULL(0x08000000)

/* Watchdog Timer registers */
#define TEGRA_TOP_TKE_WDT0_BASE		ULL(0x08110000)

/* Watchdog Timer parameters
 * WDT period is tsc_period * 2^tsc_bit * num_timer_periods.
 * By experiment, T264 has TSC running at about 1GHz, tsc_period = 1ns,
 * so WDT period = 2s, and the system will reset at 5th expiry (10s).
 */
#define WDT_TSC_BIT			U(24)
#define WDT_NUM_TIMER_PERIODS		U(128)

#define HARDWARE_REVISION_OFFSET	U(0x4)
#define MISCREG_EMU_REVID		U(0x3160)
#define  BOARD_MASK_BITS		U(0xFF)
#define  BOARD_SHIFT_BITS		U(24)

/*******************************************************************************
 * Tegra Memory Controller constants
 ******************************************************************************/
#define TEGRA_MC_BASE			U(0x8108020000)
#define TEGRA_MC_LIMIT			U(0x810803FFFF)
#define MCF_SOCKET_STATUS_PAGE_OFFSET	U(0xC000)
#define MCF_SOCKET_STATUS		U(0xCF08)
#define TEGRA_MSS_GPU_HUB_BASE		U(0x810C49F000)
#define MSS_C2C_LOOPBACK_MODE		U(0x18)

/* General Security Carveout (full) register offsets: GSC1 - GSC31 */
#define MC_GSC_STRIDE			U(0x00a0)
#define MC_GSC_BOM			U(0xa004)
#define MC_GSC_BOM_HI			U(0xa008)
#define MC_GSC_CFG0			U(0xa000)
#define MC_GSC_CFG1			U(0xa010)
#define MC_GSC_SIZE_128KB		U(0xa00c)
#define MC_GSC_CLIENT_ACCESS0		U(0xa020)
#define MC_GSC_CLIENT_ACCESS1		U(0xa024)
#define MC_GSC_CLIENT_ACCESS2		U(0xa028)
#define MC_GSC_CLIENT_ACCESS3		U(0xa02c)
#define MC_GSC_CLIENT_ACCESS4		U(0xa030)
#define MC_GSC_CLIENT_ACCESS5		U(0xa034)
#define MC_GSC_CLIENT_ACCESS6		U(0xa038)
#define MC_GSC_CLIENT_ACCESS7		U(0xa03c)
#define MC_GSC_CLIENT_ACCESS8		U(0xa040)
#define MC_GSC_CLIENT_ACCESS9		U(0xa044)
#define MC_GSC_CLIENT_ACCESS10		U(0xa048)
#define MC_GSC_CLIENT_ACCESS11		U(0xa04c)
#define MC_GSC_CLIENT_ACCESS12		U(0xa050)
#define MC_GSC_CLIENT_ACCESS13		U(0xa054)
#define MC_GSC_CLIENT_ACCESS14		U(0xa058)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS0		U(0xa060)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS1		U(0xa064)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS2		U(0xa068)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS3		U(0xa06c)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS4		U(0xa070)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS5		U(0xa074)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS6		U(0xa078)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS7		U(0xa07c)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS8		U(0xa080)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS9		U(0xa084)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS10		U(0xa088)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS11		U(0xa08c)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS12		U(0xa090)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS13		U(0xa094)
#define MC_GSC_CLIENT_FORCE_INTERNAL_ACCESS14		U(0xa098)

/* General Security Carveout Lite register offsets: GSC LITE32 - GSC LITE42 */
#define MC_GSC_LITE_STRIDE		U(0x0060)
#define MC_GSC_LITE_BOM			U(0xb404)
#define MC_GSC_LITE_BOM_HI		U(0xb408)
#define MC_GSC_LITE_CFG0		U(0xb400)
#define MC_GSC_LITE_CFG1		U(0xb410)
#define MC_GSC_LITE_SIZE_128KB		U(0xb40c)
#define MC_GSC_LITE_CLIENT_ACCESS0		U(0xb420)
#define MC_GSC_LITE_CLIENT_ACCESS1		U(0xb424)
#define MC_GSC_LITE_CLIENT_ACCESS2		U(0xb428)
#define MC_GSC_LITE_CLIENT_ACCESS3		U(0xb42c)
#define MC_GSC_LITE_CLIENT_ACCESS4		U(0xb430)
#define MC_GSC_LITE_CLIENT_ACCESS5		U(0xb434)
#define MC_GSC_LITE_CLIENT_ACCESS6		U(0xb438)
#define MC_GSC_LITE_CLIENT_ACCESS7		U(0xb43c)
#define MC_GSC_LITE_CLIENT_ACCESS8		U(0xb440)
#define MC_GSC_LITE_CLIENT_ACCESS9		U(0xb444)
#define MC_GSC_LITE_CLIENT_ACCESS10		U(0xb448)
#define MC_GSC_LITE_CLIENT_ACCESS11		U(0xb44c)
#define MC_GSC_LITE_CLIENT_ACCESS12		U(0xb450)
#define MC_GSC_LITE_CLIENT_ACCESS13		U(0xb454)
#define MC_GSC_LITE_CLIENT_ACCESS14		U(0xb458)

/* General Security Carveout register macros */
#define MC_GSC_CONFIG_REGS_SIZE		U(0x40)
#define MC_GSC_ENABLE_TZ_LOCK_BIT	BIT(0)
#define MC_GSC_ENABLE_LOCK_BIT		BIT(1)
#define MC_GSC_SIZE_RANGE_4KB_SHIFT	U(27)
#define MC_GSC_BASE_HI_MASK		U(3)

/* GSC register containing base address for ATF/BPMP-FW IVC channel */
#define MC_GSC18_BOM_LO			U(0xAAA4)
#define MC_GSC18_BOM_HI			U(0xAAA8)

/* Video Memory carveout configuration registers */
#define MC_VIDEO_PROTECT_BASE_HI	U(0x978)
#define MC_VIDEO_PROTECT_BASE_LO	U(0x648)
#define MC_VIDEO_PROTECT_SIZE_MB	U(0x64c)
#define MC_VIDEO_PROTECT_REG_CTRL	U(0x650)
#define MC_VIDEO_PROTECT_WRITE_ACCESS_ENABLED	U(3)

/*
 * Carveout (MC_SECURITY_CARVEOUT24) registers used to clear the
 * non-overlapping Video memory region
 */
#define MC_VIDEO_PROTECT_CLEAR_CFG	U(0x25A0)
#define MC_VIDEO_PROTECT_CLEAR_BASE_LO	U(0x25A4)
#define MC_VIDEO_PROTECT_CLEAR_BASE_HI	U(0x25A8)
#define MC_VIDEO_PROTECT_CLEAR_SIZE	U(0x25AC)
#define MC_VIDEO_PROTECT_CLEAR_ACCESS_CFG0	U(0x25B0)

/* Interworld IVC carveout (MC_SECURITY_CARVEOUT28) registers */
#define MC_INTERWORLD_IVC_BASE_LO	U(0xB0E4)
#define MC_INTERWORLD_IVC_BASE_HI	U(0xB0E8)
#define MC_INTERWORLD_IVC_BASE_SIZE	U(0xB0EC)

/* FSI carveout (MC_SECURITY_CARVEOUT29) registers */
#define MC_SECURITY_CARVEOUT29_BOM_LO		U(0xB184)
#define MC_SECURITY_CARVEOUT29_BOM_HI		U(0xB188)

/* FSI-ATF SIVC carveout (MC_SECURITY_CARVEOUTLITE34) registers */
#define MC_FSI_CARVEOUT_SIZE            	U(0xB4CC)

/* GSC careveout lite34 */
#define MC_CCPLEX_FSI_IVC_BASE_LO      		U(0xB4C4)
#define MC_CCPLEX_FSI_IVC_BASE_HI       	U(0xB4C8)
#define MC_CCPLEX_FSI_IVC_SIZE          	U(0xB4CC)
#define MC_CCPLEX_FSI_IVC_SIZE_64K      	U(0x80000000)
#define MC_CCPLEX_FSI_IVC_ACCESS_CFG1   	U(0xB4D0)
#define MC_CCPLEX_FSI_IVC_ACCESS_ENABLED        U(0x2000080)

/* GSC carveout lite35 */
#define MC_SECURITY_CARVEOUT_LITE35_BOM_LO	U(0xB524)
#define MC_SECURITY_CARVEOUT_LITE35_BOM_HI	U(0xB528)

/*******************************************************************************
 * Tegra UART Controller constants
 ******************************************************************************/
#define TEGRA_UARTA_BASE		U(0x0C5F0000)
#define TEGRA_UARTB_BASE		U(0x0C640000)

/*******************************************************************************
 * Tegra Fuse Controller related constants
 ******************************************************************************/
#define TEGRA_FUSE_BASE			U(0x01000000)
#define OPT_SUBREVISION			U(0x248)
#define SUBREVISION_MASK		U(0xF)
#define OPT_UCF_CLUSTER_DISABLE		U(0x314)
#define OPT_UCF_CLUSTER_BIG_CFG_MASK	U(0x3FFF)
#define OPT_UCF_CLUSTER_SMALL_CFG_MASK	U(0xFF)
#define OPT_RIST_INFIELD_DISABLE	U(0x00013550)
#define OPT_RIST_PERMANENT_DISABLE	U(0x0001354C)
#define OPT_PRODUCTION			U(0x100)
#define OPT_RIST_SELECT_BCA_KEY		U(0x558)
#define OPT_MSS_DISABLE			U(0x9C0)
#define OPT_MSS_DISABLE_MASK		U(0xF)

/*******************************************************************************
 * Tegra HSP doorbell #0 constants
 ******************************************************************************/
#define TEGRA_HSP_DBELL_BASE		U(0x088B0000)
#define  HSP_DBELL_1_ENABLE		U(0x1004)
#define  HSP_DBELL_3_TRIGGER		U(0x3000)
#define  HSP_DBELL_3_ENABLE		U(0x3004)

/*******************************************************************************
 * Tegra FSI mailbox constants
 ******************************************************************************/
#define FSI_HSP_TOP3_SM5_BASE           U(0x08D38000)
#define FSI_HSP_TOP3_SM7_BASE		U(0x08D48000)

#define TEGRA_ATF_FSI_MBOX_BASE		FSI_HSP_TOP3_SM7_BASE
#define TEGRA_ATF_FSI_REQ_BASE		FSI_HSP_TOP3_SM7_BASE
#define TEGRA_ATF_FSI_RSP_BASE		FSI_HSP_TOP3_SM5_BASE
#define FSI_HSP_MBOX_TYPE1_TAG_OFFSET	U(0x40)
#define FSI_HSP_MBOX_TYPE1_DATA_OFFSET	U(0x48)

#define GRANT_FSI_ACCESS_TO_HSS		true
#define REVOKE_FSI_ACCESS_TO_HSS	false

/*******************************************************************************
 * TSC sysctr constants
 ******************************************************************************/
#define TEGRA_TSC_SYSCTR_BASE		U(0x0C200000)
#define TEGRA_TSC_SYSCTR_SIZE		U(0x1000)

/*******************************************************************************
 * Tegra TSC constants
 ******************************************************************************/
#define TEGRA_TSC_BASE			U(0x0C230000)
#define TEGRA_TSC_SIZE			U(0x10000)

/*******************************************************************************
 * Tegra micro-seconds timer constants
 ******************************************************************************/
#define TEGRA_TMRUS_BASE		U(0x0C240000)
#define TEGRA_TMRUS_SIZE		U(0x10000)

/*******************************************************************************
 * Tegra RTC2 constants
 ******************************************************************************/
#define TEGRA_RTC2_BASE			U(0x0C2C0000)
#define TEGRA_RTC2_SIZE			U(0x1000)

/*******************************************************************************
 * Tegra TKE Top constants
 ******************************************************************************/
#define TEGRA_TKE_TOP_BASE		U(0x08000000)
#define TEGRA_TKE_TOP_SIZE		U(0x1000)
#define TKE_TOP_SHARED_0		U(0x0)
#define TKE_TOP_SHARED_1		U(0x4)

/*******************************************************************************
 * Tegra Power Mgmt Controller constants
 ******************************************************************************/
#define TEGRA_PMC_BASE			U(0x0C800000)
#define TEGRA_PMC_SIZE			U(0x1000)

/*******************************************************************************
 * Tegra scratch registers constants
 ******************************************************************************/
#define TEGRA_SCRATCH_BASE		U(0x0C980000)
#define  SCRATCH_SECURE_RAM_L0_19_0	U(0x0144)
#define  SCRATCH_SECURE_RAM_L2_37_0	U(0x048C)
#define  SCRATCH_SECURE_RAM_L2_38_0	U(0x0490)
#define  SCRATCH_SECURE_RAM_L2_39_0	U(0x0494)
#define  SCRATCH_SECURE_RAM_L2_40_0	U(0x0498)
#define  SCRATCH_SECURE_RAM_L2_41_0	U(0x049C)
#define  SCRATCH_SECURE_RAM_L2_42_0	U(0x04A0)
#define  SCRATCH_SECURE_RAM_L2_43_0	U(0x04A4)
#define  SCRATCH_SECURE_RAM_L2_44_0	U(0x04A8)
#define  SCRATCH_SECURE_RAM_L2_49_0	U(0x04BC)

#define  SCRATCH_RAM_L0_35_0		U(0x0184)
#define  SCRATCH_RAM_L0_36_0		U(0x0188)
#define  SCRATCH_RAM_L0_37_0		U(0x018C)
#define  SCRATCH_RAM_L0_38_0		U(0x0190)
#define  SCRATCH_RAM_L0_39_0		U(0x0194)
#define  SCRATCH_RAM_L0_40_0		U(0x0198)
#define  SCRATCH_RAM_L0_41_0		U(0x019C)
#define  SCRATCH_RAM_L0_42_0		U(0x01A0)
#define  SCRATCH_RAM_L0_43_0		U(0x01A4)
#define  SCRATCH_RAM_L0_44_0		U(0x01A8)
#define  SCRATCH_RAM_L0_45_0		U(0x01AC)
#define  SCRATCH_RAM_L0_46_0		U(0x01B0)
#define  SCRATCH_RAM_L0_47_0		U(0x01B4)

#define  SCRATCH_SECURE_RAM_L0_23_0	U(0x06D4)
#define  SCRATCH_SECURE_RAM_L0_24_0	U(0x06D8)

#define  SCRATCH_AOTZRAM_HASH_RESULT_0	SCRATCH_SECURE_RAM_L0_19_0

#define SCRATCH_BL31_PARAMS_LO_ADDR	SCRATCH_SECURE_RAM_L2_37_0
#define SCRATCH_BL31_PARAMS_HI_ADDR     SCRATCH_SECURE_RAM_L2_38_0
#define SCRATCH_BL31_PLAT_PARAMS_LO_ADDR SCRATCH_SECURE_RAM_L2_39_0
#define SCRATCH_BL31_PLAT_PARAMS_HI_ADDR SCRATCH_SECURE_RAM_L2_40_0
#define SCRATCH_RESET_VECTOR_LO         SCRATCH_SECURE_RAM_L2_41_0
#define SCRATCH_RESET_VECTOR_HI         SCRATCH_SECURE_RAM_L2_42_0
#define SCRATCH_MC_TABLE_ADDR_LO	SCRATCH_SECURE_RAM_L2_43_0
#define SCRATCH_MC_TABLE_ADDR_HI	SCRATCH_SECURE_RAM_L2_44_0
#define SCRATCH_OESP_FW_STATUS		SCRATCH_SECURE_RAM_L2_49_0

#define SCRATCH_ATF_BOOT_PROGRESS_CODE	SCRATCH_SECURE_RAM_L0_23_0
#define SCRATCH_ATF_ERROR_CODE		SCRATCH_SECURE_RAM_L0_24_0

/*******************************************************************************
 * Tegra CBB FIREWALL constants
 ******************************************************************************/
#define CBB_FIREWALL_MSS_HSS_CHANNEL0_BASE		ULL(0x8100c01300)
#define CBB_FIREWALL_MSS_HSS_CHANNEL_READ_CTL_0		U(0xa0)
#define CBB_FIREWALL_MSS_HSS_CHANNEL_READ_CTL_1		U(0xa4)
#define CBB_FIREWALL_MSS_HSS_CHANNEL_WRITE_CTL_0	U(0xa8)
#define CBB_FIREWALL_MSS_HSS_CHANNEL_WRITE_CTL_1	U(0xac)
#define CBB_FIREWALL_MSS_HSS_CHANNEL_CTL_0		U(0xb0)
#define CBB_FIREWALL_MSS_HSS_CHANNEL_FSI_ACCESS_SHIFT	U(31)

/*******************************************************************************
 * Tegra AON Fabric constants
 ******************************************************************************/
/* TEGRA_AON_FABRIC_FIREWALL_BASE is TEGRA_AON_FABRIC_FIREWALL_BASE + 0x14000 */
/* We only need access to the FIREWALL_2_ARF_0 registers */
#define TEGRA_AON_FABRIC_FIREWALL_BASE	U(0x0C714000)
#define AON_FIREWALL_2_ARF_0_WRITE_CTL	U(0x8)
#define WRITE_CTL_MSTRID_TZ_BIT		BIT_32(0)
#define WRITE_CTL_MSTRID_BPMP_FW_BIT	BIT_32(3)
#define AON_FIREWALL_2_ARF_0_CTL	U(0x10)
#define ARF_CTL_OWNER_BPMP_FW		U(3)

/*******************************************************************************
 * MMCRAB CREG constants for per core frequency requests
 ******************************************************************************/
#define TEGRA_MMCRAB_PER_CORE_FREQ_REQ	U(0x8130040000)
#define PAIR_STRIDE 			U(0x10000)
#define PSN_STRIDE 			U(0x400000)
#define CORE_TO_PAIR_ID(core_num) 	(((core_num) >> 1U) & BIT_32(0))
#define CORE_TO_PSN_ID(core_num)	(((core_num) >> 2U) & U(0x3))
#define PER_CORE_FREQ_REQ_OFFSET(core_num) \
				(CORE_TO_PAIR_ID(core_num) * PAIR_STRIDE) \
				+ (CORE_TO_PSN_ID(core_num) * PSN_STRIDE)

/*******************************************************************************
 * GICv3 constants
 ******************************************************************************/
#define TEGRA_GICD_BASE			ULL(0x8146000000)
#define TEGRA_GICR_BASE			ULL(0x8146080000)
#define TEGRA_GICFMU_BASE		ULL(0x8147FF0000)

/*******************************************************************************
 * Tegra SMMU Controller constants
 ******************************************************************************/
#define TEGRA_SMMU0_BASE		ULL(0x810A000000)
#define TEGRA_SMMU1_BASE		ULL(0x8105000000)
#define TEGRA_SMMU2_BASE		ULL(0x8106000000)
#define TEGRA_SMMU3_BASE		ULL(0x8806000000)
#define TEGRA_SMMU4_BASE		ULL(0x810B000000)
#define TEGRA_SMMU_APERTURE_SIZE_LIMIT	U(0x1FFFFF)

/*******************************************************************************
 * MSS HSS Channel 0
 ******************************************************************************/
#define TEGRA_MSS_HSS_CHANNEL0_BASE			ULL(0x8108F10000)

#define HSS_CHANNEL_CTRL				U(0x0)
#define HSS_CHANNEL_SCRUB_CTRL				U(0x4)
#define HSS_CHANNEL_STATUS				U(0x8)
#define HSS_CHANNEL_SCRUB_STATUS			U(0xc)
#define HSS_CHANNEL_INTSTATUS				U(0x10)
#define HSS_CHANNEL_INTMASK				U(0x14)
#define HSS_CHANNEL_FPGA_MODE				U(0x18)
#define HSS_CHANNEL_ERR_INFO_0				U(0x1000)
#define HSS_CHANNEL_ERR_INFO_1				U(0x1004)
#define HSS_CHANNEL_TRAFFIC_CTRL			U(0x1400)
#define HSS_CHANNEL_USEC_TICK_COUNT			U(0x1404)
#define HSS_CHANNEL_ADDR_PAGE_START_64KB		U(0x1408)
#define HSS_CHANNEL_ADDR_PAGE_START			U(0x140C)
#define HSS_CHANNEL_ADDR_PAGE_END_64KB			U(0x1410)
#define HSS_CHANNEL_ADDR_PAGE_END			U(0x1414)
#define HSS_CHANNEL_PATTERN				U(0x1418)
#define HSS_CHANNEL_PATTERN_SEED			U(0x141C)
#define HSS_CHANNEL_FIXED_DATA_PATTERN			U(0x1420)
#define HSS_CHANNEL_FIXED_BE_PATTERN_LOWER		U(0x1424)
#define HSS_CHANNEL_FIXED_BE_PATTERN_UPPER		U(0x1428)
#define HSS_CHANNEL_SCRUB_FIFO_CTRL			U(0x142C)
#define HSS_CHANNEL_SHA3_LAST_BLOCK			U(0x1430)
#define HSS_CHANNEL_WR_REQ_PROTOCOL			U(0x1434)
#define HSS_CHANNEL_RD_REQ_PROTOCOL			U(0x1438)
#define HSS_CHANNEL_CFG_MIU_LATENCY_ALLOWANCE		U(0x143C)
#define HSS_CHANNEL_ADDR_CFG				U(0x1440)
#define HSS_CHANNEL_DEBUG_STATUS			U(0x1800)
#define HSS_CHANNEL_DEBUG_SCRUB_STATUS_PRELOAD		U(0x1804)
#define HSS_CHANNEL_SHA3_HASH				U(0xf000)

/*******************************************************************************
 * Tegra Platform Security Controller mailbox registers
 ******************************************************************************/
#define PSC_MBOX_TZ_EXT_CTRL            U(0x0004)
#define PSC_MBOX_TZ_PSC_CTRL            U(0x0008)
#define PSC_MBOX_TZ_IN                  U(0x0800)
#define PSC_MBOX_TZ_OUT_0               U(0x1000)
#define PSC_MBOX_TZ_OUT_1               U(0x1004)
#define PSC_MBOX_OUT_DONE               U(0x10)
#define PSC_MBOX_IN_VALID               U(0x1)
#define PSC_MBOX_IN_DONE                U(0x10)
#define PSC_MBOX_OUT_VALID              U(0x1)
#define PSC_MBOX_TZ_OPCODE_ENTER_SC7    U(0x53433745)
#define PSC_MBOX_TZ_OPCODE_SHUTDOWN     U(0x4E574F44)
#define PSC_MBOX_OPCODE_STATUS_PASS 	U(0x0)
#define PSC_MBOX_ACK_TIMEOUT_MAX_USEC   U(1000000)

/*******************************************************************************
 * Tegra PSC mailbox base register
 ******************************************************************************/
#define TEGRA_PSC_MBOX_TZ_BASE          U(0x0E830000)

/*******************************************************************************
 * Tegra OESP mailbox base registers
 ******************************************************************************/
#define TEGRA_HPSE_MBOX_TZ_BASE         U(0x0E030000)
#define TEGRA_SB_MBOX_TZ_BASE           U(0x0D830000)

/* bit 31 of SCRATCH_OESP_FW_STATUS: SCRATCH_OESP_SB_MB2_SYNC_OESP_STARTED */
#define TEGRA_OESP_BOOT_STARTED_BIT	(U(1) << 31)

/*******************************************************************************
 * Tegra CCPLEX-BPMP IPC constants
 ******************************************************************************/
#define TEGRA_BPMP_IPC_CH_MAP_SIZE	U(0x1000) /* 4KB */

/*******************************************************************************
 * Tegra Clock and Reset Controller constants
 ******************************************************************************/
#define TEGRA_CAR_RESET_BASE		U(0x02000000)
#define TEGRA_GPU_RESET_REG_OFFSET	U(0x18)
#define TEGRA_GPU_RESET_GPU_SET_OFFSET  U(0x1C)
#define  GPU_RESET_BIT			(U(1) << 0)
#define  GPU_SET_BIT                    (U(1) << 0)

/*******************************************************************************
 * Tegra DRAM memory base address
 ******************************************************************************/
#define TEGRA_DRAM_BASE			ULL(0x80000000)
#define TEGRA_DRAM_END			ULL(0x807FFFFFFF)

/*******************************************************************************
 * Tegra AON TZRAM memory base address
 ******************************************************************************/
#define TEGRA_AON_TZRAM_BASE		ULL(0x0FF40000)
#define TEGRA_AON_TZRAM_END		ULL(0x0FFFFFFF)

/*******************************************************************************
 * Tegra SC7 Parameter space, with the last 12KB of AON TZRAM.
 ******************************************************************************/
#define PAGE_SIZE_1KB			(1U * 1024U)
#define PAGE_SIZE_2KB			(2U * 1024U)
#define PAGE_SIZE_12KB			(12U * 1024U)
#define DRAM_AUTH_PARAM_ADDR        	(TEGRA_AON_TZRAM_END + 1U - PAGE_SIZE_2KB)
#define DRAM_AUTH_PARAM_MAP_ADDR        (TEGRA_AON_TZRAM_END + 1U - PAGE_SIZE_4KB)

/*******************************************************************************
 * Tegra SC7 Trampoline code space, set to the last 1KB of AON TZSRAM.
 ******************************************************************************/
#define TEGRA_TRAMPOLINE_START_ADDR	(TEGRA_AON_TZRAM_END + 1U - PAGE_SIZE_1KB)
#define TEGRA_TZSRAM_USABLE_MEMORY_SIZE	(TEGRA_TRAMPOLINE_START_ADDR - TEGRA_AON_TZRAM_BASE)

/*******************************************************************************
 * Tegra Utility Bus addresses
 ******************************************************************************/
#define TEGRA_PPU_BASE			ULL(0x8116000000)
#define TEGRA_PER_SOCKET_PPU_SIZE	ULL(0x10000000000)
#define TEGRA_SOCKET0_PPU_BASE		TEGRA_PPU_BASE
#define TEGRA_SOCKET1_PPU_BASE		TEGRA_SOCKET0_PPU_BASE + TEGRA_PER_SOCKET_PPU_SIZE

/*******************************************************************************
 * Tegra UTC base address
 ******************************************************************************/
#define TEGRA_UTC_BASE		U(0xC4E0000)

#define TEGRA_UTC_TX_CLIENT_ENABLE	(TEGRA_UTC_BASE + U(0x30000))
#define TEGRA_UTC_TX_CLIENT_COMMAND	(TEGRA_UTC_BASE + U(0x3000c))
#define TEGRA_UTC_TX_CLIENT_DATA	(TEGRA_UTC_BASE + U(0x30020))
#define TEGRA_UTC_TX_CLIENT_FIFO_STATUS	(TEGRA_UTC_BASE + U(0x30100))
#define TEGRA_UTC_TX_CLIENT_INTR_MASK	(TEGRA_UTC_BASE + U(0x30110))
#define TEGRA_UTC_COMMON_ENABLE		(TEGRA_UTC_BASE + U(0x100000))

/*******************************************************************************
 * Tegra interrupt handler base address in MMCRAB
 ******************************************************************************/
#define TEGRA_MMCRAB_IH_TIMER_BASE	ULL(0x8120170000)

/*******************************************************************************
 * DSU UCH ABU RAS nodes
 ******************************************************************************/
#define UCF_UCH_ABU_RAS_BASE		ULL(0x81200A0000)

/*******************************************************************************
 * DSU UCH IOB RAS nodes
 ******************************************************************************/
#define UCF_UCH_IOB_RAS_BASE		ULL(0x81200B0000)

/*******************************************************************************
 * UCF_UCH_IH_RAS_MUX aperture
 ******************************************************************************/
#define UCF_UCH_IH_RAS_MUX		ULL(0x81200C0000)

/*******************************************************************************
 * DSU UCH RIST RAS nodes
 ******************************************************************************/
#define UCF_UCH_RIST_RAS0_BASE		ULL(0x8120140000)
#define UCF_UCH_RIST_RAS1_BASE		ULL(0x8120150000)

/*******************************************************************************
 * DSU UCH IH RAS nodes
 ******************************************************************************/
#define UCF_UCH_IH_RAS_BASE		ULL(0x8120160000)

/*******************************************************************************
 * UCF Cache RAS node
 ******************************************************************************/
#define MSN0_SCC_SLICE0_RAS_BASE	ULL(0x812A010000)
#define MSN0_SCC_SLICE1_RAS_BASE	ULL(0x812A110000)
#define MSN1_SCC_SLICE0_RAS_BASE	ULL(0x812A210000)
#define MSN1_SCC_SLICE1_RAS_BASE	ULL(0x812A310000)
#define MSN2_SCC_SLICE0_RAS_BASE	ULL(0x812A410000)
#define MSN2_SCC_SLICE1_RAS_BASE	ULL(0x812A510000)
#define MSN3_SCC_SLICE0_RAS_BASE	ULL(0x812A610000)
#define MSN3_SCC_SLICE1_RAS_BASE	ULL(0x812A710000)
#define MSN4_SCC_SLICE0_RAS_BASE	ULL(0x812A810000)
#define MSN4_SCC_SLICE1_RAS_BASE	ULL(0x812A910000)
#define MSN5_SCC_SLICE0_RAS_BASE	ULL(0x812AA10000)
#define MSN5_SCC_SLICE1_RAS_BASE	ULL(0x812AB10000)
#define MSN6_SCC_SLICE0_RAS_BASE	ULL(0x812AC10000)
#define MSN6_SCC_SLICE1_RAS_BASE	ULL(0x812AD10000)
#define MSN7_SCC_SLICE0_RAS_BASE	ULL(0x812AE10000)
#define MSN7_SCC_SLICE1_RAS_BASE	ULL(0x812AF10000)

/*******************************************************************************
 * UCF NOC PSW RAS node
 ******************************************************************************/
#define UCF_PSN0_PSW_RAS_BASE		ULL(0x8130090000)
#define UCF_PSN1_PSW_RAS_BASE		ULL(0x8130490000)
#define UCF_PSN2_PSW_RAS_BASE		ULL(0x8130890000)
#define UCF_PSN3_PSW_RAS_BASE		ULL(0x8130C90000)

/*******************************************************************************
 * UCF NOC MSW RAS node
 ******************************************************************************/
#define UCF_MSN0_MSW_RAS_BASE		ULL(0x8128010000)
#define UCF_MSN1_MSW_RAS_BASE		ULL(0x8128210000)
#define UCF_MSN2_MSW_RAS_BASE		ULL(0x8128410000)
#define UCF_MSN3_MSW_RAS_BASE		ULL(0x8128610000)
#define UCF_MSN4_MSW_RAS_BASE		ULL(0x8128810000)
#define UCF_MSN5_MSW_RAS_BASE		ULL(0x8128A10000)
#define UCF_MSN6_MSW_RAS_BASE		ULL(0x8128C10000)
#define UCF_MSN7_MSW_RAS_BASE		ULL(0x8128E10000)

/*******************************************************************************
 * UCF NOC CSW RAS node
 ******************************************************************************/
#define UCF_CSW_RAS0_BASE		ULL(0x8122010000)
#define UCF_CSW_RAS1_BASE		ULL(0x8122410000)

/*******************************************************************************
 * UCF NOC USW RAS node
 ******************************************************************************/
#define UCF_UHUBX_UHUBX_RAS_BASE	ULL(0x8124010000)

/*******************************************************************************
 * UCF NOC RSW RAS node
 ******************************************************************************/
#define UCF_UHUBX_RSW_RAS_BASE		ULL(0x8124030000)

/*******************************************************************************
 * UCF-SCB RAS nodes
 ******************************************************************************/
#define UCF_UHUBX_REQUESTING_AGENT_RAS0_BASE	ULL(0x8124080000)
#define UCF_UHUBX_REQUESTING_AGENT_RAS1_BASE	ULL(0x8124090000)
#define UCF_UHUBX_HOME_AGENT_RAS0_BASE	ULL(0x81240A0000)
#define UCF_UHUBX_HOME_AGENT_RAS1_BASE	ULL(0x81240B0000)

/*******************************************************************************
 * SCB-iGPU RAS nodes
 ******************************************************************************/
#define UCF_CSW0_SCB_GA_PA_RAS0_BASE	ULL(0x8122060000)
#define UCF_CSW0_SCB_GA_PA_RAS1_BASE	ULL(0x8122070000)
#define UCF_CSW0_SCB_GA_PA_RAS2_BASE	ULL(0x8122080000)
#define UCF_CSW0_SCB_GA_PA_RAS3_BASE	ULL(0x8122090000)
#define UCF_CSW1_SCB_GA_PA_RAS0_BASE	ULL(0x8122460000)
#define UCF_CSW1_SCB_GA_PA_RAS1_BASE	ULL(0x8122470000)
#define UCF_CSW1_SCB_GA_PA_RAS2_BASE	ULL(0x8122480000)
#define UCF_CSW1_SCB_GA_PA_RAS3_BASE	ULL(0x8122490000)

/*******************************************************************************
 * Cluster clocks RAS nodes in MMCRAB
 ******************************************************************************/
#define PSN0_CLUSTER_CLOCKS_RAS0_BASE		ULL(0x8130020000)
#define PSN0_CLUSTER_CLOCKS_RAS1_BASE		ULL(0x8130030000)
#define PSN1_CLUSTER_CLOCKS_RAS0_BASE		ULL(0x8130420000)
#define PSN1_CLUSTER_CLOCKS_RAS1_BASE		ULL(0x8130430000)
#define PSN2_CLUSTER_CLOCKS_RAS0_BASE		ULL(0x8130820000)
#define PSN2_CLUSTER_CLOCKS_RAS1_BASE		ULL(0x8130830000)
#define PSN3_CLUSTER_CLOCKS_RAS0_BASE		ULL(0x8130C20000)

/*******************************************************************************
 * Cluster Misc. RAS nodes in MMCRAB
 * each PSN/(processor switch node) controls 4 clusters, the core ids are
 * sequential, so PSN1_CLUSTER0 is core 4, PSN2_CLUSTER2 is core 9, for example
 ******************************************************************************/
#define PSN0_CLUSTER0_MISC_RAS_BASE		ULL(0x8132040000)
#define PSNG_CLUSTER_MISC_RAS_BASE		ULL(0x8132043000)
#define PSN0_CLUSTER1_MISC_RAS_BASE		ULL(0x8132140000)
#define PSN0_CLUSTER2_MISC_RAS_BASE		ULL(0x8132240000)
#define PSN0_CLUSTER3_MISC_RAS_BASE		ULL(0x8132340000)
#define PSN1_CLUSTER0_MISC_RAS_BASE		ULL(0x8132440000)
#define PSN1_CLUSTER1_MISC_RAS_BASE		ULL(0x8132540000)
#define PSN1_CLUSTER2_MISC_RAS_BASE		ULL(0x8132640000)
#define PSN1_CLUSTER3_MISC_RAS_BASE		ULL(0x8132740000)
#define PSN2_CLUSTER0_MISC_RAS_BASE		ULL(0x8132840000)
#define PSN2_CLUSTER1_MISC_RAS_BASE		ULL(0x8132940000)
#define PSN2_CLUSTER2_MISC_RAS_BASE		ULL(0x8132A40000)
#define PSN2_CLUSTER3_MISC_RAS_BASE		ULL(0x8132B40000)
#define PSN3_CLUSTER0_MISC_RAS_BASE		ULL(0x8132C40000)
#define PSN3_CLUSTER1_MISC_RAS_BASE		ULL(0x8132D40000)

/*******************************************************************************
 * SMMU base addresses
 ******************************************************************************/
#define TEGRA_SMMU0_BASE			ULL(0x810A000000)
#define TEGRA_SMMU1_BASE			ULL(0x8105000000)
#define TEGRA_SMMU2_BASE			ULL(0x8106000000)
#define TEGRA_SMMU3_BASE			ULL(0x8806000000)
#define TEGRA_SMMU4_BASE			ULL(0x810B000000)

/*******************************************************************************
 * Platform stack size per CPU
 ******************************************************************************/
#define PLATFORM_STACK_SIZE		U(0x800)

/*******************************************************************************
 * Tegra Public MMCRAB base address
 ******************************************************************************/
#define TEGRA_CCPLEX_PUBLIC_MMCRAB_BASE			ULL(0x8120000000)

#define SCC_SLICE_STRIDE				ULL(0x0000100000)
#define SCC_GSC_CARVEOUT_WO_BASE			ULL(0x000A023158)
#define SCC_GSC_CARVEOUT_RW_BASE			ULL(0x000A020158)
#define SCC_GSC_CARVEOUT_REG_BOM			ULL(0x0000000000)
#define SCC_GSC_CARVEOUT_REG_TOM			ULL(0x0000000008)
#define SCC_GSC_CARVEOUT_REG_MASK			ULL(0x0000000010)
#define SCC_GSC_CARVEOUT_REG_STRIDE			ULL(0x0000000018)

/*******************************************************************************
 * Core Reset Vector Register address
 ******************************************************************************/
#define TEGRA_MMCRAB_AA64_RESET_GLOBAL		U(0x8132013000)

/*******************************************************************************
 * Tegra Run Time IST related base addresses and offsets
 ******************************************************************************/
#define RIST_SEQ_0_BASE				U(0x0000008115000000)
#define RIST_SEQ_1_BASE				U(0x0000008115020000)
#define RIST_IXDB_0_BASE			U(0x0000008115010000)
#define RIST_IXDB_1_BASE			U(0x0000008115030000)

/* Registers on CREG interface */
#define RIST_CREG_REGION_BOM_GLOBAL		U(0x000000812A023108)
#define RIST_CREG_REGION_TOM_GLOBAL		U(0x000000812A023110)
#define RIST_CREG_REGION_MASK_GLOBAL		U(0x000000812A023118)
#define RIST_CREG_SSN_ROOT_CONFIG_0		U(0x0000008120100010)
#define RIST_CREG_SSN_ROOT_CONFIG_1		U(0x0000008120110010)
#define RIST_CREG_CONFIG_0			U(0x0000008120100000)
#define RIST_CREG_CONFIG_1			U(0x0000008120110000)
#define RIST_SW_RAS_ERROR_LOG_0			U(0x0000008120100008)
#define RIST_SW_RAS_ERROR_LOG_1			U(0x0000008120110008)
#define RIST_CREG_TRIGGER_CLUSTER_0		U(0x0000008132000008)
#define RIST_CREG_TRIGGER_CLUSTER_1		U(0x0000008132100008)
#define RIST_CREG_TRIGGER_CLUSTER_2		U(0x0000008132200008)
#define RIST_CREG_TRIGGER_CLUSTER_3		U(0x0000008132300008)
#define RIST_CREG_TRIGGER_CLUSTER_4		U(0x0000008132400008)
#define RIST_CREG_TRIGGER_CLUSTER_5		U(0x0000008132500008)
#define RIST_CREG_TRIGGER_CLUSTER_6		U(0x0000008132600008)
#define RIST_CREG_TRIGGER_CLUSTER_7		U(0x0000008132700008)
#define RIST_CREG_TRIGGER_CLUSTER_8		U(0x0000008132800008)
#define RIST_CREG_TRIGGER_CLUSTER_9		U(0x0000008132900008)
#define RIST_CREG_TRIGGER_CLUSTER_10		U(0x0000008132A00008)
#define RIST_CREG_TRIGGER_CLUSTER_11		U(0x0000008132B00008)
#define RIST_CREG_TRIGGER_CLUSTER_12		U(0x0000008132C00008)
#define RIST_CREG_TRIGGER_CLUSTER_13		U(0x0000008132D00008)
#define RIST_CREG_IST_CTRL_CLUSTER_0		U(0x0000008132000000)
#define RIST_CREG_IST_CTRL_CLUSTER_1 		U(0x0000008132100000)
#define RIST_CREG_IST_CTRL_CLUSTER_2		U(0x0000008132200000)
#define RIST_CREG_IST_CTRL_CLUSTER_3		U(0x0000008132300000)
#define RIST_CREG_IST_CTRL_CLUSTER_4		U(0x0000008132400000)
#define RIST_CREG_IST_CTRL_CLUSTER_5		U(0x0000008132500000)
#define RIST_CREG_IST_CTRL_CLUSTER_6		U(0x0000008132600000)
#define RIST_CREG_IST_CTRL_CLUSTER_7		U(0x0000008132700000)
#define RIST_CREG_IST_CTRL_CLUSTER_8		U(0x0000008132800000)
#define RIST_CREG_IST_CTRL_CLUSTER_9		U(0x0000008132900000)
#define RIST_CREG_IST_CTRL_CLUSTER_10		U(0x0000008132A00000)
#define RIST_CREG_IST_CTRL_CLUSTER_11		U(0x0000008132B00000)
#define RIST_CREG_IST_CTRL_CLUSTER_12		U(0x0000008132C00000)
#define RIST_CREG_IST_CTRL_CLUSTER_13		U(0x0000008132D00000)
#define RIST_CREG_PSN0_IST_CLK0_MUX_CTRL	U(0x0000008130000008)
#define RIST_CREG_PSN0_IST_CLK1_MUX_CTRL	U(0x0000008130010008)
#define RIST_CREG_PSN1_IST_CLK0_MUX_CTRL	U(0x0000008130400008)
#define RIST_CREG_PSN1_IST_CLK1_MUX_CTRL	U(0x0000008130410008)
#define RIST_CREG_PSN2_IST_CLK0_MUX_CTRL	U(0x0000008130800008)
#define RIST_CREG_PSN2_IST_CLK1_MUX_CTRL	U(0x0000008130810008)
#define RIST_CREG_PSN3_IST_CLK0_MUX_CTRL	U(0x0000008130C00008)
#define RIST_CREG_PSN3_IST_CLK1_MUX_CTRL	U(0x0000008130C10008)

/* Math Sequener Registers */
#define RIST_SEQ_START_ADDRESS_LSB		U(0x005C)
#define RIST_SEQ_START_ADDRESS_MSB		U(0x0074)
#define RIST_SEQ_EMMCCTRL_TIMEOUT		U(0x0054)
#define RIST_SEQ_MSC_TIMEOUT			U(0x0024)
#define RIST_SEQ_LBISTTOP_TIMEOUT		U(0x0020)
#define RIST_SEQ_USE_MODE			U(0x0004)
#define RIST_SEQ_PRI_CLAMP_DISABLE		U(0x004C)
#define RIST_SEQ_NVPK_CORE_CONFIG		U(0x002C)
#define RIST_SEQ_SHA3_CONFIG			U(0x0030)
#define RIST_SEQ_MCC_FEATURE_ENABLE		U(0x0044)
#define RIST_SEQ_MCC_FEATURE_DISABLE		U(0x0098)
#define RIST_SEQ_M2H_LOOPBACK_MODE		U(0x00B4)
#define RIST_SEQ_HASH_PACKET_ADDR_LSB		U(0x00D0)
#define RIST_SEQ_HASH_PACKET_ADDR_MSB		U(0x00D4)
#define RIST_SEQ_HASH_PACKET_SIZE		U(0x0058)
#define RIST_SEQ_JTAG_CTRL			U(0x0084)
#define RIST_SEQ_TRIGGER			U(0x000C)
#define RIST_SEQ_STATUS				U(0x0048)
#define RIST_SEQ_TID_INDEX			U(0x0050)
#define RIST_SEQ_TID_START_ADDR_LSB		U(0x0034)
#define RIST_SEQ_TID_START_ADDR_MSB		U(0x0038)
#define RIST_SEQ_HASH_CACHE_START_INDEX		U(0x0078)
#define RIST_SEQ_HASH_CACHE_END_INDEX		U(0x00D8)
#define RIST_SEQ_GLOBAL_SHUTDOWN_COUNTER	U(0x0070)
#define RIST_SEQ_SHUTDOWN_TIMEOUT_ELAPSED	U(0x00E0)
#define RIST_SEQ_SHUTDOWN_TIMEOUT_ELAPSED_MSB	U(0x00E4)
#define RIST_SEQ_GLOBAL_SHUTDOWN_TIMEOUT_LSB	U(0x0060)
#define RIST_SEQ_GLOBAL_SHUTDOWN_TIMEOUT_MSB	U(0x0064)
#define RIST_SEQ_BCA_DISABLE			U(0x008C)
#define RIST_SEQ_USE_ENGR_KEY			U(0x0088)
#define RIST_SEQ_INTR_MASK_COND			U(0x0018)
#define RIST_SEQ_MTC_CONFIG			U(0x00C8)
#define RIST_SEQ_RAM_WRITE_LOCK			U(0x001C)

/* IXDB Registers */
#define RIST_IXDB_MISC_REG			U(0x0028)
#define RIST_IXDB_AXI_READ_BURST_LENGTH		U(0x0018)
#define RIST_IXDB_AXI_WRITE_BURST_LENGTH	U(0x001C)
#define RIST_IXDB_IST_TYPE			U(0x0004)
#define RIST_IXDB_AW_CHANNEL_CONFIG		U(0x0020)
#define RIST_IXDB_AR_CHANNEL_CONFIG		U(0x0024)
#define RIST_IXDB_PLM3_INT_MASK			U(0x005C)
#define RIST_IXDB_CHANNEL_TIMER_TIMEOUT		U(0x0078)
#define RIST_IXDB_PLM3_TIMER_STOP		U(0x007C)
#define RIST_IXDB_RDY				U(0x0008)

/*******************************************************************************
 * SCC Register address for SLC flush
 ******************************************************************************/
#define TEGRA_MMCRAB_SCC_SLICE_SECURE_GLOBAL	U(0x812a023000)
#define TEGRA_MMCRAB_SCC_SLICE_SECURE		U(0x812a020000)

/*******************************************************************************
 * MCF Register address for checking channel status
 ******************************************************************************/
#define TEGRA_MMCRAB_MCF_CHANNEL_ENABLE_BASE		U(0x810802d000)
#define MCF_CHANNEL_ENABLE				U(0xD150)

/*******************************************************************************
 * MSS Register address for Policy Allocate Control
 ******************************************************************************/
#define GLOBAL_MSN_SLICE0_SCC_CREG_PWR_CTRL_BASE	U(0x812a003000)

#define MSN0_SLICE0_SCC_CREG_PWR_CTRL			U(0x812a000028)
#define MSN0_SLICE1_SCC_CREG_PWR_CTRL			U(0x812a100028)
#define GLOBAL_MSN_SLICE0_SCC_CREG_PWR_CTRL		U(0x812a003028)
#define GLOBAL_MSN_SLICE1_SCC_CREG_PWR_CTRL		U(0x812a103028)

/*******************************************************************************
 * Clock identifier for the TZSE device
 ******************************************************************************/
#define TEGRA264_CLK_SEU1				U(38)
#define TEGRA_CLK_SE					TEGRA264_CLK_SEU1
#define TEGRA_SEU1_STREAM_ID_0_BYPASS_SMMU		U(0x7f)

#define TEGRA_SEU1_SE0_BASE				U(0x8189850000)
#define INT_STATUS_0					U(0x008C)
#define STREAM_ID_0					U(0x0090)
#define SHA_CONFIG_0					U(0x4004)
#define SHA_TASK_CONFIG_0				U(0x4008)
#define SHA_IN_ADDR_0					U(0x400C)
#define SHA_IN_ADDR_HI_0				U(0x4010)
#define SHA_IN_ADDR_HI2_0				U(0x41F0)
#define SHA_OUT_ADDR_0					U(0x4014)
#define SHA_OUT_ADDR_HI_0				U(0x4018)
#define SHA_OUT_ADDR_HI2_0				U(0x41F4)
#define SHA_MSG_LENGTH_0				U(0x401C)
#define SHA_MSG_LENGTH_1				U(0x4020)
#define SHA_MSG_LENGTH_2				U(0x4024)
#define SHA_MSG_LENGTH_3				U(0x4028)
#define SHA_MSG_LEFT_0					U(0x402C)
#define SHA_MSG_LEFT_1					U(0x4030)
#define SHA_MSG_LEFT_2					U(0x4034)
#define SHA_MSG_LEFT_3					U(0x4038)
#define SHA_OPERATION_0					U(0x407C)
#define SHA_STATUS_0					U(0x4088)
#define SHA_ERR_STATUS_0				U(0x408C)
#define SE0_SHA_HASH_RESULT_0				U(0x40B0)

/*******************************************************************************
 * GSC ID passing from MB2 via memctrl
 ******************************************************************************/
/* FSI-ATF CO GSC ID for getting GSC settings */
#define PLAT_FSI_ATF_GSC_ID				U(34)

/*******************************************************************************
 * Max number of DRAM range passed from MB2
 ******************************************************************************/
#define PLAT_DRAM_RANGE_MAX				U(1280)

#endif /* __TEGRA_DEF_H__ */
