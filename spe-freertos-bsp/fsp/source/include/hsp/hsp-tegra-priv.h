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

#ifndef HSP__HSP_TEGRA_PRIV_H
#define HSP__HSP_TEGRA_PRIV_H
#define FSP__HSP__HSP_TEGRA_PRIV_H                      1

/**
 * @file hsp/hsp-tegra-priv.h
 * @brief Structures that are internal to the HSP driver
 */

/* Compiler headers */
#include <stdbool.h>
#include <stdint.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>        // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <hsp/hsp-tegra.h>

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
CT_ASSERT(FSP__HSP__HSP_TEGRA_H, "Header file missing or invalid.")

/**
 * @brief Maximum number of HSP shared mailboxes per instance
 *
 * Defines the maximum number of shared mailboxes that are available
 * per instance.
 */
#define MAX_TEGRA_HSP_SM  8U

/**
 * @brief HSP configuration structure
 *
 * Structure that describes the configuration of a HSP instance.
 *
 * @base_addr       base address of the HSP instance
 * @host_id         host identifier of the HSP instance
 * @db_irq          doorbell irq number, UINT32_MAX if none
 * @sh_irq          shared irq number, UINT32_MAX if none
 * @si_index        which shared IRQ is used, UINT8_MAX if none
 */
struct tegra_hsp_conf {
    uint32_t base_addr;
    uint32_t host;
    uint32_t db_irq;
    uint32_t sh_irq;
    uint8_t si_index;
};

/**
 * @brief HSP mailbox callback configuration structure
 *
 * Structure that describes the callback configuration of a shared
 * mailbox irq.
 *
 * @wide        32-bit or 128-bit
 * @callback    callback for the mailbox irq
 * @opaque      opaque data pointer for the callback
 */
struct hsp_sm {
    bool wide;
    tegra_hsp_sm_callback callback;
    void *opaque;
};

/**
 * @brief HSP context ID structure
 *
 * Structure that is used by the HSP driver to manage the HSP instance
 * during run time.
 *
 * @conf            HSP configuration of an instance
 * @db_callback     callback function on doorbell signal
 * @db_base         doorbell base address
 * @ss_base         shared semaphore base address
 * @sie_mask        shared interrupt enable mask
 * @sm              shared mailbox callback configuration array
 * @n_sm            number of shared mailboxes
 * @n_ss            number of shared semaphores
 * @n_as            number of arbitrated semaphores
 * @n_db            doorbell count
 * @n_si            shared interrupt count
 * @hsp_inited      initialization status
 * @suspended       suspend status across power gating states
 */
struct tegra_hsp_id {
    struct tegra_hsp_conf const conf;
    tegra_hsp_db_callback db_callback;
    uint32_t db_base;
    uint32_t ss_base;
    uint32_t sie_mask;
    struct hsp_sm sm[MAX_TEGRA_HSP_SM];
    uint8_t n_sm;
    uint8_t n_ss;
    uint8_t n_as;
    uint8_t n_db;
    uint8_t n_si;
    bool    hsp_inited;
    bool    suspended;
};

#endif
