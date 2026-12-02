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

#ifndef WATCHDOG__WATCHDOG_STATISTICS_INTERNAL_H
#define WATCHDOG__WATCHDOG_STATISTICS_INTERNAL_H
#define FSP__WATCHDOG__WATCHDOG_STATISTICS_INTERNAL_H   1

/* Compiler headers */

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */

/**
 * @file watchdog-statistics-internal.h
 * @brief Wrapper for pulling in the statistics internals or not.
 */

#if defined(WATCHDOG_STATISTICS) && (WATCHDOG_STATISTICS==1)
#include <watchdog/watchdog-stats-internal.h>       // IWYU pragma: export
                                                    // IWYU pragma: no_include "watchdog/watchdog-stats-internal.h"
#else
#include <watchdog/watchdog-no-stats-internal.h>    // IWYU pragma: export
                                                    // IWYU pragma: no_include "watchdog/watchdog-no-stats-internal.h"
#endif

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
#if defined(WATCHDOG_STATISTICS) && (WATCHDOG_STATISTICS==1)
CT_ASSERT(FSP__WATCHDOG__WATCHDOG_STATS_INTERNAL_H, "Header file missing or invalid.")
#else
CT_ASSERT(FSP__WATCHDOG__WATCHDOG_NO_STATS_INTERNAL_H, "Header file missing or invalid.")
#endif

#endif
