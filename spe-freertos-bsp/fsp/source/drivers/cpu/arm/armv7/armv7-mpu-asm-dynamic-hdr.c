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

/* Compiler headers */

/* Early FSP headers */
#include <misc/ct-assert.h>                     // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>                        // for U32_C, FSP_MISRA_BLOC...
#include <misc/generate-asm-hdr.h>              // for ASM_OFFSET macros...

/* Module-specific FSP headers */
#include <cpu/barriers.h>                       // for barrier_compiler, bar...
#include <cpu/sections-armv7-mpu.h>             // Immune from CT_ASSERT protection
#include <ospl/rtos-port.h>                     // for struct mpuParameters...

/*
 * Compile-time check for FSP header files
 *   Each FSP header file contains a signature unique to that file, and the
 *   FSP project.  The CT_ASSERT macro (contained in misc/ct-assert.h) can
 *   check for this signature.  If it does not exist, then the build will
 *   abort.
 *
 *   This is a trap for projects which have their own include files of the
 *   same names, but different contents.  This trap ensures that only the
 *   files from the FSP project, are built into the FSP source code.
 */
CT_ASSERT(FSP__MISC__GENERATE_ASM_HDR_H, "Header file missing or invalid.")
CT_ASSERT(FSP__CPU__BARRIERS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__OSPL__RTOS_PORT_H, "Header file missing or invalid.")

/**
 * @file armv7-mpu-asm-hdr.c
 * @brief Generates the MPU asm/C header defines.
 */

SECTION_MPU_INIT_TEXT
void mpuParameters_asm_hdr(void);

void mpuParameters_asm_hdr(void)
{
    ASM_OFFSET(MPU_INDEX_OFFSET, struct mpuParameters, index);
    ASM_OFFSET(MPU_BASE_OFFSET, struct mpuParameters, base);
    ASM_SIZEOF(MPU_PARM_LENGTH, struct mpuParameters);
    barrier_compiler();
}

