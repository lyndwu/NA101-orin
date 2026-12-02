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

#ifndef MISC__ATTRIBUTES_H
#define MISC__ATTRIBUTES_H
#define FSP__MISC__ATTRIBUTES_H                         1

/* Compiler headers */

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>         // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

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
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")

#ifndef __ASSEMBLER__

#define NO_RETURN       __attribute__ ((noreturn))
#define NAKED           __attribute__ ((naked))

#ifdef LONG_CALLS
#define LONG_CALL       __attribute__ ((__long_call__))
#else
#define LONG_CALL
#endif

#define NO_INLINE       __attribute__ ((noinline))
#define SECTION(_s_)    __attribute__ ((section(_s_)))
#define ALIAS(_s_)      __attribute__ ((alias(STR(_s_))))
#define USED            __attribute__ ((used))
#define WEAK            __attribute__ ((weak))
#define ALIGN(_v_)      __attribute__ ((aligned(_v_)))

#ifndef USE_C11
#define C99_Alignof(_x_)    ((~sizeof(_x_))+1)
#define FSP_ALIGNOF         C99_Alignof
#else
#define FSP_ALIGNOF         _Alignof
#endif

#ifndef UNUSED
#define UNUSED(x)       ((void)x)
#endif

/*
 * Use UNUSED_NONCONST_PTR to declare deliberate design intent NOT to use const
 * even though the contents of the data pointed to is not modified.
 *
 * MISRA flags non-const pointers when the data is untouched even though
 * the data may be modified in future code updates or it is semantically changing.
 *
 * Please don't overuse. Prefer const data instead.
 * It usually leads to a cleaner design and more efficient workflow.
 */
static inline void UNUSED_NONCONST_PTR(void* whitelist_this)
{
        /*
         * This is likely to be flagged with MISRA Directive 8.13 violation.
         * It should be white-listed using static code scanning tools.
         */

        UNUSED(whitelist_this);
}

#endif
#endif
