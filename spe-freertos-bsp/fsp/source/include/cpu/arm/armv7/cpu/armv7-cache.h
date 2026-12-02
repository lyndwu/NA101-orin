/*
 * SPDX-FileCopyrightText: Copyright (c) 2016-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef CPU__ARMV7_CACHE_H
#define CPU__ARMV7_CACHE_H
#define FSP__CPU__ARMV7_CACHE_H                  1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>        // For START_RFD_BLOCK, END_RFD_BLOCK, ...

/* Module-specific FSP headers */

/**
 * @file armv7-cache.h
 * @brief Assembly functions that implement the ARM V7 cache instructions
 */

#define CACHE_LINE_SIZE         32UL
#define CACHE_LINE_MASK         (~(CACHE_LINE_SIZE - 1UL))

/**
 * @brief Invalidate branch predictor all
 *
 * Allows for the BPIALL instruction to be placed in C code.  It will
 * invalidate the entire state of the branch predictor.
 *
 * @return none
 */
static inline void
bpiall(void)
{
    __asm__ __volatile__(
        "mcr    p15, 0, %0, c7, c5, 6\n\t"
        : : "r" (0) : "memory"
        );
}

/**
 * @brief Invalidate branch predictor by VA
 *
 * Allows for the BPIMVA instruction to be placed in C code.  It will
 * invalidate the specified virtual address from the branch predictor.
 *
 * @param[in] addr Virtual address to be removed from the branch predictor.
 *
 * @return none
 */
static inline void
bpimva(uint32_t addr)
{
    __asm__ __volatile__(
        "mcr    p15, 0, %0, c7, c5, 7\n\t"
        : : "r" (addr) : "memory"
        );
}

/**
 * @brief Instruction cache line invalidate by VA
 *
 * Allows for the ICIMVAU instruction to be placed in C code.  It will
 * invalidate the cache line that contains the specified virtual address
 * from the iCache.
 *
 * @param[in] addr Virtual address of the cache line in the iCache to
 * be invalidated.
 *
 * @return none
 */
static inline void
icimvau(uint32_t addr)
{
    __asm__ __volatile__(
        "mcr    p15, 0, %0, c7, c5, 1\n\t"
        : : "r" (addr) : "memory"
        );
}

/**
 * @brief Instruction cache invalidate all
 *
 * Allows for the ICIALLU instruction to be placed in C code.  It will
 * invalidate the entire iCache.
 *
 * @return none
 */
static inline void
iciallu(void)
{
    __asm__ __volatile__(
        "mcr    p15, 0, %0, c7, c5, 0\n\t"
        : : "r" (0) : "memory"
        );
}

/**
 * @brief Data cache line clean by VA to PoC
 *
 * Allows for the DCCMVAC instruction to be placed in C code.  It will
 * clean the indicated cache line.  That is, if the cache line is "dirty"
 * it will be written back to DRAM but the data will remain in the dCache.
 *
 * The "clean" is done to the point of coherence in the cache hierarchy.
 *
 * @param[in] addr Virtual address of the cache line in the dCache to
 * be invalidated.
 *
 * @return none
 */
static inline void
dccmvac(uint32_t addr)
{
    __asm__ __volatile__(
        "mcr    p15, 0, %0, c7, c10, 1\n\t"
        : : "r" (addr) : "memory"
        );
}

/**
 * @brief Data cache line clean by VA to PoU
 *
 * Allows for the DCCMVAU instruction to be placed in C code.  It will
 * clean the indicated cache line.  That is, if the cache line is "dirty"
 * it will be written back to DRAM but the data will remain in the dCache.
 *
 * The "clean" is done to the point of unification in the cache hierarchy.
 *
 * @param[in] addr Virtual address of the cache line in the dCache to
 * be cleaned.
 *
 * @return none
 */
static inline void
dccmvau(uint32_t addr)
{
    __asm__ __volatile__(
        "mcr    p15, 0, %0, c7, c11, 1\n\t"
        : : "r" (addr) : "memory"
        );
}

/**
 * @brief Data cache line invalidate by VA to PoC
 *
 * Allows for the DCIMVAC instruction to be placed in C code.  It will
 * invalidate the indicated cache line.
 *
 * The invalidation is done to the point of coherence.
 *
 * @param[in] addr Virtual address of the cache line in the dCache to
 * be invalidated.
 *
 * @return none
 */
static inline void
dcimvac(uint32_t addr)
{
    __asm__ __volatile__(
        "mcr    p15, 0, %0, c7, c6, 1\n\t"
        : : "r" (addr) : "memory"
        );
}

/**
 * @brief Data cache line clean and invaliate by VA to PoC
 *
 * Allows for the DCCIMVAC instruction to be placed in C code.  It will first
 * clean the indicated cache line (e.g. if the line is "dirty" it will be
 * written out to DRAM) before having the cache line invalidated (e.g. removed)
 * from the dCache.
 *
 * This operation is performed to the point of coherence.
 *
 * @param[in] addr Virtual address of the cache line in the dCache to be
 * cleaned and then invalidated.
 *
 * @return none
 */
static inline void
dccimvac(uint32_t addr)
{
    __asm__ __volatile__(
        "mcr    p15, 0, %0, c7, c14, 1\n\t"
        : : "r" (addr) : "memory"
        );
}

/**
 * @brief Invalidate all data caches
 *
 * Allows for the DCIVALL instruction to be placed in C code.  It will cause
 * all data caches to be invalidated.
 *
 * @return none
 */
static inline void
dcivall(void)
{
    __asm__ __volatile__(
        "mcr p15, 0, %0, c15, c5, 0\n\t"
        : : "r" (0) : "memory"
        );
}

/**
 * @brief Data cache line clean by set/way
 *
 * Allows for the DCCSW instruction to be placed in C code.  It will cause
 * the cache line specified by the set_way parameter to be cleaned (e.g. if
 * the cache line is dirty, it will be written to DRAM).
 *
 * @param[in] set_way
 * @parblock
 * This is the set and way in the cache that is to  be cleaned.
 *
 * Bits 31:30 specify the way in the dCache
 *
 * Bits 13:5 specify the set in the dCache
 * @endparblock
 *
 * @return none
 */
static inline void
dccsw(uint32_t set_way)
{
    __asm__ __volatile__(
        "mcr    p15, 0, %0, c7, c10, 2\n\t"
        : : "r" (set_way) : "memory"
        );
}

#endif
