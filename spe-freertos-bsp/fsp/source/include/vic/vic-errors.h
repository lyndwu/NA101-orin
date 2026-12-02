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

#ifndef VIC__VIC_ERRORS_H
#define VIC__VIC_ERRORS_H
#define FSP__VIC__VIC_ERRORS_H                          1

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
#ifndef DOXYGEN_SHOULD_SKIP_THIS
CT_ASSERT(FSP__BASE__MODULE_ID_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
#endif
/*
 * @defgroup VIC_ERRORS VIC error codes
 * @brief Macro definitions for errors from IRQ and VIC layer
 * @}
 */
/** Error value returned for invalid vector ID */
#define E_VIC_INVALID_VECTOR               MODULE_ERROR(VIC,1UL)
/** Error value returned for invalid VIC instance ID */
#define E_VIC_INVALID_VIC_INSTANCE         MODULE_ERROR(VIC,2UL)
/** Error value returned for NULL input parameter */
#define E_VIC_NULL_INPUT_PARAMETER         MODULE_ERROR(VIC,3UL)
/** Error value returned for invalid input parameter */
#define E_VIC_INVALID_INPUT_PARAMETER      MODULE_ERROR(VIC,4UL)
/** Error value returned for NULL ISR handler for an interrupt source */
#define E_VIC_NULL_IRQ_HANDLER             MODULE_ERROR(VIC,5UL)
/** @{ */

#endif
