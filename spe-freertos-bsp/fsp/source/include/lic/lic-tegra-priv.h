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

#ifndef LIC__LIC_TEGRA_PRIV_H
#define LIC__LIC_TEGRA_PRIV_H
#define FSP__LIC__LIC_TEGRA_PRIV_H                      1

/**
 * @file lic/lic-tegra-priv.h
 * @brief Structures that are internal to the LIC driver
 */

/* Compiler headers */
#include <stdbool.h>                // for bool
#include <stdint.h>                 // for uint8_t, uint32_t, uint16_t

/* Early FSP headers */
#include <misc/ct-assert.h>         // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>            // for END_RFD_BLOCK, START_RFD_BLOCK

/* Module-specific FSP headers */
#include <lic/lic-tegra.h>          // for FSP__LIC__LIC_TEGRA_H, lic_irq_t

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
    CT_ASSERT(FSP__LIC__LIC_TEGRA_H, "Header file missing or invalid.")

/**
 * @file lic/lic-tegra-priv.h
 * @brief Structures that are internal to the LIC driver
 */

/**
 * @brief LIC irq handler context
 *
 * Structure that describes the parameter to the LIC irq handler.
 *
 * @id            pointer to LIC context id structure
 * @chan          channel that triggered the irq
 * @irqs_set      irqs enabled on this channel
 * @is_vfiq       if the channel is FIQ/IRQ
 */
typedef struct {
    struct tegra_lic_id *id;
    uint8_t             chan;
    uint32_t            irqs_set;
    bool                is_vfiq;
} lic_irq_context_t;


/**
 * @brief LIC configuration structure
 *
 * Structure that describes the configuration of the LIC.
 *
 * @base_chan       base channel for the current R5 cluster
 * @num_chans       number of LIC channels supported
 * @num_slices      number of slices supported per channel
 * @local_irq_base  base VIC interrupt number for the LIC interrupt lines
 * @lic_irq_base    start of the LIC interrupts for the cluster
 */
struct tegra_lic_conf {
    uint8_t         base_chan;
    uint8_t         num_chans;
    uint8_t         num_slices;
    uint16_t        local_irq_base;
    uint16_t        lic_irq_base;
};

/**
 * @brief LIC context ID structure
 *
 * Structure that is used by the LIC driver to manage the LIC state
 * during run time.
 *
 * @conf                LIC configuration for the R5 cluster
 * @lic_map             pointer to the LIC irq mapping for the cluster
 * @irq_contexts        Pointer to the irq contexts for the LIC interrupts to
 *                      R5 throught the local VIC
 * @lic_map_size        size of the LIC irq map for the cluster
 * @num_lic_irq_lines   Number of irq lines for LIC to the local VIC
 */
struct tegra_lic_id {
    const struct tegra_lic_conf conf;
    const lic_irq_t             *lic_map;
    lic_irq_context_t           **irq_contexts;
    uint32_t                    lic_map_size;
    const uint32_t              num_lic_irq_lines;
};

#endif
