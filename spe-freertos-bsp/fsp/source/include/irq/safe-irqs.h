/*
 * SPDX-FileCopyrightText: Copyright (c) 2020-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef IRQ__SAFE_IRQS_H
#define IRQ__SAFE_IRQS_H
#define FSP__IRQ__SAFE_IRQS_H                                1

/* Compiler headers */
#include <stdbool.h>
#include <stdint.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <error/common-errors.h>  // for error_t
#include <misc/macros.h>          // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <vic/tegra-vic.h>        // for irq_context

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
#ifndef DOXYGEN_SHOULD_SKIP_THIS
CT_ASSERT(FSP__ERROR__COMMON_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__VIC__TEGRA_VIC_H, "Header file missing or invalid.")
#endif

/** Pointer to irq callback function **/
typedef void (*irq_callback_fn)(void *context);

/**
 * @brief Enable an interrupt
 *
 * This function enables a device interrupt using IRQ vector number.
 * The IRQ vector number maps to the tegra interrupt number already known
 * to the client.
 *
 * @pre
 * - Basic initialization of vectored interrupt controller has been done with ISRs
 * mapped to the respective valid interrupt sources.
 * - Must be called from a non-interrupt context
 *
 * @param[in] vector IRQ number for the device interrupt
 *                   [0 - MAX_VIC_INTERRUPT_VECTOR]
 *
 * @retval E_SUCCESS             For success.
 * @retval E_VIC_INVALID_VECTOR  Invalid input vector ID
 */
error_t irq_safe_enable(const uint32_t vector);

/**
 * @brief Disable an interrupt
 *
 * This function disables a device interrupt using IRQ vector number.
 * The IRQ vector number maps to tegra interrupt number already known
 * to the client. This function can be called from both interrupt and
 * non-interrupt context
 *
 * @pre
 * - Basic initialization of vectored interrupt controller has been done with ISRs
 * mapped to the respective valid interrupt sources.
 *
 * @param[in] vector IRQ number for the device interrupt
 *                   [0 - MAX_VIC_INTERRUPT_VECTOR]
 *
 * @retval E_SUCCESS             For success.
 * @retval E_VIC_INVALID_VECTOR  Invalid input vector ID
 */
error_t irq_safe_disable(const uint32_t vector);

/**
 * @brief Disable all interrupts in a VIC
 *
 * This function disables all the interrupts in a VIC
 *
 * @param[in] vic VIC instance number [0 - MAX_VIC_INSTANCE_ID]
 *
 * @retval E_SUCCESS                      For success.
 * @retval E_VIC_INVALID_VIC_INSTANCE     Invalid VIC instance ID
 */
error_t irq_safe_disable_all(const uint32_t vic);

/**
 * @brief Set IRQ handler for a device interrupt
 *
 * This function registers an ISR for a device's IRQ number.
 * This function shall be defined in the stakeholder/client firmware.
 *
 * @param[in] irq     SW IRQ number for the device's interrupt
 * @param[in] routine Function pointer to the ISR
 * @param[in] data    Pointer to the input arguments required by the ISR
 *
 * @pre
 * - Interrupts are set using dynamic configuration
 * - Must be called from a non-interrupt context
 *
 * @retval E_SUCCESS                      For success.
 * @retval E_VIC_INVALID_INPUT_PARAMETER  Invalid software IRQ number
 * @retval E_VIC_NULL_INPUT_PARAMETER     NULL pointer to the ISR
 */
error_t irq_safe_set_handler(uint32_t irq,
                             irq_callback_fn routine,
                             void *data);

/**
 * @brief Interrupt handler call for the device interrupt
 *
 * This function calls the registered interrupt handler for
 * the device interrupt using software IRQ number. This
 * function shall be defined in the stakeholder/client firmware.
 *
 * @param[in] irq Software IRQ number.
 *
 * @pre
 * - Interrupts are set using dynamic configuration
 *
 */
void irq_handler(uint32_t irq);

/**
 * @brief Get CPU interrupt status
 *
 * This function reads the mode mask of the CPSR register to check
 * if the CPU is operating in IRQ or FIQ mode.
 * This function can be called from both interrupt and non-interrupt context
 *
 * @retval true  CPU is operating in IRQ mode or FIQ mode.
 * @retval false For all other CPU modes.
 *
 */
bool in_interrupt(void);

/**
 * @brief Get CPU critical interrupt status
 *
 * This function reads the IRQ disable bit in the CPSR register to check if the
 * interrupts are masked and CPU is operating on critical section of the code.
 * This function can be called from both interrupt and non-interrupt context
 *
 * @retval true  CPU operates on critical code section
 * @retval false For all other modes
 *
 */
bool in_critical(void);

/**
 * @brief enter critical section
 *
 * This function enters CPU in critical section by disabling the interrupts.
 * The function shall be defined in the stakeholder/client firmware.
 *
 * @pre
 * - Must be called from a non-interrupt context
 *
 * @return None
 */
void enter_critical(void);

/**
 * @brief exit critical section
 *
 * This function exits CPU from critical section by re-enabling the interrupts.
 * The function shall be defined in the stakeholder/client firmware.
 *
 * @pre
 * - Must be called from a non-interrupt context
 *
 * @return None
 */
void exit_critical(void);

/**
 * @brief Save interrupt context
 *
 * This function saves the VIC interrupt context comprising of 32-bit
 * interrupt enable mask, 32-bit interrupt priority mask and interrupt handlers.
 *
 * @param[in] vic VIC instance number [0 - MAX_VIC_INSTANCE_ID]
 * @param[out] ctx Pointer to the irq_context structure pre-declared by the user
 *                for saving the interrupt context of input VIC instance
 *
 * @pre
 * - Must be called from a non-interrupt context
 *
 * @retval E_SUCCESS                      For success.
 * @retval E_VIC_INVALID_VIC_INSTANCE     Invalid VIC instance ID
 * @retval E_VIC_NULL_INPUT_PARAMETER     NULL irq_context pointer
 */
error_t irq_state_safe_save(const uint32_t vic,
                            irq_context *ctx);

/**
 * @brief Restore interrupt context
 *
 * This function restores the VIC interrupt context comprising of 32-bit
 * interrupt enable mask, 32-bit interrupt priority mask and interrupt handlers.
 *
 * @param[in] vic VIC instance number [0 - MAX_VIC_INSTANCE_ID]
 * @param[in] ctx Pointer to the irq_context structure with interrupt context
 *                data for the input VIC instance saved by call to
 *                save_irq_state().
 *                Data stored in the input irq_context structure is written
 *                back to the VIC registers restoring the context.
 *
 * @pre
 * - Must be called from a non-interrupt context
 *
 * @retval E_SUCCESS                      For success.
 * @retval E_VIC_INVALID_VIC_INSTANCE     Invalid VIC instance ID
 * @retval E_VIC_NULL_INPUT_PARAMETER     NULL irq_context pointer
 */
error_t irq_state_safe_restore(const uint32_t vic,
                               const irq_context *const ctx);

#endif
