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

#ifndef SOC_COMMON__HW_CONST_H
#define SOC_COMMON__HW_CONST_H
#define FSP__SOC_COMMON__HW_CONST_H                     1

#ifndef __ASSEMBLER__

#include <misc/macros.h>

#ifndef MK_U32_CONST
#define MK_U32_CONST(x)                 ((uint32_t)(x))
#endif

#ifndef MK_ADDR_CONST
#define MK_ADDR_CONST(_constant_)       (_constant_##UL)
#endif

#ifndef MK_ENUM_CONST
#define MK_ENUM_CONST(_constant_)       (_constant_##UL)
#endif

#ifndef MK_MASK_CONST
#define MK_MASK_CONST(_constant_)       (_constant_##UL)
#endif

#ifndef MK_SHIFT_CONST
#define MK_SHIFT_CONST(_constant_)      (_constant_##UL)
#endif

#ifndef MK_FIELD_CONST
#define MK_FIELD_CONST(_mask_, _shift_) (MK_MASK_CONST(_mask_) << (_shift_))
#endif

#ifndef MK_U64_ADDR_CONST
#define MK_U64_ADDR_CONST(_constant_)   (_constant_##ULL)
#endif

#else

#define MK_U32_CONST(_constant_)        (_constant_)
#define MK_ADDR_CONST(_constant_)       (_constant_)
#define MK_ENUM_CONST(_constant_)       (_constant_)
#define MK_MASK_CONST(_constant_)       (_constant_)
#define MK_SHIFT_CONST(_constant_)      (_constant_)

#define MK_FIELD_CONST(_mask_, _shift_) (MK_MASK_CONST(_mask_) << (_shift_))

#endif /* __ASSEMBLER__ */

#endif
