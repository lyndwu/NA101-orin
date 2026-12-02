// SPDX-License-Identifier: BSD-2-Clause
/*
 * SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 */

#include <initcall.h>
#include <tee_api_types.h>
#include <tegra_bpmp_car.h>
#include <trace.h>

static TEE_Result tegra_bpmp_init(void)
{
	paddr_t tx_base = 0;
	int err = 0;

	err = get_tz_bpmp_tx_base(&tx_base);
	if (err) {
		EMSG("Failed to cache TZ-BPMP shared-memory base: %d", err);
		return TEE_ERROR_GENERIC;
	}

	return TEE_SUCCESS;
}
driver_init(tegra_bpmp_init);
