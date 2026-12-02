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

#ifndef MISC__GCC_ATTRS_H
#define MISC__GCC_ATTRS_H
#define FSP__MISC__GCC_ATTRS_H                         1

/*
 * GCC Attributes
 * Defines macros for GCC attributes
 */

/*
 * Common attributes
 */
#define GCC_ATTR_ALIGNED(X)                        __attribute__((aligned((X))))
#define GCC_ATTR_SECTION(X)                        __attribute__((section((X))))
#define GCC_ATTR_UNUSED                            __attribute__((unused))
#define GCC_ATTR_USED                              __attribute__((used))
#define GCC_ATTR_VISIBILITY_HIDDEN                 __attribute__((visibility("hidden")))
#define GCC_ATTR_VISIBILITY_INTERNAL               __attribute__((visibility("internal")))
#define GCC_ATTR_VISIBILITY_PROTECTED              __attribute__((visibility("protected")))
#define GCC_ATTR_WEAK                              __attribute__((weak))

/*
 * Function only attributes
 */
#define GCC_ATTR_ALWAYSINLINE                      __attribute__((always_inline))
#define GCC_ATTR_FORMAT_ARG(Idx)                   __attribute__((format_arg((Idx))))
#define GCC_ATTR_FORMAT_PRINTF(Idx, firstToCheck)  __attribute__((format(printf, (Idx), (firstToCheck))))
#define GCC_ATTR_NAKED                             __attribute__((naked))
#define GCC_ATTR_NOINLINE                          __attribute__((noinline))
#define GCC_ATTR_NONNULL(...)                      __attribute__((nonnull(__VA_ARGS__)))
#define GCC_ATTR_NONNULL_ALL                       __attribute__((nonnull))
#define GCC_ATTR_NORETURN                          __attribute__((noreturn))
#define GCC_ATTR_PURE                              __attribute__((pure))
#define GCC_ATTR_WARN_UNUSED                       __attribute__((warn_unused_result))
#define GCC_ATTR_NO_SSP                            __attribute__((__optimize__("no-stack-protector")))
#define GCC_ATTR_NO_PROFILE                        __attribute__((no_profile_instrument_function))

/*
 * Variable only attributes
 */
#define GCC_ATTR_CLEANUP(cleanupFcn)               __attribute__((cleanup((cleanupFcn))))
#define GCC_ATTR_PACKED                            __attribute__((packed))

/*
 * Misc attributes
 */
#define GCC_ATTR_FALLTHROUGH                       __attribute__((fallthrough))

#endif /* MISC__GCC_ATTRS_H */
/** end of file **/
