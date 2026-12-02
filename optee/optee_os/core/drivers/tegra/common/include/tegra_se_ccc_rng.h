/*
 * SPDX-FileCopyrightText: Copyright (c) 2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef __TEGRA_SE_CCC_RNG_H__
#define __TEGRA_SE_CCC_RNG_H__

status_t tegra_se_ccc_configure_rng1(vaddr_t base);
status_t tegra_se_ccc_genrnd(uint8_t *output, uint32_t output_len);

#endif /* __TEGRA_SE_CCC_RNG_H__ */

