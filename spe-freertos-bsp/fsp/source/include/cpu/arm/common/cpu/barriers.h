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

#ifndef CPU__BARRIERS_H
#define CPU__BARRIERS_H
#define FSP__CPU__BARRIERS_H                    1

/* Compiler headers */

/* Early FSP headers */

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>        // For START_RFD_BLOCK, END_RFD_BLOCK, ...

/* Module-specific headers */

/**
 * @file barriers.h
 * @brief Definitions for various synchronization barriers
 */

/**
 * @brief Cache Op Completed Barrier
 *
 * This function will stall the pipeline until the pending
 * cache operations have completed.
 *
 * @return none
 */
static inline void barrier_cache_op_complete(void)
{
    __asm__ __volatile__("dsb sy\n\t" : : : "memory");
}

/**
 * @brief Compiler Barrier
 *
 * This function will prevent the compiler from optimizing away
 * the portion of code that the function appears in.
 *
 * @return none
 */
static inline void barrier_compiler(void)
{
    __asm__ __volatile__("" : : : "memory");
}

/**
 * @brief Memory Order Barrier
 *
 * This function will ensure that memory operations that appear
 * after this function (in time) will be commited to memory after
 * memory operations that appear before this function (in time).
 *
 * @return none
 */
static inline void barrier_memory_order(void)
{
    __asm__ __volatile__("dmb sy\n\t" : : : "memory");
}

/**
 * @brief Memory Complete Barrier
 *
 * This function will stall the pipeline such that all pending
 * memory operations complete before the next instruction is
 * executed.
 *
 * @return none
 */
static inline void barrier_memory_complete(void)
{
    __asm__ __volatile__("dsb sy\n\t" : : : "memory");
}

/**
 * @brief Instruction Synchronization Barrier
 *
 * This function causes the pipeline to be flushed such that all
 * instructions that follow are fetched from cache or memory.  This
 * ensures that the certain operations that affect the overall state
 * of the processor are seen by instructions that follow this barrier.
 *
 * @return none
 */
static inline void barrier_instruction_synchronization(void)
{
    __asm__ __volatile__("isb sy\n\t" : : : "memory");
}

#endif
