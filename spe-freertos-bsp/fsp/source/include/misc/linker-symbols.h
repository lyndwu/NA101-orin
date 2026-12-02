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

#ifndef MISC__LINKER_SYMBOLS_H
#define MISC__LINKER_SYMBOLS_H
#define FSP__MISC__LINKER_SYMBOLS_H                     1

#include <misc/macros.h>

#if (!defined(USE_GCC) || (USE_GCC==0))
#define LINKER_SYM(_prefix_, _name_, _postfix_)                                 \
        _prefix_##$$##_name_##$$##_postfix_
#else
#define LINKER_SYM(_prefix_, _name_, _postfix_)                                 \
        _prefix_##_##_name_##_##_postfix_
#endif

#define LOAD_SYM_BASE(_name_)           LINKER_SYM(Load, _name_, Base)
#define LOAD_SYM_LIMIT(_name_)          LINKER_SYM(Load, _name_, Limit)
#define IMAGE_SYM_BASE(_name_)          LINKER_SYM(Image, _name_, Base)
#define IMAGE_SYM_LIMIT(_name_)         LINKER_SYM(Image, _name_, Limit)
#define IMAGE_SYM_LENGTH(_name_)        LINKER_SYM(Image, _name_, Length)

#endif
