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

#ifndef HW_CONFIG__VIC_IRQS_H
#define HW_CONFIG__VIC_IRQS_H
#define FSP__HW_CONFIG__VIC_IRQS_H                      1

/* Compiler headers */

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>                   // for START_RFD_BLOCK, END_RFD_BLOCK, ...

/* Module-specific FSP headers */
#include <processor/irqs-hw.h>
#include <vic/tegra-vic.h>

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
CT_ASSERT(FSP__PROCESSOR__IRQS_HW_H, "Header file missing or invalid.")
CT_ASSERT(FSP__VIC__TEGRA_VIC_H, "Header file missing or invalid.")

#define NUM_VICS                        2

/*
 * Define the various vectors where the VIC and IRQ are encoded into one value
 */
#define INTERRUPT_WDTFIQ                TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_WDTFIQ)
#define INTERRUPT_WDTIRQ                TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_WDTIRQ)
#define INTERRUPT_TIMER0                TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_TIMER0)
#define INTERRUPT_TIMER1                TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_TIMER1)
#define INTERRUPT_TIMER2                TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_TIMER2)
#define INTERRUPT_TIMER3                TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_TIMER3)
#define INTERRUPT_MBOX                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_MBOX)
#define INTERRUPT_GTE                   TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_GTE)
#define INTERRUPT_PMU                   TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_PMU)
#define INTERRUPT_DMA0                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_DMA0)
#define INTERRUPT_DMA1                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_DMA1)
#define INTERRUPT_DMA2                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_DMA2)
#define INTERRUPT_DMA3                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_DMA3)
#define INTERRUPT_DMA4                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_DMA4)
#define INTERRUPT_DMA5                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_DMA5)
#define INTERRUPT_DMA6                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_DMA6)
#define INTERRUPT_DMA7                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_DMA7)
#define INTERRUPT_V0RSVD17              TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_V0RSVD17)
#define INTERRUPT_I2C2                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_I2C2)
#define INTERRUPT_I2C3                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_I2C3)
#define INTERRUPT_SPI                   TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_SPI)
#define INTERRUPT_DMIC                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_DMIC)
#define INTERRUPT_UART_1                TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_UART_1)
#define INTERRUPT_UART_J                TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_UART_J)
#define INTERRUPT_CAN1_0                TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_CAN1_0)
#define INTERRUPT_CAN1_1                TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_CAN1_1)
#define INTERRUPT_CAN2_0                TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_CAN2_0)
#define INTERRUPT_CAN2_1                TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_CAN2_1)
#define INTERRUPT_LIC0                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_LIC0)
#define INTERRUPT_LIC1                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_LIC1)
#define INTERRUPT_LIC2                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_LIC2)
#define INTERRUPT_LIC3                  TEGRA_INTERRUPT(0, NV_AON_INTERRUPT_LIC3)

// VIC1 interrupts
#define INTERRUPT_NOC_ERR               TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_NOC_ERR)
#define INTERRUPT_GPIO                  TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_GPIO)
#define INTERRUPT_WAKE0                 TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_WAKE0)
#define INTERRUPT_PMC                   TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_PMC)
#define INTERRUPT_V1RSVD4               TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD4)
#define INTERRUPT_PM                    TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_PM)
#define INTERRUPT_FPUINT                TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_FPUINT)
#define INTERRUPT_V1RSVD7               TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD7)
#define INTERRUPT_ACTMON                TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_ACTMON)
#define INTERRUPT_AOWDT                 TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_AOWDT)
#define INTERRUPT_TOP0_HSP_DB           TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_TOP0_HSP_DB)
#define INTERRUPT_CTIIRQ                TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_CTIIRQ)
#define INTERRUPT_NOC_SEC               TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_NOC_SEC)
#define INTERRUPT_CAR                   TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_CAR)
#define INTERRUPT_UART6                 TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_UART6)
#define INTERRUPT_UART8                 TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_UART8)
#define INTERRUPT_GPIO_3                TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_GPIO_3)
#define INTERRUPT_CEC                   TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_CEC)
#define INTERRUPT_V1RSVD18              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD18)
#define INTERRUPT_V1RSVD19              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD19)
#define INTERRUPT_V1RSVD20              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD20)
#define INTERRUPT_V1RSVD21              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD21)
#define INTERRUPT_V1RSVD22              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD22)
#define INTERRUPT_V1RSVD23              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD23)
#define INTERRUPT_V1RSVD24              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD24)
#define INTERRUPT_V1RSVD25              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD25)
#define INTERRUPT_V1RSVD26              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD26)
#define INTERRUPT_V1RSVD27              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD27)
#define INTERRUPT_V1RSVD28              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD28)
#define INTERRUPT_V1RSVD29              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD29)
#define INTERRUPT_V1RSVD30              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD30)
#define INTERRUPT_V1RSVD31              TEGRA_INTERRUPT(1, NV_AON_INTERRUPT_V1RSVD31)

#endif
