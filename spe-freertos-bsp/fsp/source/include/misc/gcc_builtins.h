/*
 * SPDX-FileCopyrightText: Copyright (c) 2022-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

/**
 * @file gcc_builtins.h
 *
 * @brief GCC builtin macros
 *
 */

#ifndef MISC__GCC_BUILTINS_H
#define MISC__GCC_BUILTINS_H
#define FSP__MISC__GCC_BUILTINS_H                         1

/*
 * GCC Builtins
 * Defines macros for GCC builtin functions
 */

#define NVRV_BUILTIN_OFFSETOF(type, member) __builtin_offsetof(type, member)
#define NVRV_BUILTIN_UNREACHABLE            __builtin_unreachable

#endif /* MISC__GCC_BUILTINS_H */
/** end of file **/
