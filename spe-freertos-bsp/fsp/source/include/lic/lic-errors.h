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

#ifndef LIC__LIC_ERRORS_H
#define LIC__LIC_ERRORS_H
#define FSP__LIC__LIC_ERRORS_H                          1

/* Compiler headers */

/* Early FSP headers */
#include <misc/ct-assert.h>             // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <base/module-id.h>	            // IWYU pragma: export
                                        // IWYU pragma: no_include "base/module-id.h"
#include <misc/macros.h>                // for END_RFD_BLOCK, START_RFD_BLOCK

/* Module-specific FSP headers */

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
    CT_ASSERT(FSP__BASE__MODULE_ID_H, "Header file missing or invalid.")
    CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")

/**
 * @file lic-errors.h
 * @brief Error codes that are specific to the lic
 */

#define E_LIC_NULL_PTR          MODULE_ERROR(LIC, 0UL)
#define E_LIC_NO_CHANS          MODULE_ERROR(LIC, 1UL)
#define E_LIC_NO_IRQ            MODULE_ERROR(LIC, 2UL)
#define E_LIC_NO_MAP            MODULE_ERROR(LIC, 3UL)
#define E_LIC_INVALID_PARAM     MODULE_ERROR(LIC, 4UL)
#define E_LIC_INVALID_IRQ       MODULE_ERROR(LIC, 5UL)

#endif  /* LIC__LIC_ERRORS_H */
