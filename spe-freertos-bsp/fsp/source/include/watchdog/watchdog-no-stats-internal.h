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

#ifndef WATCHDOG__WATCHDOG_NO_STATS_INTERNAL_H
#define WATCHDOG__WATCHDOG_NO_STATS_INTERNAL_H
#define FSP__WATCHDOG__WATCHDOG_NO_STATS_INTERNAL_H     1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>                   // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <watchdog/watchdog-internal.h>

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

/**
 * @file watchdog-no-stats-internal.h
 * @brief Definitions for when Watchdog Statistics are not enabled
 *
 * This file provides the definitions so that the watchdog code
 * builds and functions without the overhead of the statistics code.
 *
 * This file should not be included directly.  It should only be
 * included by <watchdog/watchdog-statistics-internal.h>.
 */

static inline void
WatchdogStatsInit(const WatchdogTaskState *state)
{
    UNUSED(state);
}

static inline void
WatchdogStatsAddItem(const WatchdogTaskState *state)
{
    UNUSED(state);
}

static inline void
WatchdogStatsStartItem(const WatchdogTaskState *state)
{
    UNUSED(state);
}

static inline void
WatchdogStatsCompleteItem(const WatchdogTaskState *state,
                          uint64_t completeTime)
{
    UNUSED(state);
    UNUSED(completeTime);
}

#endif
