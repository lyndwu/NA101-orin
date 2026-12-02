/*
 * Copyright (c) 2025, NVIDIA CORPORATION. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <bl31/bl31.h>
#include <common/debug.h>
#include <drivers/arm/dsu.h>
#include <drivers/arm/gicv3.h>
#include <lib/mmio.h>

#include <plat/common/platform.h>
#include <tegra_platform.h>
#include <tegra_private.h>
#include <tegra264_private.h>
#include <tegra264_ras.h>

/*******************************************************************************
 * Platform specific FIQ handler.
 * Return true if `irq_num` number is handled by this function.
 ******************************************************************************/
bool plat_fiq_handler(uint32_t irq_num)
{
	uint64_t target_cpu = plat_my_core_pos();
	uint32_t socket_num, core_num;
	int32_t ret;

	/* SGI FIQ is used to notify all CPUs to power down themselves */
	if (irq_num == TEGRA264_SGI_15_IRQ) {
		/*
		 * Acknowledge the interrupt before powering off the GIC CPU
		 * interface.
		 */
		(void)plat_ic_acknowledge_interrupt();
		plat_ic_end_of_interrupt(irq_num);
		tegra_gic_cpuif_deactivate();

		VERBOSE("Power off CPU%lu by SGI FIQ\n", target_cpu);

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

		/* Power down the current CPU */
		psci_pwrdown_cpu(0);

		for(;;) {
			wfi();
		}
	}

#if ENABLE_TEGRA_RIST
	if (irq_num == TEGRA264_RIST_TRIGGER_IRQ_0 ||
	    irq_num == TEGRA264_RIST_TRIGGER_IRQ_1 ||
	    irq_num == TEGRA264_RIST_COMPLETE_IRQ_0 ||
	    irq_num == TEGRA264_RIST_COMPLETE_IRQ_1) {
		plat_rist_irq_handler(irq_num);
		plat_ic_end_of_interrupt(irq_num);
		return true;
	}
#endif

#if RAS_EXTENSION
	if (irq_num == TEGRA264_RAS_PPI_ERI ||
	    irq_num == TEGRA264_RAS_PPI_FHI ||
	    tegra264_ras_is_irq_from_smmu(irq_num)) {
		tegra264_ras_handler(irq_num);
		plat_ic_end_of_interrupt(irq_num);
		return true;
	}
#endif

	return false;
}
