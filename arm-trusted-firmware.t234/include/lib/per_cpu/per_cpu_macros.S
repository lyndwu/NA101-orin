/*
 * Copyright (c) 2025, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef PER_CPU_MACROS_S
#define PER_CPU_MACROS_S

#include <arch.h>
#include <asm_macros.S>
#include <lib/per_cpu/per_cpu_defs.h>

/* -----------------------------------------------------------------
 *
 * cpu_data_t * base_this_cpu_ptr(void)
 *
 * Return the base per-cpu object pointer for the calling CPU
 *
 * This can be called without a valid stack.
 * Clobbers: None
 * -----------------------------------------------------------------
 */
.macro base_this_cpu_ptr _reg
	mrs \_reg, tpidr_el3
.endm

/* -----------------------------------------------------------------
 *	Expects cpu num to be passed in _cpu.
 *	returns cpu specific per cpu section's offset address in x0.
 *	Clobbers: x0 - x3
 * -----------------------------------------------------------------
 */
.macro  per_cpu_pe_addr _cpu
	mov	x3, \_cpu
#if NUMA_AWARE_PER_CPU
	/* Get base address of per_cpu section */
	bl	plat_get_node_base
	mov	x1, x0
	mov	x0, #PER_CPU_NODE_CORE_COUNT
	udiv	x2, x3, x0
	/* x3 = cpu % PER_CPU_NODE_CORE_COUNT */
	msub	x3, x2, x0, x3
#else
	adrp	x1, __PER_CPU_START__
	add	x1, x1, :lo12:__PER_CPU_START__
#endif /* NUMA_AWARE_PER_CPU */

	/* Compute size of per_cpu section */
	ldr x2, = __PER_CPU_UNIT_SECTION_SIZE__

	/* Find current cpu's offset */
	madd	x0, x3, x2, x1
.endm

/* -----------------------------------------------------------------
 *	Populates tpidr_el3  with cpu specific per cpu section's
 *	offset address.
 *	Clobbers: x0 - x3
 * -----------------------------------------------------------------
 */
.macro per_cpu_init
#if NUMA_AWARE_PER_CPU
	/* Invalidate the object, if any, that holds per-cpu data,
	 * in case the corresponding sections reside in normal data memory.
	 * This ensures cache coherence when accessing per-cpu data.
	 */
	bl	plat_dcache_invalidate_per_cpu
#endif
	bl	plat_my_core_pos
	per_cpu_pe_addr x0
	/* Update tpidr_el3 with offset */
	msr	tpidr_el3, x0
.endm

#endif
