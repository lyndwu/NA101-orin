/*
 * SPDX-FileCopyrightText: Copyright (c) 2015-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

/* Compiler headers */
#include <stdbool.h>               // for bool
#include <stdint.h>                // for uint32_t

/* Early FSP headers */
#include <misc/ct-assert.h>        // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <irq/safe-irqs.h>         // for irq_callback_fn, enter_critical
#include <misc/attributes.h>       // for UNUSED
#include <misc/macros.h>           // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD
#include <error/common-errors.h>   // for E_SUCCESS, error_t

/* Module-specific FSP headers */
#include <cpu/barriers.h>          // for barrier_compiler
#include <cpu/armv7-mpu.h>         // for FSP__CPU__ARMV7_MPU_H, R5_P...
#include <cpu/armv7-regs.h>        // for rd_cpsr, FSP__CPU__ARMV7_RE...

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
CT_ASSERT(FSP__IRQ__SAFE_IRQS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__ATTRIBUTES_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__ERROR__COMMON_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__CPU__BARRIERS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__CPU__ARMV7_MPU_H, "Header file missing or invalid.")
CT_ASSERT(FSP__CPU__ARMV7_REGS_H, "Header file missing or invalid.")
#endif

/**
 * @addtogroup ARM_REGISTER_READ
 * @{
 */
/**
 * @brief Read ARM operation mode
 *
 * This function reads the ARM CPSR register and returns the value set
 * in the mode field.
 *
 * @retval value[4:0] Current processor mode.
 */
static inline uint32_t arm_get_mode(void)
{
    uint32_t cpsr;

    cpsr = rd_cpsr();
    return cpsr & R5_PSR_MODE_MASK;
}
/** @} */

bool in_interrupt(void)
{
    uint32_t mode = arm_get_mode();
    return (R5_PSR_MODE_FIQ == mode) || (R5_PSR_MODE_IRQ == mode);
}

/* Weak dummy implementation for users with their own IRQ handling. */
__attribute__((weak)) error_t irq_safe_set_handler(uint32_t irq, irq_callback_fn routine, void *data)
{
    UNUSED((irq));
    UNUSED((&routine));
    UNUSED((data));

    return E_SUCCESS;
}

/* Weak dummy implementation for users with their own IRQ handling. */
__attribute__((weak))
void irq_handler(uint32_t irq)
{
    (void) irq;
}

/* Weak dummy implementation for users with their own implementation. */
__attribute__((weak))
void exit_critical(void)
{
    barrier_compiler();
}

/* Weak dummy implementation for users with their own implementation. */
__attribute__((weak))
void enter_critical(void)
{
    barrier_compiler();
}
