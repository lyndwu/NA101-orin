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
#include <irq/safe-irqs.h>         // for in_critical
#include <misc/macros.h>           // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <cpu/armv7-mpu.h>         // for FSP__CPU__ARMV7_MPU_H, R5_C...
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
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__CPU__ARMV7_MPU_H, "Header file missing or invalid.")
CT_ASSERT(FSP__CPU__ARMV7_REGS_H, "Header file missing or invalid.")
#endif
/**
 * @defgroup ARM_REGISTER_READ Read ARM CPSR fields
 * @{
 */
/**
 * @brief Read interrupt mask bit from ARM CPSR register
 *
 * This function reads the ARM CPSR register and returns the value set
 * in the interrupt mask field.
 *
 * @retval 0 If interrupts are enabled
 * @retval 1 If interrupts are masked
 */
static inline uint32_t arm_get_i_bit(void)
{
	uint32_t cpsr;

	cpsr = rd_cpsr();

	return (uint32_t)(cpsr & R5_CPSR_IRQ_MASK) >> R5_CPSR_IRQ_SHIFT;
}
/** @} */

bool in_critical(void)
{
	return (0U != arm_get_i_bit());
}
