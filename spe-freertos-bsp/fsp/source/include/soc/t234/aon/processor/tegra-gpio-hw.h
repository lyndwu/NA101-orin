/*
 * SPDX-FileCopyrightText: Copyright (c) 2020-2024 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef PROCESSOR__GPIO_TEGRA_HW_H
#define PROCESSOR__GPIO_TEGRA_HW_H
#define FSP__PROCESSOR__GPIO_TEGRA_HW_H                  1

/* Early FSP headers */
#include <misc/ct-assert.h>             // for CT_ASSERT

/* Late FSP headers */
#include <soc-common/hw-const.h>        // for MK_U32_CONST
#include <misc/macros.h>                // for START_RFD_BLOCk, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <gpio/tegra-gpio-priv.h>       // for struct tegra_gpio_id

START_RFD_BLOCK(MISRA, DEVIATE, Rule_2_5, "Approval: Bug 3175244, DR: SWE-FSP-013-SWSADR.docx",
                MISRA, DEVIATE, Rule_2_3, "Approval:  On-file, DR: SWE-FSP-010-SWSADR.docx",
                MISRA, DEVIATE, Directive_4_9, "Approval: Bug 200531995, DR: SWE-FSP-012-SWSADR.docx")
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
CT_ASSERT(FSP__GPIO__TEGRA_GPIO_PRIV_H, "Header file missing or invalid.")
CT_ASSERT(FSP__SOC_COMMON__HW_CONST_H, "Header file missing or invalid.")
END_RFD_BLOCK(MISRA, DEVIATE, Rule_2_3, "Approval:  On-file, DR: SWE-FSP-010-SWSADR.docx")

/* GPIOs implemented by main GPIO controller */
#define TEGRA_GPIO_BANK_ID_A    MK_U32_CONST(0)
#define TEGRA_GPIO_BANK_ID_B    MK_U32_CONST(1)
#define TEGRA_GPIO_BANK_ID_C    MK_U32_CONST(2)
#define TEGRA_GPIO_BANK_ID_D    MK_U32_CONST(3)
#define TEGRA_GPIO_BANK_ID_E    MK_U32_CONST(4)
#define TEGRA_GPIO_BANK_ID_F    MK_U32_CONST(5)
#define TEGRA_GPIO_BANK_ID_G    MK_U32_CONST(6)
#define TEGRA_GPIO_BANK_ID_H    MK_U32_CONST(7)
#define TEGRA_GPIO_BANK_ID_I    MK_U32_CONST(8)
#define TEGRA_GPIO_BANK_ID_J    MK_U32_CONST(9)
#define TEGRA_GPIO_BANK_ID_K    MK_U32_CONST(10)
#define TEGRA_GPIO_BANK_ID_L    MK_U32_CONST(11)
#define TEGRA_GPIO_BANK_ID_M    MK_U32_CONST(12)
#define TEGRA_GPIO_BANK_ID_N    MK_U32_CONST(13)
#define TEGRA_GPIO_BANK_ID_P    MK_U32_CONST(14)
#define TEGRA_GPIO_BANK_ID_Q    MK_U32_CONST(15)
#define TEGRA_GPIO_BANK_ID_R    MK_U32_CONST(16)
#define TEGRA_GPIO_BANK_ID_S    MK_U32_CONST(17)
#define TEGRA_GPIO_BANK_ID_T    MK_U32_CONST(18)
#define TEGRA_GPIO_BANK_ID_U    MK_U32_CONST(19)
#define TEGRA_GPIO_BANK_ID_V    MK_U32_CONST(20)
#define TEGRA_GPIO_BANK_ID_X    MK_U32_CONST(21)
#define TEGRA_GPIO_BANK_ID_Y    MK_U32_CONST(22)
#define TEGRA_GPIO_BANK_ID_Z    MK_U32_CONST(23)
#define TEGRA_GPIO_BANK_ID_AC   MK_U32_CONST(24)
#define TEGRA_GPIO_BANK_ID_AD   MK_U32_CONST(25)
#define TEGRA_GPIO_BANK_ID_AE   MK_U32_CONST(26)
#define TEGRA_GPIO_BANK_ID_AF   MK_U32_CONST(27)
#define TEGRA_GPIO_BANK_ID_AG   MK_U32_CONST(28)

/* GPIOs implemented by AON GPIO controller */
#define TEGRA_GPIO_BANK_ID_AA   MK_U32_CONST(0)
#define TEGRA_GPIO_BANK_ID_BB   MK_U32_CONST(1)
#define TEGRA_GPIO_BANK_ID_CC   MK_U32_CONST(2)
#define TEGRA_GPIO_BANK_ID_DD   MK_U32_CONST(3)
#define TEGRA_GPIO_BANK_ID_EE   MK_U32_CONST(4)
#define TEGRA_GPIO_BANK_ID_GG   MK_U32_CONST(5)

INLINE_RFD(MISRA, DEVIATE, Rule_20_10, "Approval: Bug 200532008, DR: SWE-FSP-035-SWSADR.docx")
#define TEGRA_GPIO(bank, offset) ((TEGRA_GPIO_BANK_ID_##bank * 8) + offset)

#define MAX_GPIO_CONTROLLERS    MK_U32_CONST(2)

/* Main GPIO controller */
extern struct tegra_gpio_id tegra_gpio_id_main;

/* AON GPIO controller */
extern struct tegra_gpio_id tegra_gpio_id_aon;

END_RFD_BLOCK(MISRA, DEVIATE, Rule_2_5, "Approval: Bug 3175244, DR: SWE-FSP-013-SWSADR.docx",
              MISRA, DEVIATE, Directive_4_9, "Approval: Bug 200531995, DR: SWE-FSP-012-SWSADR.docx")

#endif
