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

#ifndef WATCHDOG__WATCHDOG_TYPES_H
#define WATCHDOG__WATCHDOG_TYPES_H
#define FSP__WATCHDOG__WATCHDOG_TYPES_H                 1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */
#include <misc/ct-assert.h>            // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>               // for START_RFD_BLOCK, END_RFD_BLOCK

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
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
#endif /* DOXYGEN_SHOULD_SKIP_THIS */

/**
 * @file watchdog-types.h
 * @brief Configuration of watchdog framework
 */

/**
 * @brief Watchdog task ID
 *
 * An ID used by the watchdog framework to represent a task that is being
 * monitored.
 */
typedef uint32_t        WatchdogTaskID;

/**
 * @brief Task's count of items
 *
 * Used to represent the number of WatchdogAddItem() calls without subsequent
 * WatchdogStartItem() calls.  That is, the number of items that are queued
 * waiting for the task to process.
 */
typedef uint32_t         WatchdogCount;

/**
 * @brief Task status
 *
 * Represents the state of a task that is monitored by the watchdog framework.
 */
typedef uint32_t         WatchdogStatus;

#ifndef DOXYGEN_SHOULD_SKIP_THIS
#endif /* DOXYGEN_SHOULD_SKIP_THIS */
#endif
