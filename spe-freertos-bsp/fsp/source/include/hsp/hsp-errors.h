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

#ifndef HSP__HSP_ERRORS_H
#define HSP__HSP_ERRORS_H
#define FSP__HSP__HSP_ERRORS_H                          1

/* Compiler headers */

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <base/module-id.h>	// IWYU pragma: export
                                // IWYU pragma: no_include "base/module-id.h"
#include <misc/macros.h>        // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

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
 * @file hsp-errors.h
 * @brief Error codes that are specific to the hsp
 */

#define E_HSP_ERR_EMPTY_MBOX        MODULE_ERROR(HSP, 0UL)
#define E_HSP_ERR_NULL_PTR          MODULE_ERROR(HSP, 1UL)
#define E_HSP_ERR_NO_DB             MODULE_ERROR(HSP, 2UL)
#define E_HSP_ERR_NO_MBOX           MODULE_ERROR(HSP, 3UL)
#define E_HSP_ERR_NO_SHRD_SMPHR     MODULE_ERROR(HSP, 4UL)
#define E_HSP_ERR_NO_INTR           MODULE_ERROR(HSP, 5UL)
#define E_HSP_ERR_INVALID_CALLBACK  MODULE_ERROR(HSP, 6UL)
#define E_HSP_ERR_INVALID_DATA      MODULE_ERROR(HSP, 7UL)

#endif  /* HSP__HSP_ERRORS_H */
