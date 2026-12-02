/*
 * Copyright (c) 2025, Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef PER_CPU_STUBS_H
#define PER_CPU_STUBS_H

#include <plat/common/platform.h>

/*******************************************************************************
 * definer and accessor interfaces
 *******************************************************************************
 * The macros defined here allow declaring and accessing objects that
 * are allocated in the standard .bss section, not in the dedicated .per_cpu
 * section. This is useful for less complex platforms.
 *
 * The objects declared using these macros are defined as arrays, where each
 * element corresponds to a CPU core. The size of the array is determined by
 * PLATFORM_CORE_COUNT, which reflects the total number of cores supported.
 *
 * Static definitions can be used for such objects when global visibility is
 * not needed, otherwise, use DECLARE_* macros to make them globally visible
 * (declared as extern).
 *
 * Usage Example:
 *	DECLARE_PER_CPU(int, per_cpu_object);
 *	--> Expands to: extern int per_cpu_object[PLATFORM_CORE_COUNT];
 *
 * NOTE: Since these objects are not placed in a .per_cpu section, they do not
 * benefit from layout optimizations and cache thrashing.
 ******************************************************************************/

/* Declare a object */
#define DECLARE_PER_CPU(TYPE, NAME)				\
	extern TYPE NAME[PLATFORM_CORE_COUNT]

/* Define a object */
#define DEFINE_PER_CPU(TYPE, NAME)				\
	TYPE NAME[PLATFORM_CORE_COUNT]

/* Get a pointer to a object for a given CPU */
#define FOR_CPU_PTR(NAME, CPU)					\
	(&(NAME)[CPU])

/* Alias for DECLARE_PER_CPU in stub mode to ensure compatibility
 * with per_cpu
 */
#define DECLARE_PER_CPU_BASE(TYPE, NAME)			\
	DECLARE_PER_CPU(TYPE, NAME)

/* Alias for DEFINE_PER_CPU in stub mode to ensure compatibility
 * with per_cpu
 */
#define DEFINE_PER_CPU_BASE(TYPE, NAME)				\
	DEFINE_PER_CPU(TYPE, NAME)

/* Alias for FOR_CPU_PTR in stub mode to ensure compatibility
 * with per_cpu
 */
#define BASE_FOR_CPU_PTR(NAME, CPU)				\
	FOR_CPU_PTR(NAME, CPU)

/* Get a object value for a given CPU */
#define FOR_CPU(NAME, CPU)					\
	(*FOR_CPU_PTR(NAME, CPU))

/*
 * Get a pointer to a object for the current CPU.
 * Certain routines pre-calculate the calling CPU's position in a local
 * variable. In-order to avoid calling plat_my_core_pos() twice, the CPU
 * index can be taken as a hint in this overloaded macro. The macro would
 * switch to use the hint CPU, if provided. If a hint is not provided, it would
 * resolve to find the current core position using plat_my_core_pos()
 */
#define THIS_CPU_PTR_NO_HINTS(NAME)	(&(NAME)[plat_my_core_pos()])
#define THIS_CPU_PTR_HINTS(NAME, CPU)	(&(NAME)[CPU])
#define THIS_CPU_PTR_MACRO(_1, _2, NAME, ...)	NAME

#define THIS_CPU_PTR(...)					\
	THIS_CPU_PTR_MACRO(__VA_ARGS__, THIS_CPU_PTR_HINTS,	\
	THIS_CPU_PTR_NO_HINTS)(__VA_ARGS__)

/* Get a object value for a given current CPU */
#define THIS_CPU(...)						\
	(*THIS_CPU_PTR(__VA_ARGS__))

#ifndef __aarch64__
/* Alias for THIS_CPU_PTR in stub mode to ensure compatibility
 * with per_cpu
 */
#define BASE_THIS_CPU_PTR(...)					\
	THIS_CPU_PTR(__VA_ARGS__)
#else
/* Efficient access to data using tpidr_el3 as the base pointer. Ignore the CPU
 * hint as tpidr_el3 is being used
 */
#define BASE_THIS_CPU_PTR(NAME, ...) __extension__		\
	({							\
		((__typeof__(&NAME[0]))				\
		(read_tpidr_el3()));				\
	})
#endif

#endif /* PER_CPU_STUBS_H */
