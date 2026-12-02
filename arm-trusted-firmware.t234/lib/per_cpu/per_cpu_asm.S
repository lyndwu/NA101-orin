/*
 * Copyright (c) 2025, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef PER_CPU_ASM_S
#define PER_CPU_ASM_S

#include <arch.h>
#include <asm_macros.S>
#include <lib/per_cpu/per_cpu_defs.h>

.globl plat_get_node_base

/* -----------------------------------------------------------------
 * Gets the base address of .per_cpu section. When NUMA awareness is
 * enabled, it is the platforms responsibility to implement
 * plat_per_cpu_section_base.
 *
 * This function would be called by asm and C routines. If NUMA awareness is
 * enabled, care must be taken to preserve the clobber list.
 *
 * args - cpu in x0
 * ret  - per cpu section address in x0.
 * -----------------------------------------------------------------
 */
func plat_get_node_base
#if !NUMA_AWARE_PER_CPU
	adrp	x0, __PER_CPU_START__
	add	x0, x0, :lo12:__PER_CPU_START__
#else
	/* Intentionally using 'b' instead of 'bl' to avoid creating
	 * a return address. This saves the link register (LR) from being
	 * clobbered and reduces the clobber list in the calling context.
	 * Any future updates to append code after the branch would mean
	 * moving from the branch from "b" to "bl".
	 */
	b	plat_per_cpu_section_base
#endif
	ret
endfunc plat_get_node_base

#endif /* PER_CPU_ASM_S*/
