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

#ifndef FRROR__COMMON_ERRORS_H          // Intentionally misspelled to avoid CERT-C violation
#define FRROR__COMMON_ERRORS_H          // Intentionally misspelled to avoid CERT-C violation
#define FSP__ERROR__COMMON_ERRORS_H                     1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>                // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD
#include <base/module-id.h>             // IWYU pragma: export
                                        // IWYU pragma: no_include "base/module-id.h"
/* Module-specific FSP headers */

/* Header guard protection */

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
CT_ASSERT(FSP__BASE__MODULE_ID_H, "Header file missing or invalid.")

/*
 * Common error codes
 */
#define E_SUCCESS               (error_t)(0UL)
#define E_INVALID_PARAM         MODULE_ERROR(COMMON, 1UL)
#define E_BUSY                  MODULE_ERROR(COMMON, 2UL)
#define E_NOTSUPPORTED          MODULE_ERROR(COMMON, 3UL)
#define E_TIMEOUT               MODULE_ERROR(COMMON, 4UL)
#define E_PERM                  MODULE_ERROR(COMMON, 5UL)
#define E_FAULT                 MODULE_ERROR(COMMON, 6UL)
#define E_DT_BUS_INFO_NOT_FOUND MODULE_ERROR(COMMON, 7UL)
#define E_NO_ACCESS             MODULE_ERROR(COMMON, 8UL)
#define E_INVALID_STATE         MODULE_ERROR(COMMON, 9UL)

/*
 * Common error-related typedef declarations
 */
#ifdef PROJECT_ERROR_T
typedef PROJECT_ERROR_T error_t;
// Sanity to confirm error_t can fit module error
// module error size should at least be less than error_t
CT_ASSERT((MODULE_ERROR_SIZE/8UL) < sizeof(error_t), "Incompatible error type for PROJECT_ERROR_T")
#else
typedef int32_t error_t;
#endif
#endif
