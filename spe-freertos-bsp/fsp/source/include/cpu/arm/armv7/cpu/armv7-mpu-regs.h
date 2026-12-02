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

#ifndef CPU__ARMV7_MPU_REGS_H
#define CPU__ARMV7_MPU_REGS_H
#define FSP__CPU__ARMV7_MPU_REGS_H               1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <misc/nvrm_drf.h>
#include <misc/macros.h>          // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <cpu/armv7-regs.h>
#include <cpu/armv7-mpu.h>
#include <cpu/built-ins.h>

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
CT_ASSERT(FSP__MISC__NVRM_DRF_H, "Header file missing or invalid.")
CT_ASSERT(FSP__CPU__ARMV7_REGS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__CPU__ARMV7_MPU_H, "Header file missing or invalid.")
CT_ASSERT(FSP__CPU__BUILT_INS_H, "Header file missing or invalid.")
#endif /* DOXYGEN_SHOULD_SKIP_THIS */

/**
 * @file armv7-mpu-regs.h
 * @brief Functions that provide access to MPU specific registers.
 */

/**
 * @brief Read MPU Region Number Register
 *
 * Returns the contents of the MPU Region number register.  This register
 * selects the particular MPU region registers will be accessed.
 *
 * @pre None
 *
 * @return MPU Region Number Register
 */
static inline uint32_t
r5mpu_rd_rgnr(void)
{
    uint32_t    rgnr;

    __asm__ __volatile__("mrc p15, 0, %0, c6, c2, 0\n\t" : "=r" (rgnr));

    return rgnr;
}

/**
 * @brief Write MPU Region Number Register
 *
 * Writes the contents of the MPU Region Number Register.  This register
 * selects which MPU region registers will be accessed.
 *
 * @pre None
 *
 * @param[in]   region  Region number to be written into the MPU Region
 *                      Number Register.
 *
 * @return None
 */
static inline void
r5mpu_wr_rgnr(uint32_t region)
{
    __asm__ __volatile__("mcr p15, 0, %0, c6, c2, 0\n\t" : : "r" (region));
}

/**
 * @brief Read MPU Region Base Address Register
 *
 * Reads the contents of the MPU Region Base Address Register.  This register
 * must have been previously selected by writing to the MPU Region Number
 * Register in order to select the correct region.
 *
 * @pre None
 *
 * @return Contents of the MPU Region Base Address Register
 */
static inline uint32_t
r5mpu_rd_bar(void)
{
    uint32_t    bar;

    __asm__ __volatile__("mrc p15, 0, %0, c6, c1, 0\n\t" : "=r" (bar));

    return bar;
}

/**
 * @brief Write MPU Region Base Address Register
 *
 * Writes the contents of the MPU Region Base Address Register.  This register
 * must have been previously selected by writing to the MPU Region Number
 * Register in order to select the correct region.
 *
 * @pre None
 *
 * @param[in]   bar  Base Address that is to be written into the prevously
 *                   selected MPU region.
 *
 * @return None
 */
static inline void
r5mpu_wr_bar(uint32_t bar)
{
    __asm__ __volatile__("mcr p15, 0, %0, c6, c1, 0\n\t" : : "r" (bar));
}

/**
 * @brief Read MPU Region Size and Enable Register
 *
 * Reads the contents of the MPU Region Size and Enable Register.  This register
 * must have been previously selected by writing to the MPU Region Number
 * Register in order to select the correct region.
 *
 * @pre None
 *
 * @return Contents of the MPU Region Size and Enable Register
 */
static inline uint32_t
r5mpu_rd_size(void)
{
    uint32_t    size;

    __asm__ __volatile__("mrc p15, 0, %0, c6, c1, 2\n\t" : "=r" (size));

    return size;
}

/**
 * @brief Write MPU Region Size and Enable Register
 *
 * Writes the contents of the MPU Region Size and Enable Register.  This register
 * must have been previously selected by writing to the MPU Region Number
 * Register in order to select the correct region.
 *
 * @pre None
 *
 * @param[in]   size  Size and enable that is to be written into the prevously
 *                    selected MPU region.
 *
 * @return None
 */
static inline void
r5mpu_wr_size(uint32_t size)
{
    __asm__ __volatile__("mcr p15, 0, %0, c6, c1, 2\n\t" : : "r" (size));
}

/**
 * @brief Read MPU Region Access Control Register
 *
 * Reads the contents of the MPU Region Access Control Register.  This register
 * must have been previously selected by writing to the MPU Region Number
 * Register in order to select the correct region.
 *
 * @pre None
 *
 * @return Contents of the MPU Region Access Control Register
 */
static inline uint32_t
r5mpu_rd_access(void)
{
    uint32_t    access;

    __asm__ __volatile__("mrc p15, 0, %0, c6, c1, 4\n\t" : "=r" (access));

    return access;
}

/**
 * @brief Write MPU Region Access Control Register
 *
 * Writes the contents of the MPU Region Access Control Register.  This register
 * must have been previously selected by writing to the MPU Region Number
 * Register in order to select the correct region.
 *
 * @pre None
 *
 * @param[in]   access  Access Control that is to be written to the previously
 *                      selected MPU region.
 *
 * @return None
 */
static inline void
r5mpu_wr_access(uint32_t access)
{
    __asm__ __volatile__("mcr p15, 0, %0, c6, c1, 4\n\t" : : "r" (access));
}

/**
 * @brief Configures a specific MPU region
 *
 * Sets the indicated MPU region's registers:
 *   - MPU Region Base Address
 *   - MPU Region Size and Enable
 *   - MPU Region Access Control
 *
 * The values passed as arguments to this function must be according to
 * the values specified in Section 4.3.21 of the ARM Cortex R5 Technical
 * Reference Manual.
 *
 * @pre MPU region being configured must have been disabled prior to using
 *      this function.
 *
 * @param[in]   region  MPU region number to be configured
 * @param[in]   base    base address of the region
 * @param[in]   size    encoded size of the region
 * @param[in]   access  access permissions for the region
 *
 * @return None
 */
static inline void
r5mpu_region_config(uint32_t region,
                    uint32_t base,
                    uint32_t size,
                    uint32_t access)
{
    r5mpu_wr_rgnr(region);
    r5mpu_wr_bar(base);
    r5mpu_wr_access(access);
    r5mpu_wr_size(size);
}

/**
 * @brief Disable a specific MPU region
 *
 * This function will disable the indicated MPU region.  To re-enable the
 * region, r5MPU_region_config() must be called specifying all of the values.
 *
 * @pre None
 *
 * @param[in]  region  MPU region number to be disabled.
 *
 * @return None
 */
static inline void
r5mpu_region_disable(uint32_t region)
{
    r5mpu_wr_rgnr(region);
    r5mpu_wr_size(0UL);
}

/**
 * @brief Enable the MPU
 *
 * This function will enable the MPU.  The various MPU regions must have
 * been setup prior to this function being called.
 *
 * @pre None
 *
 * @return None
 */
static inline void
r5mpu_enable(void)
{
    uint32_t sctlr;

    sctlr = rd_sctlr();
    sctlr = NV_FLD_SET_DRF_NUM(R5, SCTLR, BR, 0U, sctlr);
    sctlr = NV_FLD_SET_DRF_NUM(R5, SCTLR, M, 1U, sctlr);
    wr_sctlr(sctlr);
}

/**
 * @brief Disable the MPU
 *
 * This function will disable the MPU. This restores the MPU's default mapping.
 * Careful attention must be paid to code layout so that execution can
 * successfully continue after this call executes.
 *
 * @pre None
 *
 * @return None
 */
static inline void
r5mpu_disable(void)
{
    uint32_t sctlr;

    sctlr = rd_sctlr();
    sctlr = NV_FLD_SET_DRF_NUM(R5, SCTLR, M, 0U, sctlr);
    wr_sctlr(sctlr);
}

/**
 * @brief Convert a size to an MPU encoding
 *
 * Convert a region size in bytes to the MPU's register encoding of the region
 * size. The supplied number of bytes must have a single bit set, and be at
 * least 32. The intention is for this function call to result in a compile-
 * time constant where possible, hence its presence in the header file.
 *
 * @pre None
 *
 * @param[in]  size_bytes  The number of bytes to be covered by the region
 *
 * @return MPU encoded size value
 */
static inline uint32_t
r5mpu_size(uint32_t size_bytes)
{
    return 31UL - arm_builtin_clz(size_bytes - 1U);
}

#endif
