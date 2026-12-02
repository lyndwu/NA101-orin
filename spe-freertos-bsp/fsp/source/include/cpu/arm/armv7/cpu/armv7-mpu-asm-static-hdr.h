/*
 * SPDX-FileCopyrightText: Copyright (c) 2019-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

/*
 * This file provides the interfaces for the SafeRTOS MPU functions for
 * ARMv7 CPUs (notably the Cortex R5)
 */
#ifndef CPU__ARMV7_MPU_ASM_STATIC_HDR_H
#define CPU__ARMV7_MPU_ASM_STATIC_HDR_H
#define FSP__CPU__ARMV7_MPU_ASM_STATIC_HDR_H    1

/*
 * Offsets in mpuParameters structure.  These *must* match
 * the structure layout.
 */
#define MPU_INDEX_OFFSET        #8      // offset of index field
#define MPU_BASE_OFFSET         #16     // offset of base field

/*
 * Length of the mpuParameters structure.  It *must* match the
 * structure layout.
 */
#define MPU_PARM_LENGTH         #28     // number of bytes
#endif
