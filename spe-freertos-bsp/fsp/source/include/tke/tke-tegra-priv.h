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

#ifndef TKE__TKE_TEGRA_PRIV_H
#define TKE__TKE_TEGRA_PRIV_H
#define FSP__TKE__TKE_TEGRA_PRIV_H                      1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */

/* Module-specific FSP headers */
#include <misc/macros.h>          // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD
#include <tke/tke-tegra.h>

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
#ifndef DOXYGEN_SHOULD_SKIP_THIS
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__TKE__TKE_TEGRA_H, "Header file missing or invalid.")
#endif

extern const uint32_t tke_top_base;

/** @addtogroup TKE_SUPPORTING_MACRO
 * @{
 */
/** Mask to indicate no interrupt is triggered */
#define TEGRA_TKE_NO_IRQ (~U32_C(0))
/** @} */

/**
 * @struct tegra_tke_conf
 *
 * @brief Structure to save HW details of the TKE Timer. It contains the cluster
 * and SOC-specific details of the timer. This structure is used to communicate
 * with the tke HW via the registers.
 * Note that, no public api directly uses this structure to interface with a
 * timer unit.
 * @{
 */
struct tegra_tke_conf
{
	/** Base address of TKE Timer */
	uint32_t base_addr;
	/** Timer IRQ number */
    uint32_t irq;
};
/** @} */

/**
 * @struct tegra_tke_id
 *
 * @brief Tegra specific details of the TKE Timer. This structure contains the
 * SW and HW details of the timer. The TKE unit APIs uses this structure to
 * interface with the timer HW and the SW APIs registered to the timers.
 * @{
 */
struct tegra_tke_id
{
	/** Configuration for the tke context */
    struct tegra_tke_conf const conf;
	/** TKE Timer IRQ callback function */
    tegra_tke_timer_callback callback;
	/** Opaque data pointer for the timer callback function */
    void *data;
};
/** @} */

#endif  /* TKE__TKE_TEGRA_PRIV_H */
