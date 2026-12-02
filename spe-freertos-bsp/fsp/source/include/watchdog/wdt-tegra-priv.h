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

#ifndef WATCHDOG__WDT_TEGRA_PRIV_H
#define WATCHDOG__WDT_TEGRA_PRIV_H
#define FSP__WATCHDOG__WDT_TEGRA_PRIV_H                 1

/**
 * @file watchdog/wdt-tegra-priv.h
 * @brief Structures that are internal to the WDT driver
 */

/* Compiler headers */
#include <stdint.h>
#include <stdbool.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <misc/attributes.h>               // for FSP_ALIGNOF
#include <misc/macros.h>                   // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <watchdog/tegra-safe-wdt.h>

#ifndef DOXYGEN_SHOULD_SKIP_THIS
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
CT_ASSERT(FSP__MISC__ATTRIBUTES_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__WATCHDOG__TEGRA_SAFE_WDT_H, "Header file missing or invalid.")
#endif /* DOXYGEN_SHOULD_SKIP_THIS */

/**
 * @brief Watchdog ID Structure
 *
 * Structure that describes the implementation of a particular
 * watchdog timer instance.
 *
 * ``devname``: Name of watchdog timer instance
 *
 * ``base_addr``: Base address of watchdog timer
 *
 * ``irq``: IRQ vector number for watchdog timer
 *
 * ``fiq``: FIQ vector number for watchdog timer
 *
 */
struct tegra_wdt_id {
    const char      *devname;
    uint32_t        base_addr;
    uint32_t        irq;
    uint32_t        fiq;
};

/**
 * @brief Watchdog Timer Structure
 *
 * Structure that is used by the watchdog driver to manage the watchdog
 * timer instance during run-time.
 *
 * ``id``: Watchdog ID
 *
 * ``irq_callback``: function to call on IRQ
 *
 * ``irq_data``: data to supply to irq_callback
 *
 * ``fiq_callback``: function to call on FIQ
 *
 * ``fiq_data``: data to supply to fiq_callback
 *
 * ``irq_ack_by_callback``: ack IRQ in irq_callback, else ack in tegra_wdt_irq
 *
 * ``fiq_ack_by_callback``: ack FIQ in irq_callback, else ack in tegra_wdt_fiq
 *
 * ``challenge_response``: updates to watchdog timer requires a challenge / response
 *
 */
struct tegra_wdt {
    struct tegra_wdt_id         id;
    tegra_wdt_callback          irq_callback;
    void                        *irq_data;
    tegra_wdt_callback          fiq_callback;
    void                        *fiq_data;
    bool                        irq_ack_by_callback;
    bool                        fiq_ack_by_callback;
    bool                        challenge_response;
    uint8_t                     pad;
};

/**
 * @brief Converts const struct tegra_wdt_id * to uint32_t.
 *
 * @param[in] input const struct tegra_wdt_id pointer which will be converted to uint32_t
 * @return output uint32_t from const struct tegra_wdt_id
 *         pointer
 */
static inline uint32_t fsp_c_wdtid_ptr_to_u32(const struct tegra_wdt_id *input)
{
CT_ASSERT(FSP_ALIGNOF(const struct tegra_wdt_id *) >= FSP_ALIGNOF(uint32_t), "ASSERT due to data misalignment.")
    CT_ASSERT(sizeof(const struct tegra_wdt_id *) == sizeof(uint32_t), "ASSERT due to incompatible pointer sizes.")
    union cast_fsp_c_wdtid_ptr_to_u32 {
        const struct tegra_wdt_id *input;
        uint32_t output;
    };
    union cast_fsp_c_wdtid_ptr_to_u32 t;

    t.input = input;
    return t.output;
}

/**
 * @brief Converts uint32_t to const struct tegra_wdt *.
 *
 * @param[in] input uint32_t which will be converted to struct tegra_wdt pointer
 * @return output const struct tegra_wdt pointer from uint32_t
 */
static inline const struct tegra_wdt *fsp_u32_to_c_wdt_ptr(uint32_t input)
{
CT_ASSERT(FSP_ALIGNOF(uint32_t) >= FSP_ALIGNOF(const struct tegra_wdt *), "ASSERT due to data misalignment.")
    CT_ASSERT(sizeof(uint32_t) == sizeof(const struct tegra_wdt *), "ASSERT due to incompatible pointer sizes.")
    union cast_fsp_u32_to_c_wdt_ptr {
        uint32_t input;
        const struct tegra_wdt *output;
    };
    union cast_fsp_u32_to_c_wdt_ptr t;

    t.input = input;
    return t.output;
}

/**
 * @brief Converts const struct tegra_wdt * to struct tegra_wdt.
 *
 * @param[in] input const struct tegra_wdt which will be converted to struct tegra_wdt pointer
 * @return output struct tegra_wdt pointer from const struct
 *         tegra_wdt
 */
static inline struct tegra_wdt *fsp_c_wdt_ptr_to_wdt_ptr(const struct tegra_wdt *input)
{
CT_ASSERT(FSP_ALIGNOF(const struct tegra_wdt *) >= FSP_ALIGNOF(struct tegra_wdt *), "ASSERT due to data misalignment.")
    CT_ASSERT(sizeof(const struct tegra_wdt *) == sizeof(struct tegra_wdt *), "ASSERT due to incompatible pointer sizes.")
    union cast_fsp_c_wdt_ptr_to_wdt_ptr {
        const struct tegra_wdt *input;
        struct tegra_wdt *output;
    };
    union cast_fsp_c_wdt_ptr_to_wdt_ptr t;

    t.input = input;
    return t.output;
}

/**
 * @brief Converts const struct tegra_wdt_id * to void *.
 *
 * @param[in] input const struct tegra_wdt_id which will be converted to void pointer
 * @return output void pointer from const struct tegra_wdt_id
 */
static inline void *fsp_c_wdtid_ptr_to_v_ptr(const struct tegra_wdt_id *input)
{
CT_ASSERT(FSP_ALIGNOF(const struct tegra_wdt_id *) >= FSP_ALIGNOF(void *), "ASSERT due to data misalignment.")
    CT_ASSERT(sizeof(const struct tegra_wdt_id *) == sizeof(void *), "ASSERT due to incompatible pointer sizes.")
    union cast_fsp_c_wdtid_ptr_to_v_ptr {
        const struct tegra_wdt_id *input;
        void *output;
    };
    union cast_fsp_c_wdtid_ptr_to_v_ptr t;

    t.input = input;
    return t.output;
}

#ifndef DOXYGEN_SHOULD_SKIP_THIS
#endif /* DOXYGEN_SHOULD_SKIP_THIS */
#endif  /* FSP_WATCHDOG_WDT_TEGRA_PRIV_H */
