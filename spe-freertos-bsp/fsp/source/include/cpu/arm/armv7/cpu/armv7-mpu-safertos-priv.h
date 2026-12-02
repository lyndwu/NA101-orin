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

#ifndef CPU__ARMV7_MPU_SAFERTOS_PRIV_H
#define CPU__ARMV7_MPU_SAFERTOS_PRIV_H
#define FSP__CPU__ARMV7_MPU_SAFERTOS_PRIV_H      1

/* Compiler headers */
#include <stddef.h>                  // for NULL

/* Early FSP headers */
#include <misc/ct-assert.h>          // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>             // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <osa/rtos-task.h>           // for xTCB, portTaskHandleType
#include <cpu/armv7-mpu-safertos.h>  // for mpuParameters_t, FSP__CPU__ARMV7...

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
CT_ASSERT(FSP__CPU__ARMV7_MPU_SAFERTOS_H, "Header file missing or invalid.")
#endif /* DOXYGEN_SHOULD_SKIP_THIS */

/**
 * @file armv7-mpu-safertos-priv.h
 * @brief Internal functions for managing the MPU under SafeRTOS
 *
 * This file provides the interfaces for the SafeRTOS MPU functions for
 * ARMv7 CPUs (notably the Cortex R5) that are used internally by the
 * MPU driver code and should not be used by application code.
 */

/**
 * @brief Restore a task's MPU regions
 *
 * This function restores the specified task's regions in that it
 * programs the MPU as indicated by the array of region structures
 * supplied.
 *
 * For performance reasons, this function is implemented in assembler
 * and as a consequence any error checking should be performed prior
 * to calling this function as it is not expected to do any validation
 * checking.  That is, it will take the information contained in the
 * supplied regions array and just write the appropriate values into
 * the MPU.
 *
 * @pre MPU must be enabled via r5mpu_init().
 * @pre The task's region array must be properly initialized by
 *      calling r5mpu_task_region_init().
 *
 * @param[in]  task_regions  A pointer to an array of mpuParameter
 *                           structures that contains exactly
 *                           MPU_NTASK_REGIONS.
 * @return None
 */
void armv7_task_mpu_restore(mpuParameters_t *task_regions);

/**
 * @brief Disable the per-task MPU regions
 *
 * This function disables the per-task MPU regions. The regions
 * to be disabled are passed in as an argument.
 *
 * @pre MPU must be enabled via r5mpu_init().
 *
 * @param[in]  task_regions  A point to an array of mpuParameter
 *                           structures that contains exactly
 *                           MPU_NTASK_REGIONS.
 *
 * @return None
 */
void armv7_task_mpu_disable(mpuParameters_t *task_regions);

#if !defined(safertosapiSVC_API_PORT_MAJOR_VERSION)
/**
 * @brief Application specific task switch handling
 *
 * This function is called by the context switch code in SafeRTOS.
 * It will perform the necessary low level operations necessary to
 * tear down the MPU mappings from the current task and set them up
 * for the next task.
 *
 * @pre MPU must be enabled via r5mpu_init().
 * @pre The task's region arrays must be properly initialized by
 *      calling r5mpu_task_region_init().
 *
 * @param[in] pxTCBOfTaskSwitchedOut  A valid task handle to the current task
 *                                    or NULL.
 * @param[in] pxTCBOfTaskSwitchedIn  A valid task handle to the next task
 *                                   or NULL.
 *
 * @return None
 */
void vApplicationTaskSwitch(const xTCB *pxTCBOfTaskSwitchedOut,
                            const xTCB *pxTCBOfTaskSwitchedIn);
#endif

/**
 * @brief Return a pointer to a task's TCB
 *
 * This function will, given a task handle, return a pointer to that
 * task's TCB structure.
 *
 * @pre Task represended by xCurrentTaskHandle must have been created.
 *
 * @param[in] xCurrentTaskHandle Task handle of the task whose TCB
 *                               pointer is to be returned.  The task
 *                               handle is assumed to be valid as this
 *                               function is called where the task handle
 *                               is supplied from SafeRTOS.
 *
 * @return pointer to an xTCB structure for the given task.
 */
static inline xTCB *
vPortTaskHandleToTCB(const portTaskHandleType xCurrentTaskHandle)
{
    xTCB        *pxTCB;

    pxTCB = (xTCB *)xCurrentTaskHandle;

    return pxTCB;
}

/**
 * @brief Return a pointer to a task's MPU regions
 *
 * This function will, given a task handle, return a pointer to that
 * task's MPU parameter array.
 *
 * @pre Task represented by xCurrentTaskHandle must have been created.
 *
 * @param[in] xCurrentTaskHandle Task handle of the task whose MPU
 *                               parameters are to be returned.  The
 *                               task handle is assumed to be valid
 *                               as this function is called where the
 *                               task handle is supplied from SafeRTOS.
 *
 * @return pointer to the task's array of mpuParameter_t structures.  NULL
 *         if the task has no per-task MPU regions.
 */
static inline mpuParameters_t * vPortTaskHandleToMPUPointer(const portTaskHandleType xCurrentTaskHandle)
{
    const xTCB          *pxTCB;

    pxTCB = (const xTCB *)xCurrentTaskHandle;

    return (NULL == pxTCB) ? NULL : pxTCB->pxMPUParameters;
}

/**
 * @brief Return the task's System Mode Setting
 *
 * This function will, given a task handle, return the value of the
 * the task's system mode setting.
 *
 * @pre None
 *
 * @param[in] xCurrentTaskHandle Task handle of the task for which its
 *                               system mode setting value is to be
 *                               returned.  The task handle is assumed
 *                               to be valid as this function is called
 *                               from where the task handle has been
 *                               supplied from SafeRTOS.
 *
 * @retval R5_PSR_MODE_SYSTEM    when the task is privileged
 * @retval R5_PSR_MODE_USER      when the task is unprivileged
 */
static inline portUInt32Type uxPortTaskSystemModeSetting(const portTaskHandleType xCurrentTaskHandle)
{
    const xTCB          *pxTCB;

    pxTCB = (const xTCB *)xCurrentTaskHandle;

    return pxTCB->ulSystemModeSetting;
}

#endif
