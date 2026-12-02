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

#ifndef DEBUG__TEGRA_DEBUG_H
#define DEBUG__TEGRA_DEBUG_H
#define FSP__DEBUG__TEGRA_DEBUG_H                       1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <misc/attributes.h>
#include <misc/bitops.h>
#include <misc/macros.h>       // START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <debug/sections-debug.h>                       /* Immune from CT_ASSERT protection */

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
CT_ASSERT(FSP__MISC__ATTRIBUTES_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__BITOPS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")

#define TEGRA_DEBUG_WAIT_BOOT           BIT(0)

#if defined(DEBUG_WAIT) && (DEBUG_WAIT==1)
#define DEBUG_WAIT_BOOT_FL              TEGRA_DEBUG_WAIT_BOOT
#else
#define DEBUG_WAIT_BOOT_FL              0
#endif

void debugger_wait(const uint32_t wait)         SECTION_DEBUG_TEXT;
void debugger_wait_bp(const uint32_t wait)      NO_INLINE SECTION_DEBUG_TEXT;

#if defined(DEBUG_WAIT) && (DEBUG_WAIT==1)
#define DEBUGGER_WAIT(_w_)              debugger_wait(_w_)
#else
#define DEBUGGER_WAIT(_w_)
#endif

#endif
