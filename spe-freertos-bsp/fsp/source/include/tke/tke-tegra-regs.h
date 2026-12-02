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

#ifndef TKE__TKE_TEGRA_REGS_H
#define TKE__TKE_TEGRA_REGS_H
#define FSP__TKE__TKE_TEGRA_REGS_H                      1

/* Late FSP headers */
#include <misc/macros.h>                   // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/**
 * @defgroup TKE_CONF_REG
 * @brief TKE Timer Configuration Register Macros
 * @{
 */
/** TKE Timer configuration register offset */
#define TKE_TIMER_TMRCR_0               0x0
/** TKE Timer Present Trigger Value(PTV) 0 to 28 Bits*/
#define TKE_TIMER_TMRCR_0_PTV           0x1fffffffU
/** TKE Timer Periodic */
#define TKE_TIMER_TMRCR_0_PER           BIT(30)
/** TKE Timer enable (enables the countdown process) */
#define TKE_TIMER_TMRCR_0_EN            BIT(31)
/** @} */

/**
 * @defgroup TKE_STATUS_REG
 * @brief TKE Timer Status Register Macros
 * @{
 */
/** TKE Timer status register offset */
#define TKE_TIMER_TMRSR_0               0x4
/** TKE Timer Clear interrupt */
#define TKE_TIMER_TMRSR_0_INTR_CLR      BIT(30)
/** TKE Timer Present Counter Value */
#define TKE_TIMER_TMRSR_0_PCV           0x1fffffffU
/** @} */

/** @addtogroup TKE_SUPPORTING_MACRO
 * @{
 */
/** TKE Timer Clock Source Selection Register offset */
#define TKE_TIMER_TMRCSSR_0             0x8
/** @} */

#define TSC_MTSCANNR_0                  0x8
#define TSC_MTSCANDR_0                  0xc

#define TSC_MTSCANNR_0_M0_SHIFT         16
#define TSC_MTSCANNR_0_R0_SHIFT         0
#define TSC_MTSCANDR_0_D0_SHIFT         0
#define TSC_MTSCANNR_0_M0_MASK          (0xfff << TSC_MTSCANNR_0_M0_SHIFT)
#define TSC_MTSCANNR_0_R0_MASK          (0xfff << TSC_MTSCANNR_0_R0_SHIFT)
#define TSC_MTSCANDR_0_D0_MASK          (0xfff << TSC_MTSCANDR_0_D0_SHIFT)

#define TSC_BASE_RATE                   32768UL

#endif  /* FSP_TKE_TKE_TEGRA_REGS_H */
