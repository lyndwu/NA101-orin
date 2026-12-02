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

/* Compiler headers */
#include <stdint.h>                                  // for uint32_t, ...

/* Early FSP headers */
#include <misc/ct-assert.h>                          // for CT_ASSERT

/* Hardware headers */
#include <address_map_new.h>                         // for NV_ADDRESS_MAP_AON_GPIO_0_BASE, NV_ADDRESS_MAP_GPIO_CTL0_BASE
#include <argpio_sw.h>                               // for GPIO_A_ENABLE_CONFIG_00_0, ....

/* Late FSP headers */
#include <misc/macros.h>                             // for ARRAY_SIZE

/* Module-specific FSP headers */
#include <gpio/tegra-gpio-priv.h>                    // for struct gpio_irq_handler
#include <processor/tegra-gpio-hw-params.h>          // for TEGRA_MAIN_GPIO_ID0_IRQ, TEGRA_GPIO_IRQ_STATUS_REG, ...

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
CT_ASSERT(FSP__GPIO__TEGRA_GPIO_PRIV_H, "Header file missing or invalid.")
CT_ASSERT(FSP__PROCESSOR__GPIO_TEGRA_HW_PARAMS_H, "Header file missing or invalid.")

#define TEGRA_GPIO_IRQ_STATUS_REG       (GPIO_N_INTERRUPT_STATUS_G4_0 - \
                                         GPIO_N_ENABLE_CONFIG_00_0)

static const uint32_t tegra_gpio_main_bases[] = {
    GPIO_A_ENABLE_CONFIG_00_0,
    GPIO_B_ENABLE_CONFIG_00_0,
    GPIO_C_ENABLE_CONFIG_00_0,
    GPIO_D_ENABLE_CONFIG_00_0,
    GPIO_E_ENABLE_CONFIG_00_0,
    GPIO_F_ENABLE_CONFIG_00_0,
    GPIO_G_ENABLE_CONFIG_00_0,
    GPIO_H_ENABLE_CONFIG_00_0,
    GPIO_I_ENABLE_CONFIG_00_0,
    GPIO_J_ENABLE_CONFIG_00_0,
    GPIO_K_ENABLE_CONFIG_00_0,
    GPIO_L_ENABLE_CONFIG_00_0,
    GPIO_M_ENABLE_CONFIG_00_0,
    GPIO_N_ENABLE_CONFIG_00_0,
    GPIO_P_ENABLE_CONFIG_00_0,
    GPIO_Q_ENABLE_CONFIG_00_0,
    GPIO_R_ENABLE_CONFIG_00_0,
    GPIO_X_ENABLE_CONFIG_00_0,
    GPIO_Y_ENABLE_CONFIG_00_0,
    GPIO_Z_ENABLE_CONFIG_00_0,
    GPIO_AC_ENABLE_CONFIG_00_0,
    GPIO_AD_ENABLE_CONFIG_00_0,
    GPIO_AE_ENABLE_CONFIG_00_0,
    GPIO_AF_ENABLE_CONFIG_00_0,
    GPIO_AG_ENABLE_CONFIG_00_0,
};

static struct gpio_irq_handler tegra_gpio_main_handlers[
                               ARRAY_SIZE(tegra_gpio_main_bases) *
                               GPIOS_PER_BANK];

static uint8_t main_bank_irq_status[ARRAY_SIZE(tegra_gpio_main_bases)] = {0};

/* Number of pins per bank are captured by manual inspection of HW manuals */
static const uint8_t num_pins_per_bank[ARRAY_SIZE(tegra_gpio_main_bases)] =
                       {8, 1, 8, 4, 8, 6, 8, 8, 7, 6, 8, 4, 8, 8, 8, 8, 6, 8, 8, 8, 8, 4, 2, 4, 8};

static uint32_t tegra_main_gpio_id_irqs[] = {
    TEGRA_MAIN_GPIO_ID0_IRQ,
    TEGRA_MAIN_GPIO_ID1_IRQ,
    TEGRA_MAIN_GPIO_ID2_IRQ,
    TEGRA_MAIN_GPIO_ID3_IRQ,
    TEGRA_MAIN_GPIO_ID4_IRQ,
    TEGRA_MAIN_GPIO_ID5_IRQ,
};

struct tegra_gpio_id tegra_gpio_id_main = {
    .base_addr         = NV_ADDRESS_MAP_GPIO_CTL_BASE,
    .bank_count        = ARRAY_SIZE(tegra_gpio_main_bases),
    .bank_bases        = tegra_gpio_main_bases,
    .irqs              = tegra_main_gpio_id_irqs,
    .nirqs             = ARRAY_SIZE(tegra_main_gpio_id_irqs),
    .gpio_irq_handlers = tegra_gpio_main_handlers,
    .irq_status_offset = TEGRA_GPIO_IRQ_STATUS_REG,
    .bank_irq_status   = main_bank_irq_status,
    .isr_status        = true,
    .num_pins          = num_pins_per_bank,
};

