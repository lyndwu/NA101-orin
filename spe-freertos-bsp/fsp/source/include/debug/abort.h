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

#ifndef DEBUG__ABORT_H
#define DEBUG__ABORT_H
#define FSP__DEBUG__ABORT_H                             1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <osa/rtos-task.h>              // for rtosTaskHandle
#include <misc/attributes.h>            // for NO_RETURN
#include <misc/macros.h>                // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD
#include <error/common-errors.h>        // for error_t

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
CT_ASSERT(FSP__OSA__RTOS_TASK_H, "Header file missing or invalid.")
CT_ASSERT(FSP__ERROR__COMMON_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__ATTRIBUTES_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")

NO_RETURN void tegra_abort(const uint32_t reason,
                 const uint32_t arg);

NO_RETURN void
abort_full(const uint32_t reason,
           error_t xErrorCode,
           rtosTaskHandle xHandleOfTaskWithError,
           const char *pcErrorString);


#if defined(DEBUG_ABORTS) && (DEBUG_ABORTS==1)
#define ABORT(_reason_, _arg_)          tegra_abort(_reason_, _arg_)
#else
#define ABORT(_reason_, _arg_)
#endif

/*
 * Hook function that will be called when an abort occurs
 */
void abort_hook(const uint32_t reason,
                error_t xErrorCode,
                rtosTaskHandle xHandleOfTaskWithError,
                const char *pcErrorString);

/*
 * Hook function supplied to SafeRTOS when it has a fatal error
 */
NO_RETURN void error_hook(rtosTaskHandle xHandleOfTaskWithError,
                const char *pcErrorString,
                error_t xErrorCode);

#endif
