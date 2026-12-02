/*
 * Copyright (c) 2025, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef RDV3_PER_CPU_S
#define RDV3_PER_CPU_S

#include <asm_macros.S>
#include <lib/per_cpu/per_cpu_defs.h>

.globl plat_dcache_clean_per_cpu
.globl plat_dcache_invalidate_per_cpu
.globl plat_zero_init_per_cpu_section
.globl plat_per_cpu_section_base

/* ----------------------------------------------------------------------------
 * Zero-initialization all nodes .per_cpu section
 * Clobbers : x0 - x3, x5, x10, x30
 * ----------------------------------------------------------------------------
*/
func plat_zero_init_per_cpu_section
	mov	x10, x30
	/* Zeromem requires x1 to be populated with the size */
	adrp	x0, __PER_CPU_START__
	add	x0, x0, :lo12:__PER_CPU_START__
	adrp	x1, __PER_CPU_END__
	add	x1, x1, :lo12:__PER_CPU_END__
	sub	x1, x1, x0

	/* Load the base address of array */
	adrp	x5, per_cpu_nodes_base
	add	x5, x5, :lo12:per_cpu_nodes_base

	/* Start with 1st node */
	mov	x3, #1
1:
	/* Compare with number of nodes */
	cmp	x3, #NRD_CHIP_COUNT
	bge	2f

	/* Calculate the address of base[x0] */
	/* Assuming uintptr_t is 8 bytes */
	add	x0, x5, x3, lsl #3
	ldr	x0, [x0]
	/* zeromem clobbers x4 */
	bl	zeromem
	add	x3, x3, #1
	b	1b

2:
	mov	x30, x10
	ret
endfunc plat_zero_init_per_cpu_section

/* ----------------------------------------------------------------------------
 * Calculate per cpu section base for particular cpu.
 * Clobbers : x0 - x1
 * return per cpu section base address in x0
 * ----------------------------------------------------------------------------
*/
func plat_per_cpu_section_base
	mov	x1, #PLATFORM_NODE_CORE_COUNT
	/* x0 = cpu_idx(x0) / (PLATFORM_NODE_CORE_COUNT) */
	udiv	x0, x0, x1

	/* Load the base address of array */
	adrp	x1, per_cpu_nodes_base
	add	x1, x1, :lo12:per_cpu_nodes_base

	/* Calculate the address of base[x0] */
	/* Assuming uintptr_t is 8 bytes */
	add	x1, x1, x0, lsl #3
	/* Loading x0 with particular per cpu section base address in x0 */
	ldr	x0, [x1]
	ret
endfunc plat_per_cpu_section_base


/* ----------------------------------------------------------------------------
 * Stub: Platform-specific D-Cache clean for .per_cpu section
 *
 * This is a no-op placeholder. Platforms without hardware-managed coherency
 * may override this function to clean the .per_cpu section from the data cache
 * before booting secondary CPUs.
 *
 * The RDV3 platform does not require this implementation as it features
 * HW_MANAGED_COHERENCY.
 * ----------------------------------------------------------------------------
 */
func plat_dcache_clean_per_cpu
	ret
endfunc plat_dcache_clean_per_cpu


/* ----------------------------------------------------------------------------
 * Stub: Invalidate cache for .data section (e.g., per_cpu_nodes_base)
 *
 * This is a no-op placeholder. Platforms that require explicit data cache
 * invalidation for initialized memory in the .data section such as the
 * per_cpu_nodes_base should override this function.
 *
 * The RDV3 platform does not require this implementation as it features
 * HW_MANAGED_COHERENCY.
 * ----------------------------------------------------------------------------
 */
func plat_dcache_invalidate_per_cpu
	ret
endfunc plat_dcache_invalidate_per_cpu

#endif /* RDV3_PER_CPU_S*/
