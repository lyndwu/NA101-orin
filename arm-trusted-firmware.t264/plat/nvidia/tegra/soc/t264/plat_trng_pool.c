/*
 * Copyright (c) 2024, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <common/bl_common.h>
#include <errno.h>
#include <string.h>
#include <tegra264_private.h>
#include <tegra_private.h>
#include <tegra_def.h>

/* Maximum number of TRNG values in the pool */
#define MAX_NUM_TRNG_VALUES			U(150)

/* Array to store 128-bit TRNG values */
static tegra264_trng_t tegra264_trng_pool[MAX_NUM_TRNG_VALUES];

/* Index of the next available TRNG value */
static uint32_t pool_index = MAX_NUM_TRNG_VALUES;

/*
 * Initialize the pool from values provided by previous bootloader
 *
 * Return 0 on success, -EINVAL on failure
 */
int32_t tegra264_initialize_trng_pool(void)
{
	bl31_plat_params_t *tegra264_plat_params = bl31_get_plat_params();

	/* Sanity check pool properties */
	if ((tegra264_plat_params->trng_pool_base == ULL(0)) ||
	    (tegra264_plat_params->trng_pool_base == ULL(0xBAADBAAD)) ||
	    (tegra264_plat_params->trng_pool_entries > MAX_NUM_TRNG_VALUES)) {
		return -EINVAL;
	}

	/* Copy TRNG values to internal memory structure */
	(void)memcpy((void *)tegra264_trng_pool,
		(const void *)(uintptr_t)tegra264_plat_params->trng_pool_base,
		tegra264_plat_params->trng_pool_entries * sizeof(tegra264_trng_t));

	/* Initialize the index value now that the pool has been filled */
	pool_index = U(0);

	INFO("TRNG pool initialized successfully\n");

	return 0;
}

/*
 * Return the next available TRNG value
 *
 * 0 on success; -ENOENT on failure
 */
int32_t tegra264_get_next_trng(tegra264_trng_t *rng_val)
{
	bl31_plat_params_t *tegra264_plat_params = bl31_get_plat_params();

	/* confirm that the pool is not empty */
	if (pool_index == tegra264_plat_params->trng_pool_entries) {
		return -ENOENT;
	}

	/* return the next available TRNG value */
	rng_val->val0 = tegra264_trng_pool[pool_index].val0;
	rng_val->val1 = tegra264_trng_pool[pool_index].val1;

	/* Discard the used values */
	tegra264_trng_pool[pool_index].val0 = U(0);
	tegra264_trng_pool[pool_index].val1 = U(0);

	/* Increment the pool index to discard the used value */
	pool_index++;

	return 0;
}
