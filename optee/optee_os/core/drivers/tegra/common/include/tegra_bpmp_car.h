// SPDX-License-Identifier: BSD-2-Clause
/*
 * SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 */

#ifndef __TEGRA_BPMP_CAR_H__
#define __TEGRA_BPMP_CAR_H__

#include <stdint.h>
#include <types_ext.h>

/* T264 BPMP clock/reset IDs from the public Tegra264 DT bindings. */
#define TEGRA264_CLK_SPI1	42U
#define TEGRA264_RESET_SPI1	36U

int get_tz_bpmp_tx_base(paddr_t *base);
int tz_bpmp_clk_set_rate(uint32_t mod_id, int64_t rate, int64_t *rate_set);
int tz_bpmp_clk_enable(uint32_t mod_id);
int tz_bpmp_clk_disable(uint32_t mod_id);
int tz_bpmp_reset_assert(uint32_t mod_id);
int tz_bpmp_reset_deassert(uint32_t mod_id);

#endif /* __TEGRA_BPMP_CAR_H__ */
