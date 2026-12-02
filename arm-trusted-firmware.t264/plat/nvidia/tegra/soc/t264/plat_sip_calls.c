/*
 * Copyright (c) 2022-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch.h>
#include <arch_helpers.h>
#include <common/debug.h>
#include <drivers/arm/dsu.h>
#include <drivers/arm/gicv3.h>
#include <errno.h>
#include <lib/el3_runtime/context_mgmt.h>
#include <lib/xlat_tables/xlat_tables_v2.h>
#include <lib/mmio.h>
#include <plat/common/platform.h>
#include <spinlock.h>
#include <tegra_platform.h>
#include <tegra_private.h>
#include <tegra264_private.h>
#include <tegra264_ras.h>
#include <tegra_sivc.h>

static spinlock_t smmu_per_read_lock __unused;

/*
 * tegra264_fake_system_suspend decides if we take the fake system suspend path
 * or normal system suspend path.
 */
bool tegra264_fake_system_suspend = false;

/*******************************************************************************
 * Tegra264 SMMU constants
 ******************************************************************************/
#define TEGRA264_MAX_SMMU_DEVICES		U(5)
#define SMMU_PER_ERROR_VALUE			U(200)
#define SMMU_SR_64K_PER				U(0x200)

#define TEGRA_SIP_ENABLE_FAKE_SYSTEM_SUSPEND	U(0xC200FE03)
#define TEGRA_SIP_GET_SMMU_PER			U(0xC200FF00)
#define TEGRA_SIP_WRITE_PFG_REGS		U(0xC200FF01)
#define TEGRA_SIP_SYSTEM_HALT                   U(0xC200FF02)
#define TEGRA_SIP_GET_RNG			U(0xC200FF03)
#define TEGRA_SIP_NF_ERROR_REPORT		U(0xC200FF05)
#define TEGRA_SIP_RIST_SETUP			U(0xC200FF08)
#define TEGRA_SIP_RIST_STATUS			U(0xC200FF09)
#define TEGRA_SIP_RIST_TRIGGER			U(0xC200FF0A)

/*
 * prepare the error report frame and write this frame to sivc
 */
#define MAKE_FRAME_AND_WRITE(frame, x1, x2, x3, x4, flag, ret)		\
	(frame)->errorcode = (tegra_sivc_errorcode_t)x1;                \
	(frame)->error_attribute = (tegra_sivc_errorattribute_t)x2;     \
	(frame)->timestamp = (uint32_t)x3;                              \
	(frame)->reporterid = (tegra_sivc_reporterid_t)x4;              \
									\
	ret = tegra_sivc_write((frame), (flag), cpu);                   \

/*******************************************************************************
 * This function is responsible for handling all T264 SiP calls
 ******************************************************************************/
int32_t plat_sip_handler(uint32_t smc_fid,
		     uint64_t x1,
		     uint64_t x2,
		     uint64_t x3,
		     uint64_t x4,
		     const void *cookie,
		     void *handle,
		     uint64_t flags)
{
	int32_t ret = 0;
#if ENABLE_FSI_ERROR_REPORTING
	uint32_t cpu = plat_my_core_pos();
	__unused tegra_sivc_error_frame_t error_report_frame[] = { {0} };
#endif

#if ENABLE_TEGRA_TRNG_POOL
	tegra264_trng_t trng;
#endif

	if (smc_fid == TEGRA_SIP_SYSTEM_HALT) {
#if ENABLE_FSI_ERROR_REPORTING
		MAKE_FRAME_AND_WRITE((error_report_frame), u64_to_u32(x1), u64_to_u32(x2),
			u64_to_u32(x3), u64_to_u16(x4),
			SIVC_FATAL_ERROR, ret);
#endif
		/* Got uncorrectable fatal error, halt the system */
		plat_halt_system();
	}
	uint32_t i, smmu_per[6U] = {0};
#if !ENABLE_TEGRA_SMMU_PER_ERROR_INJECTION
	uint64_t smmu_addr[TEGRA264_MAX_SMMU_DEVICES] = {
		TEGRA_SMMU0_BASE,
		TEGRA_SMMU1_BASE,
		TEGRA_SMMU2_BASE,
		TEGRA_SMMU3_BASE,
		TEGRA_SMMU4_BASE
	};
#endif
	uint64_t per[3] = {0ULL};

	switch (smc_fid) {
	case TEGRA_SIP_GET_SMMU_PER:

		/* Add spinlock to avoid the error when adding mmap region. When servicing SMC call
		 * from core 1 and added mmap region, but SMC calls from any other cores in the mean
		 * time, this will increase PTEs usage which has limited number within the system.
		 * Use lock to protect the critical session to execute add/remove mmap region
		 * atomically, to avoid adding mmap regions raised in the meantime.
		 */
		spin_lock(&smmu_per_read_lock);

		/* read all supported SMMU_PER records */
		for (i = 0U; i < TEGRA264_MAX_SMMU_DEVICES; i++) {
#if ENABLE_TEGRA_SMMU_PER_ERROR_INJECTION
			smmu_per[i] = SMMU_PER_ERROR_VALUE;
#else
			ret = mmap_add_dynamic_region(smmu_addr[i],
					smmu_addr[i],
					0x1000U,
					MT_RO | MT_DEVICE | MT_SECURE);
			assert(ret == 0);

			assert(smmu_addr[i] < (UINT64_MAX - SMMU_SR_64K_PER));
			smmu_per[i] = mmio_read_32((uint64_t)(smmu_addr[i] +
					SMMU_SR_64K_PER));

			ret = mmap_remove_dynamic_region(smmu_addr[i],
					0x1000U);
			assert(ret == 0);
#endif
		}
		/* pack results into 3 64bit variables. */
		per[0] = smmu_per[0] | ((uint64_t)smmu_per[1] << 32U);
		per[1] = smmu_per[2] | ((uint64_t)smmu_per[3] << 32U);
		per[2] = smmu_per[4] | ((uint64_t)smmu_per[5] << 32U);

		/* provide the results via X1-X3 CPU registers */
		write_ctx_reg(get_gpregs_ctx(handle), CTX_GPREG_X1, per[0]);
		write_ctx_reg(get_gpregs_ctx(handle), CTX_GPREG_X2, per[1]);
		write_ctx_reg(get_gpregs_ctx(handle), CTX_GPREG_X3, per[2]);

		spin_unlock(&smmu_per_read_lock);

		break;

	case TEGRA_SIP_RIST_TRIGGER:
#if ENABLE_TEGRA_RIST
		ret = plat_rist_trigger(x1);
#else
		ERROR("TEGRA_SIP_RIST_TRIGGER not implemented\n");
		ret = -EINVAL;
#endif
		break;

	case TEGRA_SIP_RIST_SETUP:
#if ENABLE_TEGRA_RIST
		ret = plat_rist_setup(x1, x2, x3, x4);
		write_ctx_reg(get_gpregs_ctx(handle), CTX_GPREG_X1, ret);
		if (ret != 0) {
			/* return error in X1 if setup failed */
			INFO("TEGRA_SIP_RIST_SETUP failed with err: %d\n", ret);
			ret = 0;
		}
#else
		ERROR("TEGRA_SIP_RIST_SETUP not implemented\n");
		ret = -EINVAL;
#endif
		break;

	case TEGRA_SIP_RIST_STATUS:
#if ENABLE_TEGRA_RIST
		plat_rist_get_status(x1);
		ret = 0;
#else
		ERROR("TEGRA_SIP_RIST_STATUS not implemented\n");
		ret = -EINVAL;
#endif
		break;
	case TEGRA_SIP_GET_RNG:
#if ENABLE_TEGRA_TRNG_POOL
		/* return the next available TRNG value */
		ret = tegra264_get_next_trng(&trng);
		if (ret == 0) {
			write_ctx_reg(get_gpregs_ctx(handle), CTX_GPREG_X1, trng.val0);
			write_ctx_reg(get_gpregs_ctx(handle), CTX_GPREG_X2, trng.val1);
		}
#else
		ERROR("ENABLE_TEGRA_TRNG_POOL not implemented\n");
		ret = -EINVAL;
#endif
                break;
	case TEGRA_SIP_NF_ERROR_REPORT:
#if ENABLE_FSI_ERROR_REPORTING
		MAKE_FRAME_AND_WRITE((error_report_frame), u64_to_u32(x1),
			u64_to_u32(x2), u64_to_u32(x3), u64_to_u16(x4),
			SIVC_NON_FATAL_ERROR, ret);
		/* return SIVC write result */
		write_ctx_reg(get_gpregs_ctx(handle), CTX_GPREG_X1, ret);
		if (ret != 0) {
			/* return error in X1 if inject failed */
			ERROR("Non fatal error report to FSI failed (%d)\n", ret);
			ret = 0;
		}
#else
		ret = 0;
		write_ctx_reg(get_gpregs_ctx(handle), CTX_GPREG_X1, ret);
#endif
		break;

#if TEGRA264_ENABLE_FAKE_SYSTEM_SUSPEND
	case TEGRA_SIP_ENABLE_FAKE_SYSTEM_SUSPEND:
		/*
		 * Perform fake SC7 to validate the ATF sequence.
		 */
		tegra264_fake_system_suspend = true;
		break;
#endif
	case TEGRA_SIP_WRITE_PFG_REGS:
#if RAS_ERROR_INJECTION
		ret = tegra264_ras_inject_fault(x1, x2, x3);
#else
		ERROR("TEGRA_SIP_WRITE_PFG_REGS not implemented\n");
		ret = -EINVAL;
#endif
		break;
	default:
		ret = -ENOTSUP;
		break;
	}

	return ret;
}
