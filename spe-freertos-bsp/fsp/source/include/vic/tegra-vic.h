/*
 * SPDX-FileCopyrightText: Copyright (c) 2018-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef VIC__TEGRA_VIC_H
#define VIC__TEGRA_VIC_H
#define FSP__VIC__TEGRA_VIC_H                           1

/* Compiler headers */
#ifndef __ASSEMBLER__
#include <stdint.h>                                     // for uint32_t
#endif

/* Early FSP headers */
#include <misc/ct-assert.h>                             // for CT_ASSERT
#include <soc-common/hw-const.h>                        // Must appear before any hwinc files

/* Hardware headers */

/* Late FSP headers */
#include <misc/linker-symbols.h>                        // for IMAGE_SYM_BASE, IMAGE_SYM_LIMIT
#include <misc/attributes.h>                            // for NO_RETURN
#include <misc/macros.h>                                // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD
#include <processor/irqs-hw.h>                          // for MAX_VIC_CONTROLLER
#ifndef __ASSEMBLER__
#include <error/common-errors.h>                        // for uint32_t
#endif

/* Module-specific FSP headers */
#include <cpu/arm-vic.h>                                // for ARM_VIC_IRQ_COUNT, FSP__ARM__COMMON...
#include <vic/vic-ld.h>                                 // for FSP__VIC__VIC_LD_H, Image$$VIC_ISR_...
#include <vic/sections-vic.h>                           // Immune from CT_ASSERT protection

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
CT_ASSERT(FSP__MISC__LINKER_SYMBOLS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__PROCESSOR__IRQS_HW_H, "Header file missing or invalid.")
CT_ASSERT(FSP__CPU__ARM_VIC_H, "Header file missing or invalid.")
CT_ASSERT(FSP__VIC__VIC_LD_H, "Header file missing or invalid.")
#endif

/*
 * Tegra interrupt vector
 *  * An interrupt vector is composed of:
 * Bits            Description
 * 31-5            VIC number
 * 4-0             VIC IRQ
 *
 * NOTE: The following macros do not use the bit operations as they can be
 * used in assembler. HW constant macros of the type "MK_*X*_CONST" allow the
 * headers to be used by the assembler and the linker scripts.
 * MK_SHIFT_CONST - Define a constant indicating shift amount.
 * MK_U32_CONST   - Define a u32 constant
 * MK_MASK_CONT   - Define a constant indicating bit-mask
 */
/**  Bitwise shift amount for VIC instance number in the vector */
#define VIC_ID_SHIFT                    MK_SHIFT_CONST(5)
/** Bit-mask for interrupt number in the VIC vector */
#define VIC_IRQ_MASK                    (ARM_VIC_IRQ_COUNT - MK_U32_CONST(1))
/** Bit-mask for VIC instance ID */
#define VIC_INSTANCE_MASK               MK_MASK_CONST(0x7FFFFFF)
/** Maximum valid value of VIC instance ID */
#define MAX_VIC_INSTANCE_ID             ((uint32_t)(MAX_VIC_CONTROLLER) - 1U)
/** Maximum valid value of interrupt vector */
#define MAX_VIC_INTERRUPT_VECTOR        ((MAX_VIC_INSTANCE_ID << VIC_ID_SHIFT) | VIC_IRQ_MASK)
/** Returns tegra interrupt vector based on VIC instance and IRQ numbers given as an input */
#define TEGRA_INTERRUPT(_c_, _v_)       (((((MK_U32_CONST(_c_))) & VIC_INSTANCE_MASK) << VIC_ID_SHIFT) | ((_v_) & VIC_IRQ_MASK))
/** Returns VIC instance number from the tegra interrupt vector. */
#define TEGRA_INTERRUPT_TO_VIC(_x_)     (((_x_) >> VIC_ID_SHIFT) & VIC_INSTANCE_MASK)
/** Returns IRQ number for the VIC instance from the tegra interrupt vector */
#define TEGRA_INTERRUPT_TO_IRQ(_x_)     ((_x_) & VIC_IRQ_MASK)

#ifndef __ASSEMBLER__

/**
 * Converts (struct vic_isr_map_s *) to uint32_t
 *
 * @param[in] addr void pointer which will be converted to uintptr_t
 * @retval value uintptr_t value of void pointer.
 */
static inline uint32_t vic_isr_ptr_to_uint32_t(struct vic_isr_map_s *addr)
{
    union type_cast_vic {
        struct vic_isr_map_s *addr;
        uint32_t addr_value;
    };
    union type_cast_vic t;

    t.addr = addr;

    return t.addr_value;
}

/**
 * @brief Structure exposed to save interrupt context
 */
typedef struct arm_vic_context irq_context;

/**
 * @brief Returns number of ISR map entries created by the clients
 */
static inline uint32_t num_isr_map_entries(void)
{
    uint32_t num_isr;

    num_isr =  vic_isr_ptr_to_uint32_t(&IMAGE_SYM_LIMIT(VIC_ISR_MAP));
    num_isr -= vic_isr_ptr_to_uint32_t(&IMAGE_SYM_BASE(VIC_ISR_MAP));

    return num_isr / sizeof(struct vic_isr_map_s);
}

/**
 * @brief Initialize the VIC controller.
 *
 * This function will initialize the various VICs and setup the vector
 * addresses for each vector. This function must be called in the
 * firmware initialization sequence as a precursor to VIC runtime
 * functions   
 *
 * No input argument.
 *
 * @pre
 * - Client driver has mapped ISR for respective device
 * interrupts using isr_map_entry.
 *
 *
 * @retval E_SUCCESS                   For success
 * @retval E_VIC_INVALID_VECTOR        ISR map entry with invalid vector ID
 * @retval E_VIC_NULL_IRQ_HANDLER      ISR map entry with NULL interrupt handler
 */
error_t tegra_safe_vic_init(void)               SECTION_VIC_INIT_TEXT;

/**
 *
 * @brief This function is the interrupt handler that gets called for any interrupt
 * vector that does not otherwise have a registered interrupt handler.
 *
 * @param[in] vector  Interrupt vector number (VIC and IRQ are encoded in the
 *                    vector number) that generated the unrecognized interrupt.
 *
 * This function is not expected to return.
 */
NO_RETURN void bad_irq(const irq_vect_t vector)           SECTION_VIC_ERROR_TEXT;

#endif
#endif
