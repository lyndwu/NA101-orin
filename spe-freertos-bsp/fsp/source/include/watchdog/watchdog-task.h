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

#ifndef WATCHDOG__WATCHDOG_TASK_H
#define WATCHDOG__WATCHDOG_TASK_H
#define FSP__WATCHDOG__WATCHDOG_TASK_H                  1

/**
 * @file watchdog-task.h
 * @brief Definitions for use of watchdog task
 */

/* Compiler headers */
#include <stdint.h>                   // for uint64_t, uint32_t
#include <stdbool.h>                  // for bool

/* Early FSP headers */
#include <misc/ct-assert.h>           // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <osa/rtos-task.h>            // for rtosTaskHandle
#include <misc/macros.h>              // for START_RFD_BLOCK, END_RFD_BLOCK, ...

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
CT_ASSERT(FSP__OSA__RTOS_TASK_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
#endif /* DOXYGEN_SHOULD_SKIP_THIS */

/*
 * Watchdog Task's stack depth.
 *
 * In general this shouldn't need adjusting, but care must be taken
 * in the case of the callbacks
 */
#define WATCHDOG_STACK_DEPTH    512

/**
 * @brief Watchdog Task Initialization Parameters
 *
 * Structure passed to the WatchdogTaskInit() function, this is used to
 * initialize various aspects of the watchdog task.  This allows an
 * application firmware to specify various attributes of the watchdog
 * task without having to expose various internal aspects of the watchdog
 * task itself.
 *
 * ``hw_period``: milliseconds for WDT timeout
 *
 * ``wdt_enabled``: enable WDT timer
 *
 * ``watchdog_mpu``: use per task MPU region
 *
 * ``pad``: pad to align next field
 *
 * ``pet_period``: milliseconds between pet attempts
 *
 * ``task_priority``: priority of the watchdog task
 *
 * ``stack_priority``: MPU priority for watchdog's stack
 *
 * ``min_timeout``: minimum value for a task timeout
 *
 * ``max_timeout``: maximum value for a task timeout
 *
 * ``default_timeout``: default value for a task timeout
 *
 */
typedef struct {
    uint8_t             hw_period;
    bool                wdt_enabled;
    bool                watchdog_mpu;
    uint8_t             pad;
    rtosTick            pet_period;
    rtosPriority        task_priority;
    uint32_t            stack_priority;
    uint64_t            min_timeout;
    uint64_t            max_timeout;
    uint64_t            default_timeout;
} WatchdogInitParameters;

/**
 * @brief Task Parameters for Watchdog Task
 *
 * The task parameters that are to be used when the application firmware
 * creates the watchdog task.  The values in this structure should not be
 * modified by the application firmware.
 */
extern rtosTaskParameters       WatchdogTaskParams;

/**
 * @brief Initialize the watchdog task
 *
 * This function must be called prior to creating the watchdog task
 * as it sets up various aspects of the task.  This function does not
 * create the watchdog task.  It is the responsibility of the application
 * firmware to create the watchdog task after this function has been called.
 *
 * @pre None
 *
 * @param[in] parameters  pointer to a WatchdogInitParameters structure that
 *                        contains various initialization parameters specified
 *                        by the application.  This is distinct from the
 *                        rtosTaskParameters structure which is used by the
 *                        RTOS to create and start the task
 *
 * @return Error Code
 *
 * @retval E_SUCCESS     initialization was performed successfully
 * @retval E_RTOS_EVENT_GROUP_ALREADY_IN_USE Input event group already in use.
 * @retval E_RTOS_NULL_PARAMETER_SUPPLIED    Null Input parameter
 * @retval E_RTOS_EVENT_GROUP_ALREADY_IN_USE Event handle supplied is valid and
 *                                           must be deleted before creating a
 *                                           new group
 * @retval E_WDT_ERR_IRQ_CONFIG         The watchdog's IRQ or FIQ was
 *                                      enabled but no corresponding
 *                                      callback function was specified
 * @retval E_WDT_ERR_TMRSRC_INVALID     value specified for tmrsrc was invalid
 * @retval E_WDT_ERR_THRESHOLD_INVALID  value specified for threshold was
 *                                      invalid
 * @retval rtosFAIL      initialization could not be performed
 */
rtosError WatchdogTaskInit(const void * const parameters);

#endif
