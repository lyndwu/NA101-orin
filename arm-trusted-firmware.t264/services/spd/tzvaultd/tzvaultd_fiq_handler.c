/*
 * Copyright (c) 2021-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch_helpers.h>
#include <assert.h>
#include <bl31/bl31.h>
#include <context.h>
#include <lib/el3_runtime/context_mgmt.h>
#include <common/debug.h>
#include <common/ep_info.h>
#include <drivers/arm/gic_common.h>
#include <drivers/arm/gicv3.h>
#include <bl31/interrupt_mgmt.h>
#include <plat/common/platform.h>
#include <string.h>
#include <tzvault.h>
#include "tzvaultd_private.h"

#pragma weak plat_get_tzvault_shmem_base_nonsecure
#pragma weak plat_get_tzvault_shmem_base_secure

static struct context_per_world *ctx_s, *ctx_ns;

/*
 * Returns the priority index, by referring to current CPU priority map.
 * Performs following if the current running priority is not listed in
 * priority map.
 * Note, the lookup assumes the priority map is sorted in descending order of
 * priority values. This is enforced by an assert.
 * 1. Cap priority index to maximum valid index if the
 *    current running priority < minimum priority value in priority map.
 * 2. Cap priority index to minimum valid index if the
 *    current running priority > maximum priority value in priority map.
 * 3. If the current running priority value is between minimum and maximum
 *    priority values in priority map, we expect the current running priority
 *    to be one of the priority values from priority map. This is enforced by
 *    an assert.
 */
static uint32_t index_from_running_priority(struct context_per_world *ctx)
{
	uint32_t priority = plat_ic_get_running_priority();
	uint16_t cpu = plat_my_core_pos();
	uint32_t index = UINT32_MAX;

	/* Confirm that the cpus are valid */
	assert(cpu < TZVAULT_IW_MAX_CPUS);

	for (index = 0U; index < TZVAULT_IW_MAX_PRIORITIES; index++) {
		if (ctx->irq[cpu].priority_map[index] == priority) {
			/*
			 * Identified a valid priority index corresponding to current
			 * running priority.
			 */
			break;
		}
	}

	if (index == TZVAULT_IW_MAX_PRIORITIES) {
		/*
		 * No valid priority index corresponding to current running priority
		 * identified. Confirm the minimum and maximum priority values in
		 * priority map are as expected, before we cap the priority index.
		 */
		assert(ctx->irq[cpu].priority_map[TZVAULT_IW_MAX_PRIORITIES - 1U] <
				ctx->irq[cpu].priority_map[0U]);

		/* Cap priority index to index of minium priority value in map */
		if (priority <
			ctx->irq[cpu].priority_map[TZVAULT_IW_MAX_PRIORITIES - 1U]) {
			index = TZVAULT_IW_MAX_PRIORITIES - 1U;
		}

		/* Cap priority index to index of maximum priority value in map */
		if (priority > ctx->irq[cpu].priority_map[0U]) {
			index = 0U;
		}
	}
	assert(index < TZVAULT_IW_MAX_PRIORITIES);

	return index;
}

/*
 * Handler for G1NS interrupts received at EL3 when executing in secure
 * world
 */
static uint64_t tzvaultd_g1ns_fiq_handler(uint32_t id, uint32_t flags,
			void *handle, void *cookie)
{
	uint16_t spi = UINT16_MAX, cpu = plat_my_core_pos();
	uint32_t g1_intid, g1_inttype, idx;

	/* The interworld FIQ handlers are only expected on boot CPU. */
	assert(tzvaultd_is_boot_cpu(cpu));

	/* Confirm that the cpus are valid */
	assert(cpu < TZVAULT_IW_MAX_CPUS);

	/*
	 * Verify Routing Modifier = '0'. This bit indicates whether
	 * interrupts can be acknowledged or observed as the Highest
	 * Priority Pending Interrupt, or whether a special INTID value
	 * is returned. '0' indicates Secure Group 0 and Non-secure Group
	 * 1 interrupts can be acknowledged and observed as the highest
	 * priority interrupt at the Secure Exception level where the
	 * interrupt is taken.
	 */
	assert((read_icc_ctlr_el3() & BIT(5)) == 0U);

	/*
	 * Loop to avoid multiple FIQ context switches due to pending
	 * interrupts
	 */
	while (plat_ic_get_pending_interrupt_type() == INTR_TYPE_NS) {
		/* Read the actual INTID */
		g1_intid = plat_ic_acknowledge_interrupt_sel1();
		assert(g1_intid < TZVAULT_IW_MAX_IRQS);

		/* Bail out if this is a spurious interrupt */
		if (g1_intid == GIC_SPURIOUS_INTERRUPT) {
			break;
		}

		/*
		 * Since the IAR1 is for S-Group1 interrupts, the interrupt type
		 * would never be INTR_TYPE_EL3.
		 */
		g1_inttype = plat_ic_get_interrupt_type(g1_intid);

		if (g1_inttype == INTR_TYPE_S_EL1) {
			/*
			 * Since we have marked the interrupt active, we want
			 * to undo the active state of the interrupt. Hence, we
			 * deactivate the interrupt (by writing to a combination
			 * of EOIR + DIR) and mark it pending again. This restores
			 * the current world interrupt state back to what it was
			 * before acknowledging the interrupt.
			 */

			/* Priority drop and deactivate */
			plat_ic_end_of_interrupt_sel1(g1_intid);
			plat_ic_deactivate_interrupt_sel1(g1_intid);

			/* Mark pending */
			if (plat_ic_is_sgi(g1_intid)) {
				/* SGIs */
				plat_ic_raise_s_el1_sgi(g1_intid, read_mpidr_el1());
			} else if (IS_SPI(g1_intid) ||
				   plat_ic_is_ppi(g1_intid)) {
				plat_ic_set_interrupt_pending(g1_intid);
#if TZVAULTD_FIQ_LPI_EXTENSION
			} else if (g1_intid >= MIN_LPI_ID) {
				/* LPIs are always NS-G1 */
				ERROR("LPI not expected in Secure world %d\n", g1_intid);
				assert(1);
#endif
			} else {
				assert(1);
			}

			/* Check if more interrupts are pending */
			continue;
		}

		/* Read notification SPI for current world */
		idx = index_from_running_priority(ctx_s);
		spi = ctx_s->irq[cpu].priority_to_spi_map[idx];

		/* Set the IRQ bitmap */
		ctx_s->irq[cpu].irq_pending_bitmap[idx][g1_intid / 64] |=
			BIT(g1_intid % 64);

		/* End of interrupt */
		plat_ic_end_of_interrupt_sel1(g1_intid);

		/*
		 * Handle the case where an interrupt fires before inter
		 * world interrupts are not enabled
		 */
		if (spi != UINT16_MAX) {
			/* Assert if SPI is invalid */
			assert(IS_SPI(spi));

			/* Mark notification SPI pending */
			plat_ic_set_interrupt_pending(spi);
		}
	}

	return 0U;
}

/*
 * Handler for G1S interrupts received at EL3 when executing in non-secure
 * world
 */
static uint64_t tzvaultd_g1s_fiq_handler(uint32_t id, uint32_t flags,
			void *handle, void *cookie)
{
	uint16_t spi = UINT16_MAX, cpu = plat_my_core_pos();
	uint32_t g1_intid, g1_inttype, idx;
#if TZVAULTD_FIQ_LPI_EXTENSION
	uint16_t ppi = UINT16_MAX;
#endif

	/* The interworld FIQ handlers are only expected on boot CPU. */
	assert(tzvaultd_is_boot_cpu(cpu));

	/* Confirm that the cpus are valid */
	assert(cpu < TZVAULT_IW_MAX_CPUS);

	/*
	 * Verify Routing Modifier = '0'. This bit indicates whether
	 * interrupts can be acknowledged or observed as the Highest
	 * Priority Pending Interrupt, or whether a special INTID value
	 * is returned. '0' indicates Secure Group 0 and Non-secure Group
	 * 1 interrupts can be acknowledged and observed as the highest
	 * priority interrupt at the Secure Exception level where the
	 * interrupt is taken.
	 */
	assert((read_icc_ctlr_el3() & BIT(5)) == 0U);

	/*
	 * Loop to avoid multiple FIQ context switches due to pending
	 * interrupts
	 */
	while (plat_ic_get_pending_interrupt_type() == INTR_TYPE_S_EL1) {
		/* Read the actual INTID */
		g1_intid = plat_ic_acknowledge_interrupt_sel1();

		/* Bail out if this is a spurious interrupt */
		if (g1_intid == GIC_SPURIOUS_INTERRUPT) {
			break;
		}

		/*
		 * Due to narrow window between HPPIR read (pending status)
		 * and IAR read (acknowledge interrupt), IAR read may return
		 * current world's highest priority pending interrupt. So, we
		 * check g1_intid again to make sure it is not a current world
		 * interrupt.
		 */
		g1_inttype = plat_ic_get_interrupt_type(g1_intid);
		assert(g1_inttype != INTR_TYPE_EL3);

		if (g1_inttype == INTR_TYPE_NS) {
			/*
			 * Since we have marked the interrupt active, we want
			 * to undo the active state of the interrupt. Hence, we
			 * deactivate the interrupt (by writing to a combination
			 * of EOIR + DIR) and mark it pending again. This restores
			 * the current world interrupt state back to what it was
			 * before acknowledging the interrupt.
			 */

			/* Priority drop and deactivate */
			plat_ic_end_of_interrupt_sel1(g1_intid);
			plat_ic_deactivate_interrupt_sel1(g1_intid);

			/* Mark pending */
			if (plat_ic_is_sgi(g1_intid)) {
				/* SGIs */
				plat_ic_raise_ns_sgi(g1_intid, read_mpidr_el1());
			} else if (IS_SPI(g1_intid) ||
				   plat_ic_is_ppi(g1_intid)) {
				plat_ic_set_interrupt_pending(g1_intid);
#if TZVAULTD_FIQ_LPI_EXTENSION
			} else if (g1_intid >= MIN_LPI_ID) {
				uint32_t lpi = g1_intid - MIN_LPI_ID;
				/*
				 * We hit FIQ with Secure Group 1 Interrupt, but by the time
				 * we read IAR a higher priority LPI may arrive.
				 * Need to notify NS world to handle this case.
				 */
				assert(lpi < TZVAULT_IW_MAX_LPIS);
				idx = index_from_running_priority(ctx_ns);
				ppi = ctx_ns->irq[cpu].priority_to_ppi_map[idx];
				ctx_ns->irq[cpu].lpi_pending_bitmap[idx][lpi / 64] |=
						BIT(lpi % 64);
				/* Mark notification PPI pending */
				plat_ic_set_interrupt_pending(ppi);
#endif
			} else {
				assert(1);
			}

			/* Check if more interrupts are pending */
			continue;
		}

		/* Read notification SPI for current world */
		idx = index_from_running_priority(ctx_ns);
		spi = ctx_ns->irq[cpu].priority_to_spi_map[idx];

		/* Set the IRQ bitmap */
		ctx_ns->irq[cpu].irq_pending_bitmap[idx][g1_intid / 64] |=
			BIT(g1_intid % 64);

		/* End of interrupt */
		plat_ic_end_of_interrupt_sel1(g1_intid);

		/*
		 * Handle the case where an interrupt fires before inter
		 * world interrupts are not enabled
		 */
		if (spi != UINT16_MAX) {
			/* Assert if SPI is invalid */
			assert(IS_SPI(spi));

			/* Mark notification SPI pending */
			plat_ic_set_interrupt_pending(spi);
		}
	}

	return 0U;
}

/*
 * Common handler for the non-secure and the secure worlds. The handler examines the
 * SCR_EL3 state to identify the corresponding handler to be called.
 */
static uint64_t tzvaultd_fiq_handler(uint32_t id, uint32_t flags,
			void *handle, void *cookie)
{
	if (read_scr_el3() & SCR_NS_BIT) {
		return tzvaultd_g1s_fiq_handler(id, flags, handle, cookie);
	} else {
		return tzvaultd_g1ns_fiq_handler(id, flags, handle, cookie);
	}
}

/* Must be implemented by the platform */
uint64_t plat_get_tzvault_shmem_base_nonsecure(void)
{
	return 0U;
}

uint64_t plat_get_tzvault_shmem_base_secure(void)
{
	return 0;
}

/*
 * Initialize the shared memory for the secure and non-secure worlds and
 * enable interrupt handling.
 */
void tzvaultd_init_fiq_handlers(void)
{
	uint64_t shmem_base_nonsecure = plat_get_tzvault_shmem_base_nonsecure();
	uint64_t shmem_base_secure = plat_get_tzvault_shmem_base_secure();
	unsigned int flags;
	int ret;

	assert(shmem_base_nonsecure != 0U);
	assert(shmem_base_secure !=0);

	/* non-secure world context resides t base of shared memory */
	ctx_ns = (struct context_per_world *)(uintptr_t)(shmem_base_nonsecure +
				TZVAULT_NS_CTX_OFFSET);

	/* secure world context resides in tzdram */
	ctx_s = (struct context_per_world *)(uintptr_t)(shmem_base_secure +
				TZVAULT_S_CTX_OFFSET);

	/* TODO: don't initialize bitmaps if booting up after SC7 */

	/* initialize the IRQ bitmap and SPI map to invalid values */
	for (unsigned int i = 0U; i < TZVAULT_IW_MAX_CPUS; i++) {
		memset((void *)ctx_ns->irq[i].irq_pending_bitmap, 0,
				sizeof(ctx_ns->irq[i].irq_pending_bitmap));
		memset((void *)ctx_s->irq[i].irq_pending_bitmap, 0,
				sizeof(ctx_s->irq[i].irq_pending_bitmap));
		for (unsigned int j = 0; j < TZVAULT_IW_MAX_PRIORITIES; j++) {
			ctx_ns->irq[i].priority_to_spi_map[j] = UINT16_MAX;
			ctx_s->irq[i].priority_to_spi_map[j] = UINT16_MAX;
			ctx_ns->irq[i].priority_map[j] = UINT8_MAX;
			ctx_s->irq[i].priority_map[j] = UINT8_MAX;
		}
	}

#if TZVAULTD_FIQ_LPI_EXTENSION
	/* initialize the IRQ bitmap and PPI map to invalid values */
	for (unsigned int i = 0U; i < TZVAULT_IW_MAX_CPUS; i++) {
		memset((void *)ctx_ns->irq[i].lpi_pending_bitmap, 0,
				sizeof(ctx_ns->irq[i].lpi_pending_bitmap));
		memset((void *)ctx_s->irq[i].lpi_pending_bitmap, 0,
				sizeof(ctx_s->irq[i].lpi_pending_bitmap));
		for (unsigned int j = 0; j < TZVAULT_IW_MAX_PRIORITIES; j++) {
			ctx_ns->irq[i].priority_to_ppi_map[j] = UINT16_MAX;
			ctx_s->irq[i].priority_to_ppi_map[j] = UINT16_MAX;
		}
	}
#endif

	/* install IRQ handler for the NS world */
	flags = 0;
	set_interrupt_rm_flag(flags, SECURE);
	ret = register_interrupt_type_handler(INTR_TYPE_NS,
			tzvaultd_fiq_handler, flags);
	assert(ret == 0);
	enable_intr_rm_local(INTR_TYPE_NS, SECURE);

	/* install IRQ handler for the S-EL1 world */
	flags = 0;
	set_interrupt_rm_flag(flags, NON_SECURE);
	ret = register_interrupt_type_handler(INTR_TYPE_S_EL1,
			tzvaultd_fiq_handler, flags);
	assert(ret == 0);
	enable_intr_rm_local(INTR_TYPE_S_EL1, NON_SECURE);

	INFO("%s: complete\n", __func__);
}
