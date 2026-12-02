/*
 * Copyright (c) 2025, Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef PER_CPU_IMPL_H
#define PER_CPU_IMPL_H

#include <common/bl_common.h>
#include <lib/per_cpu/per_cpu_defs.h>
#include <plat/common/platform.h>

/* section where per-cpu objects using per-cpu framework would reside */
#define PER_CPU_SECTION_NAME	".per_cpu"

/* section where per-cpu base object using per-cpu framework would reside */
#define BASE_PER_CPU_SECTION_NAME	".per_cpu_base"

/* per cpu section size for a single CPU/PE */
#define PER_CPU_UNIT_SIZE	(PER_CPU_END_UNIT_CLA - PER_CPU_START_UNIT)
#define PER_CPU_OFFSET(x)	(x - PER_CPU_START)

/*******************************************************************************
 * per-cpu definer and accessor interfaces
 ******************************************************************************/

/* Declare a per-cpu object */
#define DECLARE_PER_CPU(TYPE, NAME)				\
	extern TYPE NAME

/* Define a per-cpu object */
#define DEFINE_PER_CPU(TYPE, NAME)				\
	TYPE NAME						\
	__section(PER_CPU_SECTION_NAME)

/* Declare the first per-cpu object in the entire per-cpu region */
#define DECLARE_PER_CPU_BASE(TYPE, NAME)			\
	DECLARE_PER_CPU(TYPE, NAME)

/* Define the first per-cpu object in the entire per-cpu region */
#define DEFINE_PER_CPU_BASE(TYPE, NAME)				\
	TYPE NAME __section(BASE_PER_CPU_SECTION_NAME);		\
	char __unique_per_cpu_base_guard __attribute__((used))

/* Get a pointer to a per-cpu object for a given CPU */
#define FOR_CPU_PTR(NAME, CPU) __extension__			\
	((__typeof__(&NAME))					\
	(per_cpu_compute_for_cpu_ptr((uint16_t)CPU, (uintptr_t)&NAME)))

/* Get a per-cpu object value for a given CPU */
#define FOR_CPU(NAME, CPU)					\
	(*FOR_CPU_PTR(NAME, CPU))

/*
 * Get a pointer to a per-cpu object for the current CPU. In order to optimize
 * the stubs, CPU as an additional argument is supported. This would be ignored
 * in the implementation path as tpidr_el3 is utilized.
 */
#define THIS_CPU_PTR(NAME, ...) __extension__			\
	((__typeof__(&NAME))					\
	(per_cpu_compute_this_cpu_ptr((uintptr_t)&NAME)))

/* Get a pointer to the base per-cpu object for a given CPU */
#define BASE_FOR_CPU_PTR(NAME, CPU) __extension__		\
	FOR_CPU_PTR(NAME, CPU)

/* Get a per-cpu object value for a given current CPU */
#define THIS_CPU(NAME, ...)					\
	(*THIS_CPU_PTR(NAME))

/*
 * Get a pointer to the base per-cpu object for the current CPU. In order to
 * optimize the stubs, CPU as an additional argument is supported. This would be
 * ignored in the implementation path as tpidr_el3 is utilized.
 */
#define BASE_THIS_CPU_PTR(NAME, ...) __extension__		\
	({							\
		((__typeof__(&NAME))				\
		(read_tpidr_el3()));				\
	})

/*******************************************************************************
 * Functions
 ******************************************************************************/

uintptr_t plat_get_node_base(int cpu);
uintptr_t per_cpu_compute_for_cpu_ptr(uint16_t cpu, uintptr_t addr);
uintptr_t per_cpu_compute_this_cpu_ptr(uintptr_t addr);

#endif /* PER_CPU_IMPL_H */
