/*
 * Copyright (c) 2025, Arm Limited and Contributors. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch_helpers.h>

#include <lib/per_cpu/per_cpu.h>

uintptr_t per_cpu_compute_for_cpu_ptr(uint16_t cpu, uintptr_t addr)
{
	return (plat_get_node_base(cpu) +
	PER_CPU_OFFSET(addr) +
	((cpu % PER_CPU_NODE_CORE_COUNT) * PER_CPU_UNIT_SIZE));
}

uintptr_t per_cpu_compute_this_cpu_ptr(uintptr_t addr)
{
	return (read_tpidr_el3() + PER_CPU_OFFSET(addr));
}
