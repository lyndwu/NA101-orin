/*
 * SPDX-FileCopyrightText: Copyright (c) 2020-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef CPU__SMPLOCK_TYPES_H
#define CPU__SMPLOCK_TYPES_H
#define FSP__CPU__SMPLOCK_TYPES_H                   1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/**
 * @brief Armv7 architecture specific smplock structure
 */
typedef struct {
    /*
     * FIXME: smplocks are not used currently for FSP ARMV7. To avoid the
     * compiler errors resulting from empty struct declarations, just create
     * a uint32_t member field. This can be changed when the real use case
     * arises.
     */
    uint32_t lock;
} arch_smplock_t;

#endif
