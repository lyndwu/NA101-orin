/*
 * SPDX-FileCopyrightText: Copyright (c) 2016-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef DEBUG__ASSERT_H
#define DEBUG__ASSERT_H
#define FSP__DEBUG__ASSERT_H                            1

/* Compiler headers */
#include <stdint.h>                 // for uint32_t
#include <stdbool.h>                // for bool

/* Early FSP headers */
#include <misc/ct-assert.h>         // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>            // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <debug/abort.h>            // IWYU pragma: export
                                    // IWYU pragma: no_include "debug/abort.h"
#include <debug/abort-sys-codes.h>  // IWYU pragma: export
                                    // IWYU pragma: no_include "debug/abort-sys-codes.h"
#include <debug/sections-assert.h>  /* Immune from CT_ASSERT protection */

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
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__DEBUG__ABORT_H, "Header file missing or invalid.")
CT_ASSERT(FSP__DEBUG__ABORT_SYS_CODES_H, "Header file missing or invalid.")

void fsp_assert(const bool assertion,
            const char * const filename,
            const uint32_t linenum)       SECTION_ASSERT_TEXT;

#if defined(DEBUG_ASSERTS) && (DEBUG_ASSERTS==1)
#define ASSERT(_b_)                                                             \
        {                                                                       \
        static const char f[] USED SECTION_ASSERT_RODATA = __FILE__;            \
                                                                                \
        fsp_assert(_b_, &f[0], __LINE__);                                           \
        }
#else
#define ASSERT(_b_)             if (!(_b_)) { tegra_abort(ABORT_ASSERT, 0U); }
#endif

void assert_hook(const char * const filename,
                 const uint32_t linenum);

#endif
