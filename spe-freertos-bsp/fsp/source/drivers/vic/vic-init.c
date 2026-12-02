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

/* Compiler headers */
#include <stdint.h>               // for uint32_t
#include <string.h>               // for NULL

/* Early FSP headers */
#include <misc/ct-assert.h>       // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <cpu/arm-vic.h>          // for arm_vic_set_isr_vect_addr, FSP__ARM...
#include <misc/linker-symbols.h>  // for IMAGE_SYM_BASE
#include <misc/macros.h>          // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD
#include <error/common-errors.h>  // for error_t, E_SUCCESS

/* Module-specific FSP headers */
#include <vic/tegra-vic.h>        // for num_isr_map_entries, FSP__VIC__TEGR...
#include <vic/sections-vic.h>     // Immune from CT_ASSERT protection
#include <vic/vic-ld.h>           // for vic_isr_map_s, Image$$VIC_ISR_MAP$$...
#include <vic/vic-errors.h>       // for E_VIC_INVALID_VECTOR_ID, ....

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
CT_ASSERT(FSP__CPU__ARM_VIC_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__LINKER_SYMBOLS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__ERROR__COMMON_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__VIC__TEGRA_VIC_H, "Header file missing or invalid.")
CT_ASSERT(FSP__VIC__VIC_LD_H, "Header file missing or invalid.")
CT_ASSERT(FSP__VIC__VIC_ERRORS_H, "Header file missing or invalid.")

/**
 * @brief safe_tegra_vic_init()
 *
 * This function will initialize the various VICs and setup the vector
 * addresses for each vector.
 *
 * No input argument.
 *
 * @pre Client driver has mapped ISR for respective device
 * interrupts using isr_map_entry.
 *
 * @func_req_id 9373448
 *
 * @retval E_SUCCESS                   For success
 * @retval E_VIC_INVALID_VECTOR        ISR map entry with invalid vector ID
 * @retval E_VIC_NULL_IRQ_HANDLER      ISR map entry with NULL interrupt handler
 */
SECTION_VIC_INIT_TEXT error_t tegra_safe_vic_init(void)
{
    uint32_t                    i;
    const struct vic_isr_map_s  *entry;
    uint32_t                    vic;
    uint32_t                    irq_num;
    error_t                     err = E_SUCCESS;

    for (i = 0; i < num_isr_map_entries(); i += 1U) {
        entry = &(((struct vic_isr_map_s *)&IMAGE_SYM_BASE(VIC_ISR_MAP))[i]);
        if (entry->vector > MAX_VIC_INTERRUPT_VECTOR) {
            err = E_VIC_INVALID_VECTOR;
            break;
        }
        if (NULL == entry->isr_handler) {
            err = E_VIC_NULL_IRQ_HANDLER;
            break;
        }

        vic = TEGRA_INTERRUPT_TO_VIC(entry->vector);
        irq_num = TEGRA_INTERRUPT_TO_IRQ(entry->vector);
        arm_vic_set_isr_vect_addr(vic_base_addr[vic],
                                  irq_num,
                                  entry->isr_handler);
    }

    return err;
}
