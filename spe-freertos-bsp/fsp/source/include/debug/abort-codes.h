/*
 * SPDX-FileCopyrightText: Copyright (c) 2018-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef DEBUG__ABORT_CODES_H
#define DEBUG__ABORT_CODES_H
#define FSP__DEBUG__ABORT_CODES_H                       1

/* Compiler headers */

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>          // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <misc/bitops.h>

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
CT_ASSERT(FSP__MISC__BITOPS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")

/*
 * Abort codes are divided as follows:
 * Bits         Field           Description
 * 15-8         SUBSYSTEM       Which subsystem generated the Abort
 * 7-0          CODE            Code which is specific to the sub-system
 *
 * The subsystems are free to define their own values for the CODE field.
 * The values for the subsystem field are defined below along with various
 * macros for constructing overall abort codes.
 */

#define MODULE_ABORT_ID(_id_)           (((uint32_t)(MODULE_ID_##_id_)) << 8UL)
#define ABORT_CODE(_id_, _code_)        (MODULE_ABORT_ID(_id_)                  \
                                         | (EXTRACT((_code_), 7UL, 0UL, uint32_t)))

#endif
