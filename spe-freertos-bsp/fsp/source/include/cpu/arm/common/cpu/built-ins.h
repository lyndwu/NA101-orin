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

#ifndef CPU__BUILT_INS_H
#define CPU__BUILT_INS_H
#define FSP__CPU__BUILT_INS_H                    1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>          // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */

/**
 * @file built-ins.h
 * @brief Definitions for various ARM built in instructions
 */

/**
 * @brief Count Leading Zeros
 *
 * This function will return the number of leading zeros in
 * a value.  If the value is 0 it will return 32.
 *
 * @return a value between 0 and 32 indicating the number of
 * leading zeros in the input value.
 */
static inline uint32_t arm_builtin_clz(uint32_t value)
{
    uint32_t            count;

    __asm__ __volatile__("clz %0, %1\n\t"
                         : "=r" (count) : "r" (value) );

    return count;
}

#endif
