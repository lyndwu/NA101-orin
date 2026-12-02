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

#ifndef AST__AST_ERRORS_H
#define AST__AST_ERRORS_H
#define FSP__AST__AST_ERRORS_H                          1

/* Compiler headers */

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <base/module-id.h>             // IWYU pragma: export
                                        // IWYU pragma: no_include "base/module-id.h"
#include <misc/macros.h>                // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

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

/**
 * @brief Macro definitions for errors from AST layer
 *
 * @macro-title AST error codes
 *
 * @E_AST_INVALID_VMINDEX             Error value returned for invalid VM index
 * @E_AST_INVALID_AST_BASE            Error value returned for invalid or NULL
 *                                    AST base addresses
 * @E_AST_GLOBALLY_LOCKED             Error value returned if request could not
 *                                    be processed because AST is globally locked.
 * @E_AST_REGION_DISABLED             Error value returned if request could not
 *                                    be processed because AST region is disabled
 * @E_AST_REGION_STREAMID_DISABLED    Error value returned if request could not
 *                                    be processed because AST region streamID is
 *                                    disabled
 * E_AST_INVALID_INPUT_PARAMETERS     Error value returned for invalid or NULL
 *                                    input parameters
 * E_AST_INVALID_PHY_REGION_REQUEST   Error value returned when the request is
 *                                    not applicable to regions mapped with
 *                                    physical streamID
 * E_AST_NOT_SUPPORTED                Error value returned when the function
 *                                    is not supported on a particular SoC
 */
#define E_AST_INVALID_VMINDEX            MODULE_ERROR(AST,1UL)
#define E_AST_INVALID_AST_BASE           MODULE_ERROR(AST,2UL)
#define E_AST_GLOBALLY_LOCKED            MODULE_ERROR(AST,3UL)
#define E_AST_REGION_DISABLED            MODULE_ERROR(AST,4UL)
#define E_AST_REGION_STREAMID_DISABLED   MODULE_ERROR(AST,5UL)
#define E_AST_INVALID_INPUT_PARAMETERS   MODULE_ERROR(AST,6UL)
#define E_AST_INVALID_PHY_REGION_REQUEST MODULE_ERROR(AST,7UL)
#define E_AST_NOT_SUPPORTED              MODULE_ERROR(AST,8UL)

#endif
