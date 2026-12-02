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

#ifndef WATCHDOG__WATCHDOG_STATS_INTERNAL_H
#define WATCHDOG__WATCHDOG_STATS_INTERNAL_H
#define FSP__WATCHDOG__WATCHDOG_STATS_INTERNAL_H        1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>                       // for START_RFD_BLOCK, END_RFD_BLOCK, ...

/* Module-specific FSP headers */
#include <watchdog/watchdog-internal.h>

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
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__WATCHDOG__WATCHDOG_INTERNAL_H, "Header file missing or invalid.")
#endif /* DOXYGEN_SHOULD_SKIP_THIS */

/**
 * @file watchdog-stats-internal.h
 * @brief Definitions for when Watchdog statistics are enabled
 *
 * This file provides the definitions for when watchdog statistics are
 * enabled so that statistics are gathered and can be retrieved.
 *
 * This file should not be included directly.  It should only be
 * included by <watchdog/watchdog-statistics-internal.h>.
 */

/**
 * @brief Initialize Watchdog Statistics for a monitored task
 *
 * This function will initialize the statistics structure for
 * a watchdog monitored task.
 *
 * @param[in] state     pointer to a task's watchdog state structure.
 *
 * @return None
 */
void
WatchdogStatsInit(WatchdogTaskState *state);

/**
 * @brief Capture statistics when an item is added to a task
 *
 * This function will update a task's statistics as a result of adding
 * an item to the task's work queue.
 *
 * @param[in] state     pointer to a task's watchdog state structure.
 *
 * @return None
 */
void
WatchdogStatsAddItem(WatchdogTaskState *state);

/**
 * @brief Capature statistics when a task starts work on an item
 *
 * This function will update a task's statistics as a result of starting
 * to process an item on the task's work queue.
 *
 * @param[in] state     pointer to a task's watchdog state structure.
 *
 * @return None
 */
void
WatchdogStatsStartItem(const WatchdogTaskState *state);

/**
 * @brief Capture statistics when a task completes work on an item
 *
 * This function will update a task's statistics as a result of completing
 * processing of an item on the task's work queue.
 *
 * @param[in] state             pointer to a task's watchdog state structure.
 * @param[in] completeTime      time when the item was completed.
 *
 * @return None
 */
void
WatchdogStatsCompleteItem(WatchdogTaskState *state,
                          uint64_t completeTime);


#endif
