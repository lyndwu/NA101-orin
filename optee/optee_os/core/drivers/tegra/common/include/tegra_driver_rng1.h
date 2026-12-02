// SPDX-License-Identifier: BSD-2-Clause
/*
 * SPDX-FileCopyrightText: Copyright (c) 2022-2025, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 */

#ifndef __TEGRA_DRIVER_RNG1_H__
#define __TEGRA_DRIVER_RNG1_H__

#if defined(PLATFORM_FLAVOR_t234) || defined(PLATFORM_FLAVOR_t239)
#define TEGRA_RNG1_BASE      0x03b70000
#define TEGRA_RNG1_SIZE      0x10000
#endif

#if defined(PLATFORM_FLAVOR_t264)
#define TEGRA_RNG1_BASE      0x8189870000
#define TEGRA_RNG1_SIZE      0x8000
#endif

TEE_Result tegra_rng1_map_regs(vaddr_t *va);

#endif
