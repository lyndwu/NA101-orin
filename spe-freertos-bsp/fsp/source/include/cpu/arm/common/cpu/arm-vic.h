/*
 * SPDX-FileCopyrightText: Copyright (c) 2014-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef CPU__ARM_VIC_H
#define CPU__ARM_VIC_H
#define FSP__CPU__ARM_VIC_H                     1

#ifndef __ASSEMBLER__
/* Compiler headers */
#include <stdint.h>
#endif

/* Early FSP headers */
#include <misc/ct-assert.h>
#include <soc-common/hw-const.h>                        /* Must appear before any hwinc files */

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>          // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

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
#ifndef DOXYGEN_SHOULD_SKIP_THIS
CT_ASSERT(FSP__SOC_COMMON__HW_CONST_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
#endif

/** Maximum number of VIC instances per ARM processor */
#define MAX_ARM_VICS        MK_U32_CONST(2)
/** Maximum number of interrupts supported per VIC instance */
#define ARM_VIC_IRQ_COUNT   MK_U32_CONST(32)
/** Maximum number of VIC interrupts supported by the R5 processor */
#define MAX_ARM_VIC_IRQS    (MAX_ARM_VICS * ARM_VIC_IRQ_COUNT)

#ifndef __ASSEMBLER__
/**
 * @struct arm_vic_context
 * @brief  Structure to save the ARM VIC context
 * @{
 */
struct arm_vic_context {
    /** Array to store handlers for the VIC interrupts */
    uint32_t vect_addr[ARM_VIC_IRQ_COUNT];
    /** Interrupt enable status of the VIC instance */
    uint32_t intenable;
    /** Interrupt select status for the VIC instance */
    uint32_t intselect;
};
/** @} */

typedef void (*arm_vic_handler)(void);

/**
 * @brief Enable the ARM VIC interrupt
 *
 * @param[in] vic_base VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 * @param[in] irq      IRQ offset per VIC instance [0 - (ARM_VIC_IRQ_COUNT - 1)]
 */
void arm_vic_enable(uint32_t vic_base, uint32_t irq);

/**
 * @brief Disable the ARM VIC interrupt
 *
 * @param[in] vic_base VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 * @param[in] irq      IRQ offset per VIC instance [0 - (ARM_VIC_IRQ_COUNT - 1)]
 */
void arm_vic_disable(uint32_t vic_base, uint32_t irq);

/**
 * @brief Disable all the VIC interrupts
 *
 * Disables all interrupts for the input VIC instance
 *
 * @param[in] vic_base VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 */
void arm_vic_disable_all(uint32_t vic_base);

/*
 * @brief Trigger VIC interrupt from SW
 *
 * Generates interrupt on the input VIC IRQ line without the knowledge of HW
 *
 * @param[in] vic_base VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 * @param[in] irq      IRQ offset per VIC instance [0 - (ARM_VIC_IRQ_COUNT - 1)]
 */
void arm_vic_gen_software_int(uint32_t vic_base, uint32_t irq);


/*
 * @brief Clear VIC interrupt triggered from SW
 *
 * Clears interrupt on the input VIC IRQ line triggered from SW without the knowledge of HW
 *
 * @param[in] vic_base VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 * @param[in] irq      IRQ offset per VIC instance [0 - (ARM_VIC_IRQ_COUNT - 1)]
 */
void arm_vic_clear_software_int(uint32_t vic_base, uint32_t irq);

/**
 * @brief Register IRQ handler for the VIC interrupt.
 * Maps input service handler to the VIC interrupt derived from the VIC instance ID and IRQ offset
 *
 * @param[in] vic_base     VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 * @param[in] irq          IRQ offset per VIC instance [0 - (ARM_VIC_IRQ_COUNT - 1)]
 * @param     isr_vect_addr Handler to service the interrupt
 */
void arm_vic_set_isr_vect_addr(uint32_t vic_base, uint32_t irq, void (*isr_vect_addr)(void));

/*
 * @brief Read VIC IRQ enable status.
 * Returns bit-mask value indicating enable status of VIC IRQs.
 *
 * @param[in] vic_base VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 *
 * @retval 32-bit value indicating IRQ enable status
 */
uint32_t arm_vic_read_irq_status(uint32_t vic_base);

/*
 * @brief Read VIC FIQ enable status.
 * Returns bit-mask value indicating enable status of VIC FIQs.
 *
 * @param[in] vic_base VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 *
 * @retval 32-bit value indicating FIQ enable status
 */
uint32_t arm_vic_read_fiq_status(uint32_t vic_base);

/*
 * @brief Read raw IRQ enable status.
 * Returns bit-mask value indicating raw enable status of VIC IRQs.
 *
 * @param[in] vic_base VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 *
 * @retval 32-bit value indicating raw IRQ enable status
 */
uint32_t arm_vic_read_raw_int_status(uint32_t vic_base);

/**
 * @brief Write to VIC interrupt select register
 *
 * @param[in] vic_base  VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 *
 * @param[in] intselect 32-bit interrupt select mask value
 */
void arm_vic_write_intselect(uint32_t vic_base, uint32_t intselect);

/**
 * @brief Read VIC interrupt select register
 *
 * @param[in] vic_base  VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 *
 * @retval 32-bit value indicating VIC interrupt select status
 */
uint32_t arm_vic_read_intselect(uint32_t vic_base);

/**
 * @brief Write to VIC interrupt enable register
 *
 * @param[in] vic_base  VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 *
 * @param[in] intenable 32-bit interrupt enable mask value
 */
void arm_vic_write_intenable(uint32_t vic_base, uint32_t intenable);

/**
 * @brief Read VIC interrupt select register
 *
 * @param[in] vic_base  VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 *
 * @retval 32-bit value indicating VIC interrupt enable status
 */
uint32_t arm_vic_read_intenable(uint32_t vic_base);

/**
 * @brief Save VIC context
 * Calling this function saves the VIC state in the input context structure.
 * VIC state comprises of:
 *
 * - Interrupt enable status
 *
 * - Interrupt select status
 *
 * - Map table to save registered interrupt handlers for the VIC interrupts
 *
 * @param[in] vic_base VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 * @param[in] ctx      Pointer to the context structure to save the VIC state
 */
void arm_vic_save_state(uint32_t vic_base, struct arm_vic_context *ctx);

/**
 * @brief Restore VIC context
 * Calling this function restores the VIC state from the input context structure.
 * VIC state comprises of:
 *
 * - Interrupt enable status
 *
 * -  Interrupt select status
 *
 * - Map table to save registered interrupt handlers for the VIC interrupts
 *
 * @param[in] vic_base VIC instance ID [0 - (MAX_ARM_VICS - 1U)]
 * @param[in] ctx      Pointer to the context structure for restoring the VIC
 *                     state
 */
void arm_vic_restore_state(uint32_t vic_base, const struct arm_vic_context *ctx);
#endif

#endif
