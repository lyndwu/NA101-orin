/*
 * SPDX-FileCopyrightText: Copyright (c) 2021-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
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
#ifndef MISC__GENERATE_ASM_HDR_H
#define MISC__GENERATE_ASM_HDR_H
#define FSP__MISC__GENERATE_ASM_HDR_H   1

/* Compiler headers */
#include <stddef.h>

/* Early FSP headers */

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>                                // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */

/**
 * @file generate-asm-hdr.h
 * @brief Generate C/asm data structure member offset defines.
 *
 * This file provides macros for generating data structure member
 * offset defines that are used in both C source and assembly for
 * the purpose of maintaining the offsets of the members.
 */
#define ASM_DEFINE(_s_, _v_)                                                  \
    __asm__ __volatile__ ("##define " #_s_ " %0 \n" : : "i" (_v_))

#define ASM_OFFSET(_sym_, _struct_, _member_)                                 \
    ASM_DEFINE(_sym_, offsetof(_struct_, _member_))

#define ASM_SIZEOF(_sym_, _struct_)                                           \
    ASM_DEFINE(_sym_, sizeof(_struct_))

#endif /* MISC__GENERATE_ASM_HDR_H */
