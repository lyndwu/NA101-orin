/*
 * SPDX-FileCopyrightText: Copyright (c) 2021-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef CPU__MMIO_ACCESS_H
#define CPU__MMIO_ACCESS_H
#define FSP__CPU__MMIO_ACCESS_H                         1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <cpu/type-conversion.h>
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
CT_ASSERT(FSP__CPU__TYPE_CONVERSION_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
#endif

/**
 * @file mmio-access.h
 * @brief functions that provide access to read and write the memory
 * mapped hardware registers.
 */

/**
 * @brief Read a 32-bit value from a memory mapped register
 *
 * Provides an alias for 'readl' from <reg-access/reg-access.h>.
 *
 * This function will read a 32-bit value from the memory mapped register
 * specified by the address parameter passed.
 *
 * @param[in] addr Address of the memory mapped register
 *
 * @return contents of the register
 */
static inline uint32_t ioread32(uintptr_t addr)
{
    return *(fsp_u32_to_vl_u32_ptr(addr));
}

/**
 * @brief Read a 32-bit value from a memory mapped register address
 *
 * Provides an alias for 'readl_base_offset' from <reg-access/reg-access.h>.
 *
 * This function will read a 32-bit value from the memory mapped register
 * specified by the address computed by the sum of the passed parameters
 * base and offset.
 *
 * @param[in] base Base address of the memory mapped register
 * @param[in] offset offset of the memory mapped register
 *
 * @return contents of the register
 */
static inline uint32_t ioread32_offset(uintptr_t base, uint32_t offset)
{
    uint32_t data;

    __asm__ __volatile__ (
            "ldr %0, [%1, %2]\n\t"
            : "=r" (data)
            : "r" (base), "Ir" (offset)
    );

    return data;
}

/**
 * @brief Write a 32-bit value to a memory mapped register
 *
 * Provides an alias for 'writel' from <reg-access/reg-access.h>.
 *
 * This function will write a 32-bit value to the memory mapped register
 * specified by the address parameter passed.
 *
 * @param[in] addr Address of the memory mapped register
 * @param[in] data value to be written to the memory mapped register
 */
static inline void iowrite32(uintptr_t addr, uint32_t data)
{
    *(fsp_u32_to_vl_u32_ptr(addr))= data;
}

/**
 * @brief Write a 32-bit value to a memory mapped register address
 *
 * Provides an alias for 'writel_base_offset' from <reg-access/reg-access.h>.
 *
 * This function will write a 32-bit value to the memory mapped register
 * address computed by the sum of the passed parameters base and offset.
 *
 * @param[in] base Base address of the memory mapped register
 * @param[in] offset offset of the memory mapped register; offset is immediate value
 * @param[in] data value to be written to the memory mapped register
 */
static inline void iowrite32_offset(uintptr_t base, uint32_t offset, uint32_t data)
{
    __asm__ __volatile__ (
            "str %0, [%1, %2]\n\t"
            :
            : "r" (data), "r" (base), "Ir" (offset)
            : "memory"
    );
}

/**
 * @brief Write a 32-bit value to a memory mapped register address
 *
 * Provides an alias for 'writel_base_regoffset' from <reg-access/reg-access.h>.
 *
 * This function will write a 32-bit value to the memory mapped register
 * address computed by the sum of the passed parameters base and offset.
 *
 * @param[in] base Base address of the memory mapped register
 * @param[in] offset offset of the memory mapped register; offset is register value
 * @param[in] data value to be written to the memory mapped register
 */
static inline void iowrite32_regoffset(uintptr_t base, uint32_t offset, uint32_t data)
{
    __asm__ __volatile__ (
            "str %0, [%1, %2]\n\t"
            :
            : "r" (data), "r" (base), "r" (offset)
            : "memory"
    );
}

#endif
