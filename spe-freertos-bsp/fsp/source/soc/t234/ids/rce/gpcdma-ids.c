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

/* Early FSP headers */
#include <misc/ct-assert.h>                 // for CT_ASSERT
#include <soc-common/hw-const.h>            /* Must appear before any hwinc files */

/* Hardware headers */
#include <address_map_new.h>                // for NV_ADDRESS_MAP_RCE_DMA_BASE

/* Late FSP headers */
#include <hw-config/vic-irqs.h>             // for INTERRUPT_DMA...
#include <soc-common/clk-tegra-hw.h>        // for tegra_rst_rce_gpcdma
#include <gpcdma/gpcdma-priv.h>             // for struct gpcdma_id, gpcdma_channel
#include <gpcdma/sections-gpcdma.h>         // Immune from CT_ASSERT
#include <port/gpcdma-port-priv.h>          // Immune from CT_ASSERT

/*
 * Compile-time check for FSP header files
 *   Each FSP header file contains a signature unique to that file, and the
 *   FSP project.  The CT_ASSERT macro (contained in misc/macros.h) can
 *   check for this signature.  If it does not exist, then the build will
 *   abort.
 *
 *   This is a trap for projects which have their own include files of the
 *   same names, but different contents.  This trap ensures that only the
 *   files from the FSP project, are built into the FSP source code.
 */
CT_ASSERT(FSP__SOC_COMMON__HW_CONST_H, "Header file missing or invalid.")
CT_ASSERT(FSP__HW_CONFIG__VIC_IRQS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__SOC_COMMON__CLK_TEGRA_HW_H, "Header file missing or invalid.")
CT_ASSERT(FSP__GPCDMA__GPCDMA_PRIV_H, "Header file missing or invalid.")

SECTION_GPCDMA_RODATA
const struct gpcdma_hw_handle gpcdma_hw_handle_rce = {
    .rst = tegra_rst_rce_gpcdma,
};

SECTION_GPCDMA_DATA
struct gpcdma_channel gpcdma_chan0;

SECTION_GPCDMA_DATA
struct gpcdma_channel gpcdma_chan1;

SECTION_GPCDMA_DATA
struct gpcdma_channel gpcdma_chan2;

SECTION_GPCDMA_DATA
struct gpcdma_channel gpcdma_chan3;

SECTION_GPCDMA_DATA
struct gpcdma_channel gpcdma_chan4;

SECTION_GPCDMA_DATA
struct gpcdma_channel gpcdma_chan5;

SECTION_GPCDMA_DATA
struct gpcdma_channel gpcdma_chan6;

SECTION_GPCDMA_DATA
struct gpcdma_channel gpcdma_chan7;

SECTION_GPCDMA_DATA
struct gpcdma_id_s gpcdma_id_rce = {
    .conf = {
        .base_addr = NV_ADDRESS_MAP_RCE_DMA_BASE,
        .irqs = {
            [0] = INTERRUPT_DMA0,
            [1] = INTERRUPT_DMA1,
            [2] = INTERRUPT_DMA2,
            [3] = INTERRUPT_DMA3,
            [4] = INTERRUPT_DMA4,
            [5] = INTERRUPT_DMA5,
            [6] = INTERRUPT_DMA6,
            [7] = INTERRUPT_DMA7,
        },
        .hw_handle = &gpcdma_hw_handle_rce,
    },
    .channels = {
        [0] = &gpcdma_chan0,
        [1] = &gpcdma_chan1,
        [2] = &gpcdma_chan2,
        [3] = &gpcdma_chan3,
        [4] = &gpcdma_chan4,
        [5] = &gpcdma_chan5,
        [6] = &gpcdma_chan6,
        [7] = &gpcdma_chan7,
    },
};
