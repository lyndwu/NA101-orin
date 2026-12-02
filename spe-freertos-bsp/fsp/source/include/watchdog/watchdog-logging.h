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

#ifndef WATCHDOG__WATCHDOG_LOGGING_H
#define WATCHDOG__WATCHDOG_LOGGING_H
#define FSP__WATCHDOG__WATCHDOG_LOGGING_H               1

/* Compiler headers */

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <logger/logger.h>
#include <misc/macros.h>                // for START_RFD_BLOCK, END_RFD_BLOCK, ...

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
CT_ASSERT(FSP__LOGGER__LOGGER_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")

/**
 * @file watchdog-logging.h
 * @brief Definitions for logging in watchdog code
 */

#define WATCHDOG_LOG_INIT               LOG_ID(WATCHDOG, 0x00U, 0U)
#define WATCHDOG_LOG_LVL1_TIMEOUT       LOG_ID(WATCHDOG, 0x01U, 0U)
#define WATCHDOG_LOG_LVL2_TIMEOUT       LOG_ID(WATCHDOG, 0x02U, 0U)
#define WATCHDOG_LOG_WAKEUP             LOG_ID(WATCHDOG, 0x03U, 0U)
#define WATCHDOG_LOG_SLEEP              LOG_ID(WATCHDOG, 0x04U, 0U)
#define WATCHDOG_LOG_TIMEOUT            LOG_ID(WATCHDOG, 0x05U, 0U)
#define WATCHDOG_LOG_APPLICATION        LOG_ID(WATCHDOG, 0x06U, 0U)

#endif
