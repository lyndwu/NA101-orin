/*
 * Copyright (c) 2020-2023, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>

#include <common/bl_common.h>
#include <drivers/arm/gicv3.h>
#include <lib/utils.h>
#include "../drivers/arm/gic/v3/gicv3_private.h"
#include <plat/common/platform.h>
#include <platform_def.h>
#include <tegra_private.h>
#include <tegra_def.h>

/*******************************************************************************
 * Struct for GICv3 context
 ******************************************************************************/
struct plat_gic_ctx {
	gicv3_redist_ctx_t rdist_ctx[PLATFORM_CORE_COUNT];
	gicv3_dist_ctx_t dist_ctx;
};

/*
 * We save and restore the GICv3 context on CPU suspend and system suspend.
 */
static struct plat_gic_ctx tegra_gicv3_ctx;

/* The GICv3 driver only needs to be initialized in EL3 */
static uintptr_t rdistif_base_addrs[PLATFORM_CORE_COUNT];

/* Default GICR base address to be used for GICR probe. */
static const uintptr_t gicr_base_addrs[2] = {
	TEGRA_GICR_BASE,	/* GICR Base address of the primary CPU */
	0U			/* Zero Termination */
};

/* List of zero terminated GICR frame addresses which CPUs will probe */
static const uintptr_t *tegra_gicr_frames = gicr_base_addrs;

/* Pointers to platform specific structs to save the context */
static gicv3_redist_ctx_t *plat_redist_ctx;
static gicv3_dist_ctx_t *plat_dist_ctx;

/* Help function to register platform specific structure base address */
void tegra_gic_register_ctx_ptr(uintptr_t *redist_ptr, uintptr_t *dist_ptr)
{
	assert(redist_ptr != NULL);
	assert(dist_ptr != NULL);
	plat_redist_ctx = (gicv3_redist_ctx_t *)redist_ptr;
	plat_dist_ctx = (gicv3_dist_ctx_t *)dist_ptr;
}

/*
 * Override default implementation of 'arm_gicv3_distif_pre_save'
 * and 'arm_gicv3_distif_post_restore' functions.
 */
void arm_gicv3_distif_pre_save(unsigned int rdist_proc_num)
{
	; /* do nothing */
}

void arm_gicv3_distif_post_restore(unsigned int rdist_proc_num)
{
	; /* do nothing */
}

static unsigned int plat_tegra_mpidr_to_core_pos(unsigned long mpidr)
{
	return (unsigned int)plat_core_pos_by_mpidr(mpidr);
}

/*
 * By default, gicr_frames will be pointing to gicr_base_addrs. If
 * the platform supports a non-contiguous GICR frames (GICR frames located
 * at uneven offset), plat_arm_override_gicr_frames function can be used by
 * such platform to override the gicr_frames.
 */
void tegra_gicv3_override_gicr_frames(const uintptr_t *plat_gicr_frames)
{
	assert(plat_gicr_frames != NULL);
	tegra_gicr_frames = plat_gicr_frames;
}

/******************************************************************************
 * Tegra common helper to enable/disable the GICv3 rdistif interface
 *****************************************************************************/
void tegra_gic_rdistif_on(void)
{
	gicv3_rdistif_on(plat_my_core_pos());
}

void tegra_gic_rdistif_off(void)
{
	gicv3_rdistif_off(plat_my_core_pos());
}

/******************************************************************************
 * Tegra common helper to setup the GICv3 driver data.
 *****************************************************************************/
void tegra_gic_setup(const interrupt_prop_t *interrupt_props,
		     unsigned int interrupt_props_num)
{
	/*
	 * Tegra GIC configuration settings
	 */
	static gicv3_driver_data_t tegra_gic_data;

	/*
	 * Register Tegra GICv3 driver
	 */
	tegra_gic_data.gicd_base = TEGRA_GICD_BASE;
	tegra_gic_data.gicr_base = 0U;
	tegra_gic_data.rdistif_num = PLATFORM_CORE_COUNT;
	tegra_gic_data.rdistif_base_addrs = rdistif_base_addrs;
	tegra_gic_data.mpidr_to_core_pos = plat_tegra_mpidr_to_core_pos;
	tegra_gic_data.interrupt_props = interrupt_props;
	tegra_gic_data.interrupt_props_num = interrupt_props_num;
	gicv3_driver_init(&tegra_gic_data);

	if (gicv3_rdistif_probe(tegra_gicr_frames[0]) == -1) {
		ERROR("No GICR base frame found for Primary CPU\n");
		panic();
	}
}

/******************************************************************************
 * Tegra common helper to initialize the GICv3 only driver.
 *****************************************************************************/
void tegra_gic_init(void)
{
	gicv3_distif_init();
	gicv3_rdistif_init(plat_my_core_pos());
	gicv3_cpuif_enable(plat_my_core_pos());

	/* Split priority drop and deactivation to avoid FIQ storm */
	write_icc_ctlr_el3(read_icc_ctlr_el3() | BIT(2));
}

/******************************************************************************
 * Tegra common helper to disable the GICv3 CPU interface
 *****************************************************************************/
void tegra_gic_cpuif_deactivate(void)
{
	gicv3_cpuif_disable(plat_my_core_pos());
}

/******************************************************************************
 * Tegra common helper to initialize the per cpu distributor interface
 * in GICv3
 *****************************************************************************/
void tegra_gic_pcpu_init(void)
{
	int result;
	const uintptr_t *gicr_frames = tegra_gicr_frames;

	do {
		result = gicv3_rdistif_probe(*gicr_frames);

		/* If the probe is successful, no need to proceed further */
		if (result == 0) {
			break;
		}

		gicr_frames++;
	} while (*gicr_frames != 0U);

	if (result == -1) {
		ERROR("No GICR base frame found for CPU 0x%lx\n", read_mpidr());
		panic();
	}

	gicv3_rdistif_init(plat_my_core_pos());
	gicv3_cpuif_enable(plat_my_core_pos());
}

/*******************************************************************************
 * Configure properties of secure PPI and (E)SPIs
 * "g1s_affinity_val_override" specifies the core to route the G1S (E)SPIs to.
 * All other interrupts get routed to the current core.
 ******************************************************************************/
void tegra_gicv3_secure_irq_config_props(
		const interrupt_prop_t *interrupt_props,
		unsigned int interrupt_props_num,
		unsigned long long g1s_affinity_val_override)
{
	unsigned int i;
	const interrupt_prop_t *current_prop;
	unsigned long long gic_affinity_val;
	unsigned int ctlr_enable = 0U;
	uint32_t ctlr = 0;

	/* Make sure there's a valid property array */
	if (interrupt_props_num > 0U) {
		assert(interrupt_props != NULL);
	}

	for (i = 0U; i < interrupt_props_num; i++) {
		current_prop = &interrupt_props[i];

		unsigned int intr_num = current_prop->intr_num;

		/* Configure this interrupt as G0 or G1S interrupt */
		assert((current_prop->intr_grp == INTR_GROUP0) ||
			(current_prop->intr_grp == INTR_GROUP1S));

		/* Configure this interrupt */
		gicv3_set_interrupt_type(intr_num, plat_my_core_pos(),
			current_prop->intr_grp);

		/* Set the priority of this interrupt */
		gicv3_set_interrupt_priority(intr_num, plat_my_core_pos(),
			current_prop->intr_pri);

		if (IS_SPI(intr_num)) {
			/* Set interrupt configuration */
			gicd_set_icfgr(TEGRA_GICD_BASE, intr_num, current_prop->intr_cfg);

			if (current_prop->intr_grp == INTR_GROUP1S) {
				gic_affinity_val = g1s_affinity_val_override & MPIDR_AFFINITY_MASK;
			} else {
				/* Target (E)SPIs to the current CPU */
				gic_affinity_val = read_mpidr() & MPIDR_AFFINITY_MASK;
			}
			gicv3_set_spi_routing(intr_num, GICV3_IRM_PE, gic_affinity_val);
		}

		if (current_prop->intr_grp == INTR_GROUP1S) {
			ctlr_enable |= CTLR_ENABLE_G1S_BIT;
		} else {
			ctlr_enable |= CTLR_ENABLE_G0_BIT;
		}

		/* Enable this interrupt */
		gicv3_enable_interrupt(intr_num, plat_my_core_pos());
	}

	/* Enable interrupt groups as required, if not already */
	ctlr = gicd_read_ctlr(gicv3_driver_data->gicd_base);
	if ((ctlr & ctlr_enable) != ctlr_enable) {
		gicd_set_ctlr(gicv3_driver_data->gicd_base, ctlr_enable, RWP_TRUE);
	}
}

/******************************************************************************
 * Disable all interrupts, including SGIs, (E)PPIs and SPIs
 *****************************************************************************/
static void tegra_gic_disable_all_interrupts(void)
{
	/* Clear the "enable" bits for G0/G1S/G1NS interrupts */
	gicd_clr_ctlr(TEGRA_GICD_BASE, CTLR_ENABLE_G0_BIT |
		CTLR_ENABLE_G1S_BIT | CTLR_ENABLE_G1NS_BIT, RWP_TRUE);
}

/******************************************************************************
 * Tegra helper to save & restore the GICv3 on resume from CPU or system suspend
 *****************************************************************************/
void tegra_gic_save(uint32_t pstate_id)
{
	gicv3_redist_ctx_t *local_rdist_base;
	gicv3_dist_ctx_t *local_dist_base = &tegra_gicv3_ctx.dist_ctx;

	if (pstate_id == PSTATE_ID_SOC_POWERDN) {
		/* Save GIC Redistributor contexts */
		for (uint32_t i = 0U; i < PLATFORM_CORE_COUNT; i++) {
			local_rdist_base = &tegra_gicv3_ctx.rdist_ctx[i];
			/*
			 * Save the GIC Redistributors and ITS contexts before the
			 * Distributor context. We save the context of all the CPUs
			 * in the cluster that contain a valid GICR context
			 * (i.e. have been powered on once).
			 */
			if (gicv3_driver_data->rdistif_base_addrs[i] != 0U) {
				VERBOSE("Save GIC Redistributor context \
					for core %d\n", i);
				gicv3_rdistif_save(i, local_rdist_base);
			}
		}
		/* Save the GIC Distributor context */
		gicv3_distif_save(local_dist_base);
		/*
		 * System suspend sequence is basically unabortable after
		 * ATF notifies BPMP to start the CPU rail gating sequence.
		 * Configure GIC to disable all interrupts to avoid pending
		 * interrupt becoming a CPU wake request and prevents the last
		 * standing core from entering suspend.
		 */
		tegra_gic_disable_all_interrupts();
	}

	/*
	 * From here, all the components of the GIC can be safely powered down
	 * as long as there is an alternate way to handle wakeup interrupt
	 * sources.
	 */
}

void tegra_gic_restore(uint32_t pstate_id)
{
	gicv3_redist_ctx_t *local_rdist_base;
	gicv3_dist_ctx_t *local_dist_base = &tegra_gicv3_ctx.dist_ctx;

	if (pstate_id == PSTATE_ID_SOC_POWERDN) {
		/* Restore the GIC Distributor context */
		gicv3_distif_init_restore(local_dist_base);

		/* Restore GIC Redistributor contexts */
		for (uint32_t i = 0U; i < PLATFORM_CORE_COUNT ; i++) {
			local_rdist_base = &tegra_gicv3_ctx.rdist_ctx[i];
			/*
			 * Restore the GIC Redistributor and ITS contexts after
			 * the Distributor context. We restore the context of
			 * all the CPUs that contain a valid GICR context
			 * (i.e. have been powered on once).
			 */
			if (gicv3_driver_data->rdistif_base_addrs[i] != 0U) {
				VERBOSE("Restore GIC Redistributor context \
					for core %d\n", i);
				gicv3_rdistif_init_restore(i, local_rdist_base);
			}
		}

	} else if (pstate_id == PSTATE_ID_CORE_POWERDN) {
		/*
		 * GIC Redistributor needs to be turned on, otherwise CPU
		 * interface can't be enabled.
		 */
		tegra_gic_rdistif_on();
	}

	/* Re-enable the GIC CPU interface*/
	gicv3_cpuif_enable(plat_my_core_pos());

	/*
	 * The split of interrupt deactivation and priority drop is enabled
	 * at time of boot. However, this is lost once CPU goes into suspend.
	 * Re-enable it after CPU interface is enabled.
	 */
	write_icc_ctlr_el3(read_icc_ctlr_el3() | CTLR_EL3_EOIMODE_EL3_BIT);
}

/*
 * This functions is used to indicate to the interrupt controller that
 * the processing of the interrupt corresponding to the `id` has
 * finished.
 */
void plat_ic_end_of_interrupt(uint32_t id)
{
	assert(IS_IN_EL3());

	/*
	 * If the there is split of priority drop and deactivation enabled,
	 * then deactivate interrupt using the ICC_DIR_EL1 register.
	 */
	if ((read_icc_ctlr_el3() & CTLR_EL3_EOIMODE_EL3_BIT) != 0U) {
		gicv3_end_of_interrupt(id);
		gicv3_deactivate_interrupt_el1(id);
	} else {
		gicv3_end_of_interrupt(id);
	}
}


/*
 * This function is used to indicate to the interrupt controller that
 * the processing of the interrupt corresponding to the `id` has
 * finished.
 */
void plat_ic_end_of_interrupt_sel1(uint32_t id)
{
	assert(IS_IN_EL3());
	gicv3_end_of_interrupt_sel1(id);
}

/*
 * This functions is used to indicate to the interrupt controller that
 * the interrupt corresponding to the `id` is pending.
 */
void plat_ic_set_interrupt_pending(unsigned int id)
{
	/* Disallow setting SGIs pending */
	assert(id >= MIN_PPI_ID);
	gicv3_set_interrupt_pending(id, plat_my_core_pos());

	/*
	 * Read back pending status, to make sure the writes
	 * are propagated to the GIC distributor.
	 */
	gicv3_get_interrupt_pending(id, plat_my_core_pos());
}

/*
 * This function is used to indicate to the interrupt controller to
 * deactivate the interrupt corresponding to the `id`.
 */
void plat_ic_deactivate_interrupt_sel1(uint32_t id)
{
	assert(IS_IN_EL3());
	gicv3_deactivate_interrupt_el1(id);
}

/*
 * This function returns the highest priority pending interrupt at
 * the Interrupt controller and indicates to the Interrupt controller
 * that the interrupt processing has started.
 */
uint32_t plat_ic_acknowledge_interrupt_sel1(void)
{
	assert(IS_IN_EL3());
	return gicv3_acknowledge_interrupt_sel1();
}

/*
 * This function returns true if the specified interrupt is pending.
 *
 * The GIC redistributor register GICR_ISPENDR for that interrupt is
 * read. If the corresponding status bit is not set, the interrupt is
 * not pending.
 */
bool tegra_gicv3_is_interrupt_pending(uint32_t id)
{
	uint32_t core = plat_my_core_pos();
	uintptr_t base = rdistif_base_addrs[core];
	assert(base < PLAT_PHY_ADDR_SPACE_SIZE);

	return GICR_GET_BIT(ISPEND, base, id) == 1U;
}
