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

#ifndef WATCHDOG__WATCHDOG_ERRORS_H
#define WATCHDOG__WATCHDOG_ERRORS_H
#define FSP__WATCHDOG__WATCHDOG_ERRORS_H                1

/* Compiler headers */

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <base/module-id.h>     // IWYU pragma: export
                                // IWYU pragma: no_include "base/module-id.h"
#include <misc/macros.h>        // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */

#ifndef DOXYGEN_SHOULD_SKIP_THIS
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
#endif /* DOXYGEN_SHOULD_SKIP_THIS */

/**
 * @file watchdog-errors.h
 * @brief Error codes that are specific to the watchdog framework
 */

/**
 * @brief No more processing of out of bounds tasks.
 *
 * Indicates that the framework should not report any additional tasks
 * that are "out of bounds" during the current invocation of
 * WatchdogCheckStatus().
 */
#define E_WDT_ERR_DONE                  MODULE_ERROR(WDT, 0UL)

/**
 * @brief Too many tasks being monitored.
 *
 * Indicates that more tasks are trying to be monitored than the
 * watchdog framework has been configured for.
 */
#define E_WDT_ERR_TOO_MANY_TASKS        MODULE_ERROR(WDT, 1UL)

/**
 * @brief Task is already being monitored
 *
 * Indicates that the task to be monitored has already been registered to
 * be monitored by the watchdog framework.
 */
#define E_WDT_ERR_DUPLICATE_TASK        MODULE_ERROR(WDT, 2UL)

/**
 * @brief NULL pointer has been passed
 *
 * Indicates that a pointer passed as an argument is NULL.
 */
#define E_WDT_ERR_NULL_PTR              MODULE_ERROR(WDT, 3UL)

/**
 * @brief Watchdog framework has not been initialized
 *
 * Indicates that one of the watchdog framework APIs has been called
 * prior to WatchdogInit() being called.
 */
#define E_WDT_ERR_WATCHDOG_NOT_INIT     MODULE_ERROR(WDT, 4UL)

/**
 * @brief ID is not a valid task ID
 *
 * Indicates that the task ID supplied to one of the watchdog framework APIs does
 * not represent a task that has been registered with the watchdog
 * framework.
 */
#define E_WDT_ERR_NO_TASK               MODULE_ERROR(WDT, 5UL)

/**
 * @brief Task's execution time is out of bounds
 *
 * Indicates that the task's execution time exceeded its specified timeout.
 */
#define E_WDT_ERR_TASK_OUT_OF_BOUNDS    MODULE_ERROR(WDT, 6UL)

/**
 * @brief Task has no work to perform
 *
 * Indicates that a task tried to start work when no work had been queued for
 * the task.
 */
#define E_WDT_ERR_NO_WORK               MODULE_ERROR(WDT, 7UL)

/**
 * @brief Sequence error in API calls
 *
 * Indicates that there was a sequence error in the order of calls to
 * WatchdogStartItem() and WatchdogCompleteItem().
 */
#define E_WDT_ERR_SEQUENCE              MODULE_ERROR(WDT, 8UL)

/**
 * @brief Watchdog hardware should not be pet.
 *
 * Indication from a callback function that the watchdog hardware should not
 * be "pet" at this time.
 */
#define E_WDT_ERR_NO_PET                MODULE_ERROR(WDT, 9UL)

/**
 * @brief Supplied timeout is invalid.
 */
#define E_WDT_ERR_INVALID_TIMEOUT       MODULE_ERROR(WDT, 10UL)

/**
 * @brief Watchdog callback configuration
 *
 * Watchdog interrupt was enabled but no callback function supplied.
 */
#define E_WDT_ERR_IRQ_CONFIG            MODULE_ERROR(WDT, 11UL)

/**
 * @brief Watchdog Timer Source Invalid
 *
 * Value specified for the watchdog timer source was not a valid
 * value (e.g. it had non-zero bits in fields that should be 0).
 */
#define E_WDT_ERR_TMRSRC_INVALID        MODULE_ERROR(WDT, 12UL)

/**
 * @brief Watchdog Timer Threshold Invalid
 *
 * Value specified for the watchdog timer threshold was not a valid
 * value (e.g. it had non-zero bits in fields that should be 0).
 */
#define E_WDT_ERR_THRESHOLD_INVALID     MODULE_ERROR(WDT, 13UL)

/**
 * @brief Watchdog Statistics Not Available
 *
 * A request was made to get the watchdog statistics for a task and
 * watchdog statistics has not been configured in the build.
 */
#define E_WDT_ERR_NO_STATS              MODULE_ERROR(WDT, 14U)

#ifndef DOXYGEN_SHOULD_SKIP_THIS
#endif /* DOXYGEN_SHOULD_SKIP_THIS */

#endif
