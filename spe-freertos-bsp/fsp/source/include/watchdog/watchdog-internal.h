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

#ifndef WATCHDOG__WATCHDOG_INTERNAL_H
#define WATCHDOG__WATCHDOG_INTERNAL_H
#define FSP__WATCHDOG__WATCHDOG_INTERNAL_H      1

/* Compiler headers */
#include <stdint.h>                        // for uint64_t, uint32_t

/* Early FSP headers */
#include <misc/ct-assert.h>                // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <osa/osa-task.h>                  // for rtosTaskHandle
#include <error/common-errors.h>           // for error_t
#include <misc/macros.h>                   // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD
#include <tke/tke-tegra.h>                 // for tegra_tke_get_tsc64

/* Module-specific FSP headers */
#include <watchdog-config.h>               // Immune from CT_ASSERT protection
                                           // for WATCHDOG_MAX_TASKS
#include <watchdog/watchdog-statistics.h>  // for WatchdogTaskStatistics
#include <watchdog/watchdog-types.h>       // for WatchdogCount, WatchdogStatus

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
CT_ASSERT(FSP__OSA__OSA_TASK_H, "Header file missing or invalid.")
CT_ASSERT(FSP__ERROR__COMMON_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__TKE__TKE_TEGRA_H, "Header file missing or invalid.")
CT_ASSERT(FSP__WATCHDOG__WATCHDOG_STATISTICS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__WATCHDOG__WATCHDOG_TYPES_H, "Header file missing or invalid.")
#endif /* DOXYGEN_SHOULD_SKIP_THIS */

/**
 * @file watchdog-internal.h
 * @brief Internal definitions for watchdog framework
 */

/**
 * @brief Watchdog Monitored Task State
 *
 * States that a task could be in that is monitored by the watchdog
 * framework.
 */
#define WATCHDOG_NOT_MONITORED  0U      ///! Task is not monitored
#define WATCHDOG_ITEM_STARTED   1U      ///! Task started processing an item
#define WATCHDOG_ITEM_COMPLETED 2U      ///! Task completed processing an item
#define WATCHDOG_ITEM_TIMEOUT   3U      ///! Task did not complete processing
                                        ///!  within its timeout period
#define WATCHDOG_TASK_WAITING   4U      ///! Task is waiting for work
#define WATCHDOG_TASK_WARNING   5U

#ifndef DOXYGEN_SHOULD_SKIP_THIS
#endif /* DOXYGEN_SHOULD_SKIP_THIS */


/**
 * @brief Watchdog Tracking Structure
 *
 * This structure is used to track the state and operation of the various
 * tasks that have been registered to be monitored by the Watchdog framework.
 *
 * ``lastStartTime``: Last time WatchdogStartItem() was called for the task.
 *
 * ``taskTimeout``: Timeout for the task. Represents the maximum amount of time
 *                  that may transpire between a call to WatchdogStartItem()
 *                  and a call to WatchdogCompleteItem().
 *
 * ``taskID``: Task handle to the task being monitored.
 *
 * ``itemsInQueue``: Difference in the number of times that WatchdogAddItem()
 *                   and WatchdogStartItem() has been called.
 *
 * ``taskStatus``: Monitored state of the task.
 *
 * ``taskStats``: Structure that is used to track statistics.
 *
 */
typedef struct {
    uint64_t            lastStartTime;
    uint64_t            taskTimeout;
    rtosTaskHandle      taskID;
    WatchdogCount       itemsInQueue;
    WatchdogStatus      taskStatus;
#if defined(WATCHDOG_STATISTICS) && (WATCHDOG_STATISTICS==1)
    WatchdogTaskStatistics taskStats;
#endif
} WatchdogTaskState;

extern WatchdogTaskState        watchdogState[WATCHDOG_MAX_TASKS];

/**
 * @brief Validate a watchdog task ID
 *
 * This function will validate a watchdog task ID to ensure that it
 * is valid.
 *
 * @param [in] ID       ID to validate
 *
 * @return Error Code
 *
 * @retval E_SUCCESS    ID is a valid task ID
 * @retval E_WDT_ERR_NO_TASK            indicates that the task ID was not valid
 * @retval E_WDT_ERR_WATCHDOG_NOT_INIT  indicates that the watchdog framework
 *                                      has not been initialized
 */
error_t
WatchdogValidateID(const WatchdogTaskID ID);

/**
 * @brief Return current time
 *
 * Returns the current time to the caller in nano-seconds.
 * Since this is a 64-bit value the rollover will happen in
 * about 584 years.
 *
 * @pre TSC counter must be running
 *
 * @return 64-bit value that represents the current time in nano-seconds
 */
static inline uint64_t
WatchdogGetTime(void)
{
    return tegra_tke_tsc_to_ns(tegra_tke_get_tsc64());
}

#endif
