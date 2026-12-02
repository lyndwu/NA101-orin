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

#ifndef CPU__ARMV7_EXCEPTION_H
#define CPU__ARMV7_EXCEPTION_H
#define FSP__CPU__ARMV7_EXCEPTION_H              1

#ifndef __ASSEMBLER__

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */
#include <misc/attributes.h>

/* Hardware headers */

/* Late FSP headers */

/* Module-specific FSP headers */
#endif

#define DATA_ABORT 0
#define PREFETCH_ABORT 1
#define UNDEFINED_INSTRUCTION 2

#ifndef __ASSEMBLER__

struct armv7_exception_frame {
        uint32_t sp;
        uint32_t lr;
        uint32_t spsr;
        uint32_t r0;
        uint32_t r1;
        uint32_t r2;
        uint32_t r3;
        uint32_t r4;
        uint32_t r5;
        uint32_t r6;
        uint32_t r7;
        uint32_t r8;
        uint32_t r9;
        uint32_t r10;
        uint32_t r11;
        uint32_t r12;
        uint32_t pc;
};

NO_RETURN void armv7_exception(uint32_t type, struct armv7_exception_frame *frame);

typedef struct {
    uint32_t                            type;
    struct armv7_exception_frame        *frame;
    uint32_t                            dfar;
    uint32_t                            dfsr;
    uint32_t                            adfsr;
    uint32_t                            ifar;
    uint32_t                            ifsr;
    uint32_t                            aifsr;
} armv7_exception_t;


void exception_hook(const armv7_exception_t * const exception);

#endif /* !defined __ASSEMBLER__ */

#endif /* !defined CPU__ARMV7_EXCEPTION_H */
