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

#ifndef MISC__CT_ASSERT_H
#define MISC__CT_ASSERT_H

/*
 * Compile time assertion check
 *
 * If the asserted condition fails, it will result in a compilation error
 * due to the fact that a boolean condition that is false will be 0 which
 * results in a division by 0 (as seen by the compiler).
 */
#ifndef __ASSEMBLER__

#define DO_CT_CONCAT(_x_, _y_)    _x_##_y_
#define CT_CONCAT(_a_, _b_)     DO_CT_CONCAT(_a_, _b_)

#ifdef USE_C11
#define CT_ASSERT(_cond_, _msg_)    _Static_assert(_cond_, _msg_);
#else
#define CT_ASSERT(_cond_, _msg_)                                                    \
    enum { CT_CONCAT(ASSERT_LINE_, __COUNTER__) = (1/(int)(!!(_cond_))) };
#endif // USE_C11

#else

#define CT_ASSERT(_cond_, _msg_)

#endif // __ASSEMBLER__

#define HEADER_CHECK(x) CT_ASSERT((x), "Header file missing or invalid.")

#endif // MISC__CT_ASSERT_H
