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

#ifndef HSP__HSP_TEGRA_DEFS_H
#define HSP__HSP_TEGRA_DEFS_H
#define FSP__HSP__HSP_TEGRA_DEFS_H                      1

/* Hardware headers */
#include <address_map_new.h>        // for NV_ADDRESS_MAP_TOP0_HSP_COMMON_SIZE
#include <arhsp_dbell.h>            // for HSP_DBELL_0_ENABLE_0, HSP_DBELL_0...
#include <arhsp_int.h>              // for HSP_INT_DIMENSIONING_0_nDB_SHIFT
#include <arhsp_shrd_mbox.h>        // for HSP_SHRD_MBOX_MBOX_0_SHRD_MBOX_0...
#include <arhsp_shrd_sem.h>         // for HSP_SHRD_SEM_0_SHRD_SMP_STA_0...

/* Late FSP headers */
#include <misc/macros.h>            // for START_RFD_BLOCk, END_RFD_BLOCK, INLINE_RFD

/**
 * @file hsp/hsp-tegra-defs.h
 * @brief defines that are internal to the HSP driver
 */

/**
 * @brief HSP commmon instance size
 *
 * Defines the HSP instance size
 */
#define HSP_COMMON_SIZE ((uint32_t)(NV_ADDRESS_MAP_TOP0_HSP_COMMON_SIZE))

/**
 * @brief HSP interrupt enable register offset
 *
 * Defines the HSP interrupt enable register offset
 */
#define HSP_INT_IE_OFFSET (HSP_INT_IE_1 - HSP_INT_IE_0)

/**
 * @brief HSP shared mailbox registers offset
 *
 * Defines the HSP shared mailbox registers offset
 */
#define HSP_SHRD_MBOX_OFFSET \
        ((uint32_t)HSP_SHRD_MBOX_MBOX_1_SHRD_MBOX_0 - (uint32_t)HSP_SHRD_MBOX_MBOX_0_SHRD_MBOX_0)

#define HSP_SHRD_MBOX_FULL_IE_OFFSET \
        ((uint32_t)HSP_SHRD_MBOX_MBOX_0_SHRD_MBOX_FULL_INT_IE_0)

#define HSP_SHRD_MBOX_EMPTY_IE_OFFSET \
        ((uint32_t)HSP_SHRD_MBOX_MBOX_0_SHRD_MBOX_EMPTY_INT_IE_0)

/**
 * @brief HSP shared mailbox TAG field bit mask
 *
 * Defines the bit mask for the HSP shared mailbox TAG field
 */
#define HSP_SHRD_MBOX_TAG_FIELD ((uint32_t)1 << HSP_SHRD_MBOX_MBOX_0_SHRD_MBOX_0_TAG_SHIFT)

#define HSP_SHRD_MBOX_TAG_FULL (HSP_SHRD_MBOX_TAG_FIELD)
#define HSP_SHRD_MBOX_TAG_EMPTY 0U

/**
 * @brief HSP shared mailbox DATA field bit mask
 *
 * Defines the bit mask for the HSP shared mailbox DATA field
 */
#define HSP_SHRD_MBOX_DATA_FIELD (HSP_SHRD_MBOX_MBOX_0_SHRD_MBOX_0_DATA_FIELD)

/**
 * @brief HSP doorbell registers offset
 *
 * Defines the HSP doorbell registers offset
 */
#define HSP_DBELL_OFFSET (HSP_DBELL_1_TRIGGER_0 - HSP_DBELL_0_TRIGGER_0)

/**
 * @brief HSP dimensioning field
 *
 * Defines the bit mask to extract the specific HSP dimensioning field
 * for a HSP instance
 */
#define HSP_INT_DIMENSIONING_FIELD(regval, field) \
        (((regval) >> HSP_INT_DIMENSIONING_0_ ## field ## _SHIFT) & \
                (((uint32_t)0xf << HSP_INT_DIMENSIONING_0_ ## field ## _SHIFT) >> \
                        HSP_INT_DIMENSIONING_0_ ## field ## _SHIFT))

/**
 * @brief shared semaphore status register offset
 *
 * Defines the HSP shared semaphore status register offset
 */
#define HSP_SHRD_SEM_STA    (HSP_SHRD_SEM_0_SHRD_SMP_STA_0)

/**
 * @brief shared semaphore set register offset
 *
 * Defines the HSP shared semaphore set register offset
 */
#define HSP_SHRD_SEM_SET    (HSP_SHRD_SEM_0_SHRD_SMP_STA_SET_0)

/**
 * @brief shared semaphore clear register offset
 *
 * Defines the HSP shared semaphore clear register offset
 */
#define HSP_SHRD_SEM_CLR    (HSP_SHRD_SEM_0_SHRD_SMP_STA_CLR_0)

/**
 * @brief shared semaphore registers offset
 *
 * Defines the HSP shared semaphore registers offset
 */
#define HSP_SHRD_SEM_OFFSET  \
    ((uint32_t)HSP_SHRD_SEM_1_SHRD_SMP_STA_0 - (uint32_t)HSP_SHRD_SEM_0_SHRD_SMP_STA_0)

/**
 * @brief HSP interrupt register mailbox full assert field
 *
 * Defines the mailbox full assert field for HSP interrupt register
 */
#define HSP_INT_IR_0_mbox_full_assert_FIELD \
    ((uint32_t)0xFFU << HSP_INT_IR_0_mbox_full_asserted_SHIFT)

/**
 * @brief invalid data pattern for HSP shared mailbox register
 *
 * Defines the invalid data pattern for the HSP shared mailbox register
 * due to the HW bug 200395605.
 */
#if defined(HW_BUG_200395605) && (HW_BUG_200395605 == 1)
    #define DEAD1001 MK_U32_CONST(0xdead1001)
#endif

#endif
