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

/* Compiler headers */
#include <stdint.h>                 // for uint32_t, uint8_t, uint64_t
#include <stdbool.h>                // for bool, true, false
#include <string.h>                 // for memset, NULL

/* Early FSP headers */
#include <misc/ct-assert.h>         // for CT_ASSERT
#include <soc-common/hw-const.h>    // Must appear before any hwinc files

/* Hardware headers */
#include <araps_ast.h>              // for APS_AST_CONTROL_0, APS_AST_REGION...

/* Late FSP headers */
#include <cpu/type-conversion.h>    // for fsp_c_v_ptr_to_uptr, FSP__MISC_...
#include <debug/assert.h>           // for ASSERT, FSP__DEBUG__ASSERT_H
#include <error/common-errors.h>    // for E_SUCCESS, error_t
#include <misc/bitops.h>            // for hilo_to_64, HI32, LOW32, FSP__MIS...
#include <misc/macros.h>            // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD
#include <reg-access/reg-access.h>  // for readl_base_offset, writel_base_of...

/* Module-specific FSP headers */
#include <ast/ast-errors.h>         // for E_AST_INVALID_INPUT_PARAMETERS
#include <ast/sections-ast.h>       // Immune from CT_ASSERT protection
#include <ast/tegra-ast.h>          // for ast_tegra_id, tegra_ast_region_map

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
CT_ASSERT(FSP__CPU__TYPE_CONVERSION_H, "Header file missing or invalid.")
CT_ASSERT(FSP__DEBUG__ASSERT_H, "Header file missing or invalid.")
CT_ASSERT(FSP__ERROR__COMMON_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__BITOPS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__REG_ACCESS__REG_ACCESS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__AST__AST_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__AST__TEGRA_AST_H, "Header file missing or invalid.")

#define LO_SHIFT APS_AST_REGION_0_SLAVE_BASE_LO_0_SlvBase_SHIFT

#define MAX_VMINDEX            MK_U32_CONST(15)
#define AST_INSTANCE_R5_INDEX  AST_INSTANCE_0
#define AST_INSTANCE_DMA_INDEX AST_INSTANCE_1
#define AST_REGION_BASE        APS_AST_REGION_0_SLAVE_BASE_LO_0
#define AST_REG(_r_)           ((_r_) - AST_REGION_BASE)


/* Special values returned from VMINDEX search */
#define VMINDEX_PHYSICAL_STREAM_ID (MAX_VMINDEX + MK_U32_CONST(1))

SECTION_AST_TEXT static inline bool
ast_instance_valid(uint8_t instance_mask)
{
    bool        valid           = true;
    uint8_t     instance;

    instance = instance_mask & AST_INSTANCE_R5_AND_DMA;

    if ((instance == 0U)
        || ((tegra_ast_get_num_regions() > 8U)
            && (instance == AST_INSTANCE_R5_AND_DMA))) {
        valid = false;
    }

    return valid;
}

SECTION_AST_TEXT
static inline uint32_t ast_region_base(uint32_t ast_base,
                                       uint8_t region)
{
    const uint32_t region_stride = APS_AST_REGION_1_MASK_LO_0 -
                                   APS_AST_REGION_0_MASK_LO_0;
    return ast_base + AST_REGION_BASE + ((uint32_t)region * region_stride);
}

SECTION_AST_TEXT
static inline uint32_t streamid_ctl_reg(uint32_t ast_base,
                                        uint8_t vmindex)
{
    uint32_t ctl_stride = APS_AST_STREAMID_CTL_1 - APS_AST_STREAMID_CTL_0;

    return ast_base + APS_AST_STREAMID_CTL_0 + ((uint32_t)vmindex * ctl_stride);
}

SECTION_AST_TEXT
static bool ast_is_global_locked(uint32_t ast_base)
{
    bool status = false;

    uint32_t val = readl_base_offset(ast_base, APS_AST_CONTROL_0);

    if (((val & APS_AST_CONTROL_0_Lock_FIELD) >>
        APS_AST_CONTROL_0_Lock_SHIFT) == MK_U32_CONST(0x01)) {
        status = true;
    }
    return status;
}

SECTION_AST_TEXT
bool tegra_ast_is_global_locked(void)
{
    return ast_is_global_locked(ast_tegra_id[AST_INSTANCE_R5_INDEX]) ||
           ast_is_global_locked(ast_tegra_id[AST_INSTANCE_DMA_INDEX]);
}

SECTION_AST_TEXT
static error_t ast_get_vmindex(uint32_t ast_base,
                               uint8_t stream_id,
                               bool *return_is_enabled,
                               uint8_t *VMIndex)
{
    uint32_t mask = APS_AST_STREAMID_CTL_0_READ_MASK;
    uint32_t expected_val;
    uint8_t  free_vmindex = (uint8_t)MAX_VMINDEX + 2U;
    error_t  err = E_SUCCESS;

    expected_val = (uint32_t)(stream_id & APS_AST_STREAMID_CTL_StreamID_DEFAULT_MASK) <<
                    APS_AST_STREAMID_CTL_StreamID_SHIFT;
    expected_val |= APS_AST_STREAMID_CTL_Enable_FIELD;

    for (uint8_t tmpIndex = 0; tmpIndex <= MAX_VMINDEX; tmpIndex++) {
        uint32_t val = readl(streamid_ctl_reg(ast_base, tmpIndex)) & mask;

        if (val == expected_val) {
            *return_is_enabled = true;
            free_vmindex = tmpIndex;
            goto out;
        }

        /*
         * Select last free tmpIndex in order to avoid
         * collision w/ kernel and bootloader
         */
        if ((val & APS_AST_STREAMID_CTL_Enable_FIELD) != MK_U32_CONST(0x1)) {
            free_vmindex = tmpIndex;
        }
    }

    *return_is_enabled = false;
out:
    *VMIndex = free_vmindex;
    if(free_vmindex > VMINDEX_PHYSICAL_STREAM_ID) {
        err = E_AST_INVALID_VMINDEX;
    }
    return err;
}

SECTION_AST_TEXT
static error_t ast_set_streamid(uint32_t ast_base,
                                uint8_t vmindex,
                                uint8_t stream_id)
{
    uint32_t sid_ctl;
    uint32_t val;
    error_t  err = E_SUCCESS;

    /* ast_get_vmindex ensures that ast_base != 0 */
    sid_ctl = APS_AST_STREAMID_CTL_Enable_FIELD;
    sid_ctl |= ((uint32_t)(stream_id & APS_AST_STREAMID_CTL_StreamID_DEFAULT_MASK) <<
               APS_AST_STREAMID_CTL_StreamID_SHIFT);
    writel(sid_ctl, streamid_ctl_reg(ast_base, vmindex));

    /* Check that write was not blocked */
    val = readl(streamid_ctl_reg(ast_base, vmindex));
    if ((val & APS_AST_STREAMID_CTL_READ_MASK) != sid_ctl) {
        err = E_AST_INVALID_VMINDEX;
    }

    return err;
}

SECTION_AST_TEXT
static error_t ast_add_streamid(uint32_t ast_base,
                                uint8_t stream_id)
{
    uint8_t VMIndex;
    error_t err = E_SUCCESS;
    bool    already_enabled;

    err = ast_get_vmindex(ast_base, stream_id, &already_enabled, &VMIndex);
    if (err != E_SUCCESS) {
        goto out;
    }

    if (already_enabled) {
        goto out;
    }

    err = ast_set_streamid(ast_base, VMIndex, stream_id);
out:
    return err;
}

SECTION_AST_TEXT error_t
tegra_ast_addr_add_streamid(uint8_t stream_id,
                            uint32_t base)
{
    error_t     err = E_SUCCESS;

    if (base == 0U) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    err = ast_add_streamid(base, stream_id);
    if (err != E_SUCCESS) {
        goto out;
    }

  out:
    return err;
}

SECTION_AST_TEXT
error_t tegra_ast_add_streamid(uint8_t stream_id, uint8_t instance_mask)
{
    error_t err = E_SUCCESS;

    if (!ast_instance_valid(instance_mask)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    if ((instance_mask & AST_INSTANCE_R5) != 0U) {
        err = tegra_ast_addr_add_streamid(stream_id,
                                          ast_tegra_id[AST_INSTANCE_R5_INDEX]);
        if (err != E_SUCCESS) {
            goto out;
        }
    }

    if ((instance_mask & AST_INSTANCE_DMA) != 0U) {
        err = tegra_ast_addr_add_streamid(stream_id,
                                          ast_tegra_id[AST_INSTANCE_DMA_INDEX]);
    }

out:
    return err;
}

SECTION_AST_TEXT
static void ast_enable_region(uint32_t ast_base,
                              uint8_t region, uint8_t vmindex,
                              iova master, uint64_t slave,
                              uint64_t size)
{
    uint32_t region_base = ast_region_base(ast_base, region);
    uint32_t hi, lo;
    uint32_t snoopEnable = APS_AST_REGION_0_CONTROL_0_Snoop_DEFAULT_MASK <<
                           APS_AST_REGION_0_CONTROL_0_Snoop_SHIFT;
    uint32_t physicalStreamEnable = APS_AST_REGION_0_CONTROL_0_Physical_DEFAULT_MASK <<
                                    APS_AST_REGION_0_CONTROL_0_Physical_SHIFT;
    uint32_t tmpIndex = (uint32_t)(vmindex & APS_AST_REGION_0_CONTROL_0_VMIndex_DEFAULT_MASK) <<
                        APS_AST_REGION_0_CONTROL_0_VMIndex_SHIFT;
    uint32_t control = 0U;

    /*
     * PhysicalStreamEnable field of the region control register is RWGL protected.
     * If the client needs to enable a region with Physical streamID:
     *   - If PhysicalStreamEnable field is already set to 0x1, no action needed.
     *   - If PhysicalStreamEnable field is 0x0:
     *      - If global lock bit is set, region cannot be enabled with physical stream ID and
     *        error should be returned. This is taken care by the parent API
     *        tegra_ast_enable_phy_region that checks for the global lock status and region
     *        PhysicalStreamEnable field.
     *      - If global lock bit is not set, region can still be enabled with physical streamID
     *        by setting the PhysicalStreamEnable field
     * If the client needs to enable a region with non-physical streamID, no need to control the
     * PhysicalStreamEnable field.
     */
    if ((vmindex == VMINDEX_PHYSICAL_STREAM_ID) && !ast_is_global_locked(ast_base)) {
        control |= physicalStreamEnable;
    } else {
        control |= tmpIndex;
    }
    control |= snoopEnable;
    writel_base_offset(control, region_base, AST_REG(APS_AST_REGION_0_CONTROL_0));

    ASSERT(size != 0UL);
#ifndef AST_REGION_MASK_HAS_MASK
    hi = HI32((uint64_t)(size));
    lo = (LOW32((uint64_t)(size) & (uint64_t)APS_AST_REGION_0_MASK_LO_0_READ_MASK) >>
          APS_AST_REGION_0_MASK_LO_0_Mask_SHIFT);
#else
    hi = HI32((uint64_t)(size - 1UL));
    lo = (LOW32(size - 1UL) >> LO_SHIFT);
#endif

    control = (hi & APS_AST_REGION_0_MASK_HI_0_Mask_DEFAULT_MASK) <<
               APS_AST_REGION_0_MASK_HI_0_Mask_SHIFT;
    writel_base_offset(control, region_base, AST_REG(APS_AST_REGION_0_MASK_HI_0));

    control = (uint32_t)(lo & APS_AST_REGION_0_MASK_LO_0_Mask_DEFAULT_MASK) <<
               APS_AST_REGION_0_MASK_LO_0_Mask_SHIFT;
    writel_base_offset(control, region_base, AST_REG(APS_AST_REGION_0_MASK_LO_0));

    hi = HI32(master);
    lo = (LOW32(master) >> LO_SHIFT);
    control = (hi & APS_AST_REGION_0_MASTER_BASE_HI_0_MastBase_DEFAULT_MASK) <<
               APS_AST_REGION_0_MASTER_BASE_HI_0_MastBase_SHIFT;
    writel_base_offset(control, region_base, AST_REG(APS_AST_REGION_0_MASTER_BASE_HI_0));

    control = (uint32_t)(lo & APS_AST_REGION_0_MASTER_BASE_LO_0_MastBase_DEFAULT_MASK) <<
               APS_AST_REGION_0_MASTER_BASE_LO_0_MastBase_SHIFT;
    writel_base_offset(control, region_base, AST_REG(APS_AST_REGION_0_MASTER_BASE_LO_0));

    hi = HI32(slave);
    lo = (LOW32(slave) >> LO_SHIFT);
    control = (hi & APS_AST_REGION_0_SLAVE_BASE_HI_0_SlvBase_DEFAULT_MASK) <<
               APS_AST_REGION_0_SLAVE_BASE_HI_0_SlvBase_SHIFT;
    writel_base_offset(control, region_base, AST_REG(APS_AST_REGION_0_SLAVE_BASE_HI_0));

    control = (uint32_t)(lo & APS_AST_REGION_0_SLAVE_BASE_LO_0_SlvBase_DEFAULT_MASK) <<
               APS_AST_REGION_0_SLAVE_BASE_LO_0_SlvBase_SHIFT;
    control |= APS_AST_REGION_0_SLAVE_BASE_LO_0_Enable_FIELD;
    writel_base_offset(control, region_base, AST_REG(APS_AST_REGION_0_SLAVE_BASE_LO_0));
}

SECTION_AST_TEXT error_t
tegra_ast_addr_enable_region(uint8_t region,
                             uint8_t stream_id,
                             iova master,
                             uint64_t slave,
                             uint64_t size,
                             uint32_t base)
{
    bool     already_enabled;
    uint8_t  vmindex;
    error_t  err = E_SUCCESS;
    uint64_t slave_address_mask = MK_U64_ADDR_CONST(0xFFFFFFFF);
    uint64_t iova_address_mask = MK_U64_ADDR_CONST(0xFFFFFFFFFF);
    uint64_t region_size_mask = MK_U64_ADDR_CONST(0xFFF);

    if ((region > MAX_REGION_INDEX) ||
        ((slave & ~slave_address_mask) != 0U) ||
        ((master & ~iova_address_mask) != 0U) ||
        (size == 0U) || ((size - 1U) > slave_address_mask) ||
        ((size & region_size_mask) != 0U) || ((size & (size - 1U)) != 0U)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    if (((region_size_mask & slave) != 0UL) ||
        ((region_size_mask & master) != 0UL)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    err = tegra_ast_addr_add_streamid(stream_id, base);
    if (err != E_SUCCESS) {
        goto out;
    }

    err = ast_get_vmindex(base, stream_id, &already_enabled, &vmindex);
    if (err != E_SUCCESS) {
        goto out;
    }

    if (!already_enabled) {
        /* Setting streamID should also enable the VM */
        err = E_AST_INVALID_VMINDEX;
        goto out;
    }

    ast_enable_region(base, region, vmindex, master, slave, size);

out:
    return err;
}

SECTION_AST_TEXT
error_t tegra_ast_enable_region(uint8_t region, uint8_t stream_id,
                                iova master, uint64_t slave,
                                uint64_t size, uint8_t instance_mask)
{
    error_t  err = E_SUCCESS;

    if (!ast_instance_valid(instance_mask)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    if ((instance_mask & AST_INSTANCE_R5) != 0U) {
        err = tegra_ast_addr_enable_region(region, stream_id,
                                           master, slave, size,
                                           ast_tegra_id[AST_INSTANCE_R5_INDEX]);
        if (err != E_SUCCESS) {
            goto out;
        }
    }

    if ((instance_mask & AST_INSTANCE_DMA) != 0U) {
        err = tegra_ast_addr_enable_region(region, stream_id,
                                           master, slave, size,
                                           ast_tegra_id[AST_INSTANCE_DMA_INDEX]);
        if (err != E_SUCCESS) {
            goto out;
        }
    }

out:
    return err;
}

SECTION_AST_TEXT error_t
tegra_ast_addr_disable_region(uint8_t region,
                              uint32_t base)
{
    uint32_t    region_base;
    uint32_t    control;
    error_t     err             = E_SUCCESS;

    if ((region > MAX_REGION_INDEX) || (base == 0U)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    region_base = ast_region_base(base, region);
    control = readl_base_offset(region_base, AST_REG(APS_AST_REGION_0_SLAVE_BASE_LO_0));
    control &= ~APS_AST_REGION_0_SLAVE_BASE_LO_0_Enable_FIELD;
    writel_base_offset(control, region_base, AST_REG(APS_AST_REGION_0_SLAVE_BASE_LO_0));

out:
    return err;
}

SECTION_AST_TEXT
error_t tegra_ast_disable_region(uint8_t region, uint8_t instance_mask)
{
    error_t err = E_SUCCESS;

    if (!ast_instance_valid(instance_mask)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    if ((instance_mask & AST_INSTANCE_R5) != 0U) {
        err = tegra_ast_addr_disable_region(region,
                                            ast_tegra_id[AST_INSTANCE_R5_INDEX]);
        if (err != E_SUCCESS) {
            goto out;
        }
    }

    if ((instance_mask & AST_INSTANCE_DMA) != 0U) {
        err = tegra_ast_addr_disable_region(region,
                                            ast_tegra_id[AST_INSTANCE_DMA_INDEX]);
        if (err != E_SUCCESS) {
            goto out;
        }
    }

out:
    return err;
}

SECTION_AST_TEXT error_t
tegra_ast_addr_disable_default_region(uint32_t base)
{
    error_t     err             = E_SUCCESS;

    if (tegra_ast_get_num_regions() <= 8U) {
        err = E_AST_NOT_SUPPORTED;
        goto out;
    }

    if (base == 0U) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    writel(0U, base + AST_DM_REGION_SLAVE_BASE_LO);

out:
    return err;
}

SECTION_AST_TEXT
static error_t ast_get_region_stream_id(uint32_t ast_base,
                                        uint8_t region,
                                        uint8_t *streamID)
{
    uint32_t region_base = ast_region_base(ast_base, region);
    uint32_t val;
    error_t  err = E_SUCCESS;
    uint8_t  vmindex;

    val = readl_base_offset(region_base, AST_REG(APS_AST_REGION_0_SLAVE_BASE_LO_0));

    if ((val & APS_AST_REGION_0_SLAVE_BASE_LO_0_Enable_FIELD) != 0x01U) {
        err = E_AST_REGION_DISABLED;
        goto out;
    }

    val = readl_base_offset(region_base, AST_REG(APS_AST_REGION_0_CONTROL_0));

    if ((val & APS_AST_REGION_0_CONTROL_0_Physical_FIELD) != 0U) {
        /*
         * Return error code indicating the request is invalid for regions
         * mapped with physical streamID
         */
        err = E_AST_INVALID_PHY_REGION_REQUEST;
        goto out;
    }

    vmindex = (uint8_t)((uint32_t)(val & APS_AST_REGION_0_CONTROL_0_VMIndex_FIELD) >>
               APS_AST_REGION_0_CONTROL_0_VMIndex_SHIFT);
    val = readl(streamid_ctl_reg(ast_base, vmindex));

    if ((val & APS_AST_STREAMID_CTL_0_Enable_FIELD) != 0x01U) {
        err = E_AST_REGION_STREAMID_DISABLED;
        goto out;
    }

    *streamID = (uint8_t)((uint32_t)(val & APS_AST_STREAMID_CTL_0_StreamID_FIELD) >>
                 APS_AST_STREAMID_CTL_0_StreamID_SHIFT);
out:
    return err;
}

SECTION_AST_TEXT error_t
tegra_ast_addr_get_region_stream_id(uint8_t region,
                                    uint8_t *streamID,
                                    uint32_t base)
{
    error_t err = E_SUCCESS;

    if ((base == 0U)
        || (region > MAX_REGION_INDEX)
        || (streamID == NULL)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    err = ast_get_region_stream_id(base, region, streamID);
    if (err != E_SUCCESS) {
        goto out;
    }

out:
    return err;
}

SECTION_AST_TEXT
error_t tegra_ast_get_region_stream_id(uint8_t region,
                                       uint8_t *streamID,
                                       uint8_t instance_mask)
{
    error_t err = E_SUCCESS;
    uint8_t ast_instance = instance_mask & AST_INSTANCE_R5_AND_DMA;
    uint32_t    ast_base;

    if ((ast_instance == AST_INSTANCE_R5_AND_DMA)
        || (ast_instance == 0U)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }


    ast_base = ((ast_instance & AST_INSTANCE_R5) == AST_INSTANCE_R5)
               ? ast_tegra_id[AST_INSTANCE_R5_INDEX]
               : ast_tegra_id[AST_INSTANCE_DMA_INDEX];

    err = tegra_ast_addr_get_region_stream_id(region, streamID, ast_base);

out:
    return err;
}

SECTION_AST_TEXT
static error_t ast_get_region_mapping(uint32_t ast_base, uint8_t region,
                                      struct tegra_ast_region_map *return_region_map)
{
    uint32_t region_base = ast_region_base(ast_base, region);
    uint32_t hi, lo;
    uint64_t mask;
    uint8_t  vmindex;
    error_t  err;

    hi = readl_base_offset(region_base, AST_REG(APS_AST_REGION_0_SLAVE_BASE_HI_0));
    lo = readl_base_offset(region_base, AST_REG(APS_AST_REGION_0_SLAVE_BASE_LO_0));

    if (return_region_map == NULL) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    return_region_map->is_enabled =
                ((lo & APS_AST_REGION_0_SLAVE_BASE_LO_0_Enable_FIELD) == 0x01U);

    lo &= APS_AST_REGION_0_SLAVE_BASE_LO_0_SlvBase_FIELD;
    return_region_map->slave_base = hilo_to_64(hi, lo);

#ifndef AST_REGION_MASK_HAS_MASK
     hi = readl_base_offset(region_base, AST_REG(APS_AST_REGION_0_MASK_HI_0));
     lo = readl_base_offset(region_base, AST_REG(APS_AST_REGION_0_MASK_LO_0))
          & APS_AST_REGION_0_MASK_LO_0_READ_MASK;
     mask = hilo_to_64(hi, lo);
     return_region_map->size = mask;
#else
     hi = readl_base_offset(region_base, AST_REG(APS_AST_REGION_0_MASK_HI_0));
     lo = readl_base_offset(region_base, AST_REG(APS_AST_REGION_0_MASK_LO_0))
          | ~APS_AST_REGION_0_MASK_LO_0_READ_MASK;
     mask = hilo_to_64(hi, lo);
     return_region_map->size = mask + 1U;
#endif

    hi = readl_base_offset(region_base, AST_REG(APS_AST_REGION_0_MASTER_BASE_HI_0));
    lo = readl_base_offset(region_base, AST_REG(APS_AST_REGION_0_MASTER_BASE_LO_0));

    return_region_map->master_base = hilo_to_64(hi, lo);

    vmindex = (uint8_t)(readl_base_offset(region_base, AST_REG(APS_AST_REGION_0_CONTROL_0))
                         & (APS_AST_REGION_0_CONTROL_0_VMIndex_FIELD >>
                         APS_AST_REGION_0_CONTROL_0_VMIndex_SHIFT));

    return_region_map->vmindex = vmindex;
    err = ast_get_region_stream_id(ast_base, region, &return_region_map->stream_id);
out:
    return err;
}

SECTION_AST_TEXT error_t
tegra_ast_addr_get_region_mapping(uint8_t region,
                                  struct tegra_ast_region_map *return_region_map,
                                  uint32_t base)
{
    error_t err = E_SUCCESS;

    if ((base == 0U)
        || (region > MAX_REGION_INDEX)
        || (return_region_map == NULL)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    (void)memset(return_region_map, 0, sizeof(*return_region_map));

    return_region_map->is_phy_region = false;

    err = ast_get_region_mapping(base, region, return_region_map);

    if (err == E_AST_INVALID_PHY_REGION_REQUEST) {
        return_region_map->is_phy_region = true;
        err = E_SUCCESS;
    }

out:
   return err;
}

SECTION_AST_TEXT
error_t tegra_ast_get_region_mapping(uint8_t region,
                                     struct tegra_ast_region_map *return_region_map,
                                     uint8_t instance_mask)
{
    error_t err = E_SUCCESS;
    uint8_t ast_instance = instance_mask & AST_INSTANCE_R5_AND_DMA;
    uint32_t    ast_base;

    if ((ast_instance == AST_INSTANCE_R5_AND_DMA)
        || (ast_instance == 0U)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    ast_base = ((ast_instance & AST_INSTANCE_R5) == AST_INSTANCE_R5)
               ? ast_tegra_id[AST_INSTANCE_R5_INDEX]
               : ast_tegra_id[AST_INSTANCE_DMA_INDEX];

    err = tegra_ast_addr_get_region_mapping(region, return_region_map, ast_base);

    if (err == E_AST_INVALID_PHY_REGION_REQUEST) {
        return_region_map->is_phy_region = true;
        err = E_SUCCESS;
    }

out:
   return err;
}

SECTION_AST_TEXT
iova tegra_ast_map_pointer_to_iova(const struct tegra_ast_region_map *map,
                                   const void *pointer)
{
    return tegra_ast_map_slave_to_iova(map, (uint64_t)(fsp_c_v_ptr_to_uptr(pointer)));
}

SECTION_AST_TEXT
uint64_t tegra_ast_get_local_pointer_value(const struct tegra_ast_region_map *map,
                                           const iova iova_addr)
{
    return tegra_ast_map_iova_to_slave(map, iova_addr);
}

SECTION_AST_TEXT
iova tegra_ast_map_slave_to_iova(const struct tegra_ast_region_map *map,
                                 const uint64_t slave)
{
    uint64_t mask;
    iova     addr = IOVA_NULL;
    uint64_t slave_address_mask = MK_U64_ADDR_CONST(0xFFFFFFFF);
    uint64_t region_size_mask = MK_U64_ADDR_CONST(0xFFF);

    if ((map == NULL) ||
        (map->size == 0U) || ((map->size - 1U) > slave_address_mask) ||
        ((map->size & region_size_mask) != 0U) ||
        ((map->size & (map->size - 1U)) != 0U) ||
        ((slave & ~slave_address_mask) != 0U)) {
        goto out;
    }

#ifndef AST_REGION_MASK_HAS_MASK
    if (((map->slave_base & region_size_mask) != 0U) ||
        ((map->master_base & region_size_mask) != 0U)) {
        goto out;
    }
#else
    if (((map->slave_base & (map->size - 1U)) != 0U) ||
        ((map->master_base & (map->size - 1U)) != 0U)) {
        goto out;
    }
#endif

    mask = map->size - 1ULL;

    if ((slave & ~mask) == map->slave_base) {
        addr = (slave & mask) | map->master_base;
    }
out:
    return addr;
}

SECTION_AST_TEXT
uint64_t tegra_ast_map_iova_to_slave(const struct tegra_ast_region_map *map,
                                     const iova iova_addr)
{
    uint64_t mask;
    uint64_t slave_addr = 0ULL;
    uint64_t slave_address_mask = MK_U64_ADDR_CONST(0xFFFFFFFF);
    uint64_t iova_address_mask = MK_U64_ADDR_CONST(0xFFFFFFFFFF);
    uint64_t region_size_mask = MK_U64_ADDR_CONST(0xFFF);

    if ((map == NULL) ||
        (map->size == 0U) || ((map->size - 1U) > slave_address_mask) ||
        ((map->size & region_size_mask) != 0U) ||
        ((map->size & (map->size - 1U)) != 0U) ||
        ((iova_addr & ~iova_address_mask) != 0U)) {
        goto out;
    }

#ifndef AST_REGION_MASK_HAS_MASK
    if (((map->slave_base & region_size_mask) != 0U) ||
        ((map->master_base & region_size_mask) != 0U)) {
        goto out;
    }
#else
    if (((map->slave_base & (map->size - 1U)) != 0U) ||
        ((map->master_base & (map->size - 1U)) != 0U)) {
        goto out;
    }
#endif

    mask = map->size - 1ULL;

    if ((iova_addr & ~mask) == map->master_base) {
        slave_addr = (iova_addr & mask) | map->slave_base;
    }
out:
    return slave_addr;
}

SECTION_AST_TEXT static error_t
ast_addr_set_default_vmindex(uint32_t base,
                             uint8_t stream_id)
{
    error_t  err = E_SUCCESS;
    uint32_t control;
    bool     already_enabled;
    uint8_t  vmindex;

    err = ast_get_vmindex(base, stream_id, &already_enabled, &vmindex);
    if (err != E_SUCCESS) {
        goto out;
    }
    if (!already_enabled) {
        err = ast_set_streamid(base, vmindex, stream_id);
        if (err != E_SUCCESS){
            goto out;
        }
    }

    control = readl_base_offset(base, APS_AST_CONTROL_0);
    control |= ((uint32_t)(vmindex & APS_AST_CONTROL_0_DefVMIndex_DEFAULT_MASK) <<
                APS_AST_CONTROL_0_DefVMIndex_SHIFT);
    writel_base_offset(control, base, APS_AST_CONTROL_0);

out:
    return err;
}

SECTION_AST_TEXT static error_t
ast_addr_set_default_stream_id(uint8_t stream_id,
                               uint32_t base,
                               bool phy)
{
    error_t  err = E_SUCCESS;
    uint32_t physicalStreamEnable = APS_AST_CONTROL_0_DefPhysical_DEFAULT_MASK <<
                                    APS_AST_CONTROL_0_DefPhysical_SHIFT;
    uint32_t control;

    if (base == 0U) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    if (phy) {
        /* Set DefPhysical bit in the AST_control_register */
        control = readl_base_offset(base, APS_AST_CONTROL_0);

        /*
         * If AST is global locked and physicalStreamEnable is unset,
         * return error
         */
        if (ast_is_global_locked(base)) {
            if ((control & APS_AST_CONTROL_0_DefPhysical_DEFAULT_MASK) == 0U) {
                err = E_AST_GLOBALLY_LOCKED;
                goto out;
            }
        } else {
            control |= physicalStreamEnable;
            writel_base_offset(control, base, APS_AST_CONTROL_0);
            }
    } else {
        err = tegra_ast_addr_add_streamid(stream_id, base);
        if (err != E_SUCCESS) {
            goto out;
        }

        /* Clear DefPhysical bit in the AST_control_register */
        /*
         * Setting VMIndex for default access needs the global lock bit to be
         * unset. Return error if global lock is set
         */
        if (ast_is_global_locked(base)) {
            err = E_AST_GLOBALLY_LOCKED;
            goto out;
        }
        control = readl_base_offset(base, APS_AST_CONTROL_0);
        control &= ~physicalStreamEnable;
        writel_base_offset(control, base, APS_AST_CONTROL_0);
    }

  out:
    return err;
}


SECTION_AST_TEXT error_t
tegra_ast_addr_set_default_stream_id(uint8_t stream_id,
                                     uint32_t base,
                                     bool phy) {
    error_t  err = E_SUCCESS;

    if (base == 0U) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    err = ast_addr_set_default_stream_id(stream_id, base, phy);
    if (err != E_SUCCESS) {
        goto out;
    }

    /* Set DefVMindex */
    err = ast_addr_set_default_vmindex(base, stream_id);

out:
    return err;
}

SECTION_AST_TEXT
error_t tegra_ast_set_default_stream_id(uint8_t stream_id, uint8_t instance_mask,
                                        bool phy) {
    error_t  err = E_SUCCESS;

    if (!ast_instance_valid(instance_mask)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    if ((instance_mask & AST_INSTANCE_R5) != 0U) {
        err = ast_addr_set_default_stream_id(stream_id,
                                             ast_tegra_id[AST_INSTANCE_R5_INDEX],
                                             phy);
        if (err != E_SUCCESS) {
            goto out;
        }
    }

    if ((instance_mask & AST_INSTANCE_DMA) != 0U) {
        err = ast_addr_set_default_stream_id(stream_id,
                                             ast_tegra_id[AST_INSTANCE_DMA_INDEX],
                                             phy);
        if (err != E_SUCCESS) {
            goto out;
        }
    }

        /* Set DefVMindex */
    if ((instance_mask & AST_INSTANCE_R5) != 0U) {
        err = ast_addr_set_default_vmindex(ast_tegra_id[AST_INSTANCE_R5_INDEX],
                                           stream_id);
        if (err != E_SUCCESS) {
            goto out;
        }
    }

    if ((instance_mask & AST_INSTANCE_DMA) != 0U) {
        err = ast_addr_set_default_vmindex(ast_tegra_id[AST_INSTANCE_DMA_INDEX],
                                           stream_id);
        if (err != E_SUCCESS) {
            goto out;
        }
    }

out:
    return err;
}

SECTION_AST_TEXT error_t
tegra_ast_addr_enable_phy_region(uint8_t region,
                                 iova master,
                                 uint64_t slave,
                                 uint64_t size,
                                 uint32_t base)
{
    error_t  err = E_SUCCESS;
    uint64_t slave_address_mask = MK_U64_ADDR_CONST(0xFFFFFFFF);
    uint64_t iova_address_mask = MK_U64_ADDR_CONST(0xFFFFFFFFFF);
    uint64_t region_size_mask = MK_U64_ADDR_CONST(0xFFF);
    uint32_t reg;
    uint32_t region_base;

    if ((region > MAX_REGION_INDEX)
        || ((slave & ~slave_address_mask) != 0U)
        || ((master & ~iova_address_mask) != 0U)
        || (size == 0U)
        || ((size - 1U) > slave_address_mask)
        || ((size & region_size_mask) != 0U)
        || ((size & (size - 1U)) != 0U)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    if (((region_size_mask & slave) != 0UL)
        || ((region_size_mask & master) != 0UL)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    region_base = ast_region_base(base, region);
    reg = readl_base_offset(region_base, AST_REG(APS_AST_REGION_0_CONTROL_0));

    /*
     * Physical field is RWGL protected in region control register.
     * If Physical field is unset and global lock is set, region cannot
     * be enabled with Physical streamid. Return error.
     */
    if (ast_is_global_locked(ast_tegra_id[AST_INSTANCE_R5_INDEX]) &&
        ((reg & APS_AST_REGION_0_CONTROL_0_Physical_FIELD) == 0U)) {
        err = E_AST_GLOBALLY_LOCKED;
        goto out;
    }

    ast_enable_region(base, region,
                      (uint8_t)VMINDEX_PHYSICAL_STREAM_ID,
                      master,
                      slave,
                      size);

out:
    return err;
}

SECTION_AST_TEXT
error_t tegra_ast_enable_phy_region(uint8_t region,
                                    iova master,
                                    uint64_t slave,
                                    uint64_t size,
                                    uint8_t instance_mask)
{
    error_t  err = E_SUCCESS;

    if (!ast_instance_valid(instance_mask)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    if ((instance_mask & AST_INSTANCE_R5) != 0U) {
        err = tegra_ast_addr_enable_phy_region(region, master, slave, size,
                                               ast_tegra_id[AST_INSTANCE_R5_INDEX]);
        if (err != E_SUCCESS) {
            goto out;
        }
    }

    if ((instance_mask & AST_INSTANCE_DMA) != 0U) {
        err = tegra_ast_addr_enable_phy_region(region, master, slave, size,
                                               ast_tegra_id[AST_INSTANCE_DMA_INDEX]);
        if (err != E_SUCCESS) {
            goto out;
        }
    }

out:
    return err;
}

SECTION_AST_TEXT error_t
tegra_ast_addr_enable_region_vmindex(uint8_t region,
                                     iova master,
                                     uint64_t slave,
                                     uint64_t size,
                                     uint32_t base,
                                     uint8_t vmindex)
{
    error_t  err = E_SUCCESS;
    uint64_t slave_address_mask = MK_U64_ADDR_CONST(0xFFFFFFFF);
    uint64_t iova_address_mask = MK_U64_ADDR_CONST(0xFFFFFFFFFF);
    uint64_t region_size_mask = MK_U64_ADDR_CONST(0xFFF);

    if ((region > MAX_REGION_INDEX)
        || (base == 0U)
        || ((slave & ~slave_address_mask) != 0U)
        || ((master & ~iova_address_mask) != 0U)
        || (size == 0U)
        || ((size - 1U) > slave_address_mask)
        || ((size & region_size_mask) != 0U)
        || ((size & (size - 1U)) != 0U)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    if (((region_size_mask & slave) != 0UL)
        || ((region_size_mask & master) != 0UL)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    if(vmindex > VMINDEX_PHYSICAL_STREAM_ID) {
        err = E_AST_INVALID_VMINDEX;
        goto out;
    }

    ast_enable_region(base, region, vmindex, master, slave, size);

out:
    return err;
}

SECTION_AST_TEXT
error_t tegra_ast_enable_region_vmindex(uint8_t region,
                                      iova master,
                                      uint64_t slave,
                                      uint64_t size,
                                      uint8_t instance_mask,
                                      uint8_t vmindex)
{
    error_t  err = E_SUCCESS;

    if (!ast_instance_valid(instance_mask)) {
        err = E_AST_INVALID_INPUT_PARAMETERS;
        goto out;
    }

    if ((instance_mask & AST_INSTANCE_R5) != 0U) {
        err = tegra_ast_addr_enable_region_vmindex(region,
                                                   master,
                                                   slave,
                                                   size,
                                                   ast_tegra_id[AST_INSTANCE_R5_INDEX],
                                                   vmindex);
        if (err != E_SUCCESS) {
            goto out;
        }
    }

    if ((instance_mask & AST_INSTANCE_DMA) != 0U) {
        err = tegra_ast_addr_enable_region_vmindex(region,
                                                   master,
                                                   slave,
                                                   size,
                                                   ast_tegra_id[AST_INSTANCE_DMA_INDEX],
                                                   vmindex);
        if (err != E_SUCCESS) {
            goto out;
        }
    }
out:
    return err;
}

