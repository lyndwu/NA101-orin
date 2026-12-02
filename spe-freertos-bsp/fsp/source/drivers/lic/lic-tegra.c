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
#include <stdbool.h>                // for bool, false
#include <stddef.h>                 // for NULL
#include <stdint.h>                 // for uint32_t, uint8_t, UINT8_MAX, UIN...
                                    // IWYU pragma: no_include <errno.h>

/* Early FSP headers */
#include <misc/ct-assert.h>         // for CT_ASSERT
#include <soc-common/hw-const.h>    /* Must appear before any hwinc files */

/* Hardware headers */
#include <address_map_new.h>        // for NV_ADDRESS_MAP_LIC_BASE
#include <arintr_ctlr.h>            // for INTR_CTLR_CHANNEL0_SLICE0_IER_0...

/* Late FSP headers */
#include <error/common-errors.h>    // for E_SUCCESS, error_t
#include <misc/bitops.h>            // for BIT, bit_number, FSP__MISC__BITOPS_H
#include <reg-access/reg-access.h>  // for readl_base_offset, writel_base_of...
#include <irq/safe-irqs.h>          // for in_interrupt, enter_critical, exi...
#include <misc/macros.h>            // for ARRAY_SIZE,...

/* Module-specific FSP headers */
#include <lic/lic-errors.h>         // for E_LIC_ERR_NULL_PTR, E_LIC_ERR_NO_...
#include <lic/lic-tegra-priv.h>     // for tegra_lic_id, ...
#include <lic/lic-tegra.h>          // for tegra_lic_int, ...
#include <lic/sections-lic.h>       // for SECTION_LIC_TEXT, ...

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
    CT_ASSERT(FSP__SOC_COMMON__HW_CONST_H, "Header file missing or invalid.")
    CT_ASSERT(FSP__ERROR__COMMON_ERRORS_H, "Header file missing or invalid.")
    CT_ASSERT(FSP__MISC__BITOPS_H, "Header file missing or invalid.")
    CT_ASSERT(FSP__REG_ACCESS__REG_ACCESS_H, "Header file missing or invalid.")
    CT_ASSERT(FSP__IRQ__SAFE_IRQS_H, "Header file missing or invalid.")
    CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
    CT_ASSERT(FSP__LIC__LIC_ERRORS_H, "Header file missing or invalid.")
    CT_ASSERT(FSP__LIC__LIC_TEGRA_PRIV_H, "Header file missing or invalid.")
    CT_ASSERT(FSP__LIC__LIC_TEGRA_H, "Header file missing or invalid.")

#define LIC_IER_REG         INTR_CTLR_CHANNEL0_SLICE0_IER_0
#define LIC_IER_SET_REG     INTR_CTLR_CHANNEL0_SLICE0_IER_SET_0
#define LIC_IER_CLR_REG     INTR_CTLR_CHANNEL0_SLICE0_IER_CLR_0
#define LIC_IDR_REG         INTR_CTLR_CHANNEL0_SLICE0_IDR_0
#define LIC_IEP_CLASS_REG   INTR_CTLR_CHANNEL0_SLICE0_IEP_CLASS_0
#define LIC_VIRQ_REG        INTR_CTLR_CHANNEL0_SLICE0_VIRQ_0
#define LIC_VFIQ_REG        INTR_CTLR_CHANNEL0_SLICE0_VFIQ_0

#define LIC_CHAN_OFFSET \
    (INTR_CTLR_CHANNEL1_SLICE0_VIRQ_0 - INTR_CTLR_CHANNEL0_SLICE0_VIRQ_0)
#define LIC_SLICE_OFFSET \
    (INTR_CTLR_CHANNEL0_SLICE1_VIRQ_0 - INTR_CTLR_CHANNEL0_SLICE0_VIRQ_0)

static inline uint32_t
lic_reg(uint32_t base, uint32_t offset)
{
    return (base + offset);
}

static inline uint32_t
lic_chan_slice_reg(uint8_t chan, uint8_t slice, uint32_t offset)
{
    return ((chan * LIC_CHAN_OFFSET) + (slice * LIC_SLICE_OFFSET) + offset);
}

static inline uint32_t
lic_ier_set(uint32_t base, uint8_t chan, uint8_t slice)
{

    return lic_reg(base, lic_chan_slice_reg(chan, slice, LIC_IER_SET_REG));
}

static inline uint32_t
lic_ier_clr(uint32_t base, uint8_t chan, uint8_t slice)
{

    return lic_reg(base, lic_chan_slice_reg(chan, slice, LIC_IER_CLR_REG));
}

static inline uint32_t
lic_iep_class(uint32_t base, uint8_t chan, uint8_t slice)
{
    return lic_reg(base, lic_chan_slice_reg(chan, slice, LIC_IEP_CLASS_REG));
}

static inline uint32_t
lic_virq(uint32_t base, uint8_t chan, uint8_t slice)
{
    return lic_reg(base, lic_chan_slice_reg(chan, slice, LIC_VIRQ_REG));
}

static inline uint32_t
lic_vfiq(uint32_t base, uint8_t chan, uint8_t slice)
{
    return lic_reg(base, lic_chan_slice_reg(chan, slice, LIC_VFIQ_REG));
}

SECTION_LIC_TEXT void tegra_lic_irq_handler(void *data)
{
    const lic_irq_context_t   *ctx = (lic_irq_context_t *)data;
    const struct tegra_lic_id *id  = ctx->id;
    uint8_t                   chan = ctx->chan;
    uint32_t                  virq[LIC_MAX_SLICES];
    uint8_t                   slice = 0;
    uint32_t                  lic_irq, irq;
    uint32_t                  mask;
    uint32_t                  irqs_left = ctx->irqs_set;
    uint32_t                  reg;
    uint32_t                  chiplet_base;
    irq_callback_fn           isr_handler;

    while (irqs_left != 0UL) {
        lic_irq = bit_number(irqs_left);
        irq = lic_irq + id->conf.lic_irq_base;
        slice = id->lic_map[lic_irq].slice;
        mask = BIT32_FN(id->lic_map[lic_irq].bit);
        isr_handler = id->lic_map[lic_irq].routine;
        chiplet_base = id->lic_map[lic_irq].chiplet_base;
        reg = ctx->is_vfiq ?
              lic_vfiq(chiplet_base, chan, slice) :
              lic_virq(chiplet_base, chan, slice);

        virq[slice] = readl(reg);
        if ((virq[slice] & mask) != 0UL) {
            if (isr_handler != NULL) {
                isr_handler(id->lic_map[lic_irq].cb_data);
            } else {
                irq_handler(irq);
            }
        }

        irqs_left &= ~BIT32_FN(lic_irq);
    }

}

SECTION_LIC_TEXT error_t
tegra_lic_irq_enable(const struct tegra_lic_id *id,
                     uint32_t irq)
{
    error_t  ret = E_SUCCESS;
    uint32_t lic_irq;
    uint32_t irq_line;
    uint32_t chiplet_base;
    uint8_t  chan;

    if (id == NULL) {
        ret = E_LIC_NULL_PTR;
        goto out;
    }

    if (irq < id->conf.lic_irq_base) {
        ret = E_LIC_INVALID_IRQ;
        goto out;
    }

    lic_irq = irq - id->conf.lic_irq_base;
    if (lic_irq >= id->lic_map_size) {
        ret = E_LIC_INVALID_IRQ;
        goto out;
    }

    irq_line = id->lic_map[lic_irq].local_irq - (uint32_t)id->conf.local_irq_base;
    if (irq_line > id->num_lic_irq_lines) {
        ret = E_LIC_INVALID_IRQ;
        goto out;
    }
    chan = id->irq_contexts[irq_line]->chan;
    chiplet_base = id->lic_map[lic_irq].chiplet_base;

    if (!in_interrupt()) {
        enter_critical();
    }

    writel(BIT32_FN(id->lic_map[lic_irq].bit),
           lic_ier_set(chiplet_base, chan, id->lic_map[lic_irq].slice));

    if (!in_interrupt()) {
        exit_critical();
    }

out:
    return ret;
}

SECTION_LIC_TEXT error_t
tegra_lic_irq_disable(const struct tegra_lic_id *id,
                      uint32_t irq)
{
    error_t  ret = E_SUCCESS;
    uint32_t lic_irq;
    uint32_t irq_line;
    uint32_t chiplet_base;
    uint8_t  chan;

    if (id == NULL) {
        ret = E_LIC_NULL_PTR;
        goto out;
    }

    if (irq < id->conf.lic_irq_base) {
        ret = E_LIC_INVALID_IRQ;
        goto out;
    }

    lic_irq = irq - id->conf.lic_irq_base;
    if (lic_irq >= id->lic_map_size) {
        ret = E_LIC_INVALID_IRQ;
        goto out;
    }

    irq_line = id->lic_map[lic_irq].local_irq - (uint32_t)id->conf.local_irq_base;
    if (irq_line > id->num_lic_irq_lines) {
        ret = E_LIC_INVALID_IRQ;
        goto out;
    }
    chan = id->irq_contexts[irq_line]->chan;
    chiplet_base = id->lic_map[lic_irq].chiplet_base;

    if (!in_interrupt()) {
        enter_critical();
    }

    writel(BIT32_FN(id->lic_map[lic_irq].bit),
           lic_ier_clr(chiplet_base, chan, id->lic_map[lic_irq].slice));

    if (!in_interrupt()) {
        exit_critical();
    }

out:
    return ret;
}

static error_t
tegra_lic_validate_irq_context(const struct tegra_lic_id *id)
{
    error_t  ret = E_SUCCESS;
    uint32_t i;
    uint32_t chan;
    uint8_t  max_chan;

    for (i = 0UL; i < id->num_lic_irq_lines; i += 1UL) {
        if (id->irq_contexts[i] == NULL) {
            ret = E_LIC_INVALID_PARAM;
            goto out;
        }

        chan  = id->irq_contexts[i]->chan;
        max_chan = id->conf.base_chan;
        max_chan += id->conf.num_chans;
        if ((chan < id->conf.base_chan) || (chan >= max_chan)) {
            ret = E_LIC_INVALID_PARAM;
            goto out;
        }

        id->irq_contexts[i]->irqs_set = 0UL;
    }

out:
    return ret;
}

static void
tegra_lic_configure_lic_map(const struct tegra_lic_id *id)
{
    const lic_irq_context_t *irq_ctx;
    uint32_t                i;
    uint8_t                 chan;
    uint32_t                iep;
    bool                    is_vfiq;
    uint16_t                irq_line;
    uint8_t                 slice;
    uint32_t                chiplet_base;

    for (i = 0UL; i < id->lic_map_size; i += 1UL) {
        slice = id->lic_map[i].slice;
        chiplet_base = id->lic_map[i].chiplet_base;
        irq_line = id->lic_map[i].local_irq;
        irq_line -= id->conf.local_irq_base;
        irq_ctx = id->irq_contexts[irq_line];
        chan  = irq_ctx->chan;
        is_vfiq = irq_ctx->is_vfiq;

        iep = readl(lic_iep_class(chiplet_base, chan, slice));

        if (is_vfiq) {
            iep |= BIT32_FN(id->lic_map[i].bit);
        }
        writel(iep, lic_iep_class(chiplet_base, chan, slice));

        writel(BIT32_FN(id->lic_map[i].bit), lic_ier_clr(chiplet_base, chan, slice));

        id->irq_contexts[irq_line]->irqs_set |= BIT(i);
    }

}

static error_t
tegra_lic_set_irq_handlers(const struct tegra_lic_id *id)
{
    lic_irq_context_t *irq_ctx;
    uint32_t          i;
    uint32_t          local_irq;
    error_t           ret = E_SUCCESS;

    for (i = 0UL; i < id->num_lic_irq_lines; i += 1UL) {
        irq_ctx = id->irq_contexts[i];
        local_irq = id->conf.local_irq_base + i;

        ret = irq_safe_set_handler(local_irq, &tegra_lic_irq_handler, (void*)irq_ctx);
        if (ret == E_SUCCESS) {
            ret = irq_safe_enable(local_irq);
        }
        if (ret != E_SUCCESS) {
            break;
        }
    }

    return ret;
}

SECTION_LIC_INIT_TEXT error_t
tegra_lic_init(struct tegra_lic_id *id,
               const lic_irq_t *lic_map,
               const uint32_t lic_map_size)
{
    error_t  ret = E_SUCCESS;

    if (id == NULL) {
        ret = E_LIC_NULL_PTR;
        goto out;
    }

    if (id->conf.num_chans == 0UL) {
        ret = E_LIC_NO_CHANS;
        goto out;
    }

    if ((lic_map == NULL) || (lic_map_size == 0UL)) {
        ret = E_LIC_NO_MAP;
        goto out;
    }
    id->lic_map = lic_map;
    id->lic_map_size = lic_map_size;

    if (id->num_lic_irq_lines == 0UL) {
        ret = E_LIC_NO_IRQ;
        goto out;
    }

    if (id->num_lic_irq_lines != (id->conf.num_chans * 2UL)) {
        ret = E_LIC_INVALID_PARAM;
        goto out;
    }

    ret = tegra_lic_validate_irq_context(id);
    if (ret != E_SUCCESS) {
        goto out;
    }

    tegra_lic_configure_lic_map(id);

    ret = tegra_lic_set_irq_handlers(id);

out:
    return ret;
}

