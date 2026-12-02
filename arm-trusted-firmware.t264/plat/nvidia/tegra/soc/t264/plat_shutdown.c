/*
 * Copyright (c) 2025, NVIDIA CORPORATION. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <common/debug.h>
#include <drivers/arm/dsu.h>
#include <drivers/arm/gicv3.h>

#include <plat/common/platform.h>
#include <tegra_platform.h>
#include <tegra_private.h>
#include <tegra264_private.h>
#include <tegra264_ras.h>

/*
 * Helper function to power down all CPUs as part of TEGRA_SIP_SYSTEM_HALT
 * SMC call.
 */
__dead2 void plat_halt_system(void)
{
	uint64_t sgi_val;
	uint64_t target_cpu = plat_my_core_pos();
	uint32_t socket_num, core_num;
	int32_t ret;

#if RAS_EXTENSION
	/* Disable RAS before power off the core, or CPU cannot be powered down */
	tegra264_core_ras_disable();
#endif

	/*
	 * SGI 15 targeting to all CPUs without any CPU filter.
	 * GICV3_SGIR_VALUE(aff3, aff2, aff1, sgi_num, irm, tgt);
	 */
	sgi_val = GICV3_SGIR_VALUE(0U, 0U, 0U, TEGRA264_SGI_15_IRQ, 1U, 0U);

	/* Issue SGI to notify all CPUs to power down */
	write_icc_sgi0r_el1(sgi_val);
	isb();

	/* Calculate socket number and core number */
	socket_num = target_cpu / PLATFORM_CLUSTER_COUNT;
	core_num = target_cpu % PLATFORM_CLUSTER_COUNT;

	/* Turn off current CPU */
	ret = dsu_ppu_core_power_off(socket_num, core_num, PWR_DYN_EN_BIT |
				PWR_POLICY_OFF, PWR_DYN_EN_BIT | PWR_POLICY_OFF);
	if (ret < 0) {
		ERROR("Failing to power off CPU %u in socket %u\n",
			core_num, socket_num);
	}

	/* Lock the PPU to enable dynamic mode power transitions */
	dsu_ppu_lock(socket_num, core_num);

	/* Initiate power down sequence, after all cpus offline */
	psci_pwrdown_cpu(0);

	for (;;) {
		wfi();
	}

}