/*
 * Copyright (c) 2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdint.h>

#include <arch_helpers.h>
#include <lib/mmio.h>
#include <platform_def.h>
#include <tegra264_private.h>

u_register_t plat_get_stack_protector_canary(void)
{
	u_register_t seed;

#if ENABLE_TEGRA_TRNG_POOL
	tegra264_trng_t trng;
	int32_t ret;

	ret = tegra264_get_next_trng(&trng);
	if (ret == 0) {
		/*
		 * We received a value from the TRNG pool and will
		 * use 64-bits as the seed.
		 */
		return (u_register_t)trng.val0;
	}
#endif /* ENABLE_TEGRA_TRNG_POOL */

	/*
	 * Ideally, a random number should be returned instead.
	 * As the platform does not have any random numbers
	 * in the pool, this is better than nothing, but not
	 * really secure.
	 */
	seed = mmio_read_32(TEGRA_MISC_BASE + HARDWARE_REVISION_OFFSET);
	seed <<= 32;
	seed |= mmio_read_32(TEGRA_TMRUS_BASE);
	seed ^= read_cntpct_el0();
	return seed;
}
