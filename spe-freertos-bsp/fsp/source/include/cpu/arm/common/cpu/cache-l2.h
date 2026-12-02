/*
 * SPDX-FileCopyrightText: Copyright (c) 2015-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef CPU__CACHE_L2_H
#define CPU__CACHE_L2_H
#define FSP__CPU__CACHE_L2_H                    1

/* Compiler headers */
#include <stddef.h>

/* Early FSP headers */

/* Hardware headers */

/* Late FSP headers */

/* Module-specific FSP headers */

/*
 * Level 2 cache functions. Automatically called by the main cache functions
 * at the appropriate time.
 */

void cache_l2_disable(void);
void cache_l2_enable(void);
void cache_l2_invalidate(void *base, size_t length);
void cache_l2_clean(const void *base, size_t length);

#endif
