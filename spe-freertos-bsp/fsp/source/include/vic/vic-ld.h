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

#ifndef VIC__VIC_LD_H
#define VIC__VIC_LD_H
#define FSP__VIC__VIC_LD_H                              1

/* Compiler headers */
#ifndef __ASSEMBLER__
#include <stdint.h>               // for uint32_t
#endif

/* Early FSP headers */
#include <misc/ct-assert.h>       // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <misc/linker-symbols.h>  // for FSP__MISC__LINKER_SYMBOLS_H, IMAGE_...
#include <misc/macros.h>          // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <processor/irqs-hw.h>    // for FSP__PROCESSOR__IRQS_HW_H, MAX_VIC_...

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
CT_ASSERT(FSP__MISC__LINKER_SYMBOLS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__PROCESSOR__IRQS_HW_H, "Header file missing or invalid.")
#endif

#ifndef __ASSEMBLER__


/** VIC interrupt vector */
typedef uint32_t        irq_vect_t;

/**
 * @struct vic_isr_map_s
 * @brief  VIC layer ISR map structure.
 * @{
 */
struct vic_isr_map_s
{
    /** Tegra interrupt vector [0 - MAX_VIC_INTERRUPT_VECTOR] */
    irq_vect_t          vector;
    /** Pointer to the ISR for mapped tegra interrupt vector. Must not be NULL */
    void                (*isr_handler)(void);
};
/** @} */
extern struct vic_isr_map_s    IMAGE_SYM_BASE(VIC_ISR_MAP);
extern struct vic_isr_map_s    IMAGE_SYM_LIMIT(VIC_ISR_MAP);
extern const uint32_t vic_base_addr[MAX_VIC_CONTROLLER];

#endif // __ASSEMBLER__
#endif // VIC__VIC_LD_H
