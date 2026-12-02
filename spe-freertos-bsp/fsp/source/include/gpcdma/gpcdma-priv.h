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

#ifndef GPCDMA__GPCDMA_PRIV_H
#define GPCDMA__GPCDMA_PRIV_H
#define FSP__GPCDMA__GPCDMA_PRIV_H                      1

/**
 * @file gpcdma-priv.h
 * @brief Structures that are internal to the GPCDMA driver
 */

/* Compiler headers */
#include <stdbool.h>
#include <stdint.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>            // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD
#include <gpcdma/gpcdma.h>
#include <lock/smplock.h>
#include <lock/smplock-up.h>        // for smplock_t
#include <soc-common/argpcdma-defs.h>  // for TEGRA_GPCDMA_NUM_CHANNELS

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
CT_ASSERT(FSP__GPCDMA__GPCDMA_H, "Header file missing or invalid.")
CT_ASSERT(FSP__LOCK__SMPLOCK_H, "Header file missing or invalid.")
CT_ASSERT(FSP__LOCK__SMPLOCK_UP_H, "Header file missing or invalid.")

struct gpcdma_hw_handle;

/**
 * @struct gpcdma_channel
 * @brief GPCDMA channel structure that describes the configuration of a GPCDMA controller.
 *
 * @{
 */
typedef struct gpcdma_channel {
	/** base address of the channel */
    uint32_t        chan_base;
	/** channel identifier ranging from 0 to 7 */
    uint32_t        id;
	/** channel irq */
    uint32_t        irq;
	/** total bytes transferred so far in this channel */
    uint64_t        total_bytes;
	/** words to transfer */
    uint32_t        words_to_xfer;
	/** per channel smplock for SMP systems */
    smplock_t       *lock;
	/** callback to be executed for asynchronous transfers */
    dma_callback    *callback;
	/** opaque data pointer for the callback function */
    void            *cdata;
	/** indicates if the channel xfers are synchronous */
    bool            synchronous;
	/** indicates if channel xfers are continuous */
    bool            continuous;
	/** indicates if the channel is busy */
    bool            busy;
}gpcdma_channel;
/** @} */

/**
 * @struct gpcdma_conf
 * @brief GPCDMA controller configuration structure that describes the configuration of a GPCDMA controller.
 *
 * @{
 */
typedef struct gpcdma_conf {
	/** base address of the controller */
    uint32_t                        base_addr;
	/** array of per channel irqs */
    const uint32_t                  irqs[TEGRA_GPCDMA_NUM_CHANNELS];
	/** port specific hw handle */
    const struct gpcdma_hw_handle   *hw_handle;
}gpcdma_conf;
/** @} */

/**
 * @struct gpcdma_id_s
 * @brief GPCDMA controller context structure that is used by the GPCDMA driver to manage the GPCDMA controller
 * during run time.
 *
 * @{
 */
struct gpcdma_id_s {
	/** GPCDMA controller instance configuration */
    const struct gpcdma_conf    conf;
	/** array of pointers to GPCDMA controller per-channel context */
    struct gpcdma_channel       *channels[TEGRA_GPCDMA_NUM_CHANNELS];
	/** GPCDMA controller initialization state */
    bool                        gpcdma_init_flag;
};
/** @} */

/**
 * @struct gpcdma_buf_desc
 * @brief GPCDMA source and destination buffers used in cyclic mode
 *
 * Structure that is used by the driver during cyclic mode.
 * It will store buffer descriptors equal to period length specified during transfers.
 *
 * @{
 */
typedef struct gpcdma_buf_desc {
	/** stores the source address */
    uint32_t src_addr;
	/** stores the destination address */
    uint32_t dst_addr;
	/** stores high source address */
    uint32_t hi_src_addr;
	/** stores high destination address */
    uint32_t hi_dst_addr;
}gpcdma_buf_desc;
/** @} */

#endif
