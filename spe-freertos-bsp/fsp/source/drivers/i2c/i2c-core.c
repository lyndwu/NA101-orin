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
#include <stdbool.h>                      // for true
#include <stdint.h>                       // for uint16_t, uint32_t, uint8_t
#ifndef FSP_DETACH_STRING_H
#include <string.h>                       // for NULL, memcpy, size_t
#endif

/* Early FSP headers */
#include <misc/ct-assert.h>               // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <error/common-errors.h>          // for E_INVALID_PARAM, E_SUCCESS...
#include <misc/attributes.h>              // for UNUSED
#include <misc/macros.h>                  // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <i2c/i2c-errors.h>               // for E_I2C_INVALID_OPS, FSP__I2C...
#include <i2c/i2c-tegra.h>                // for i2c_xfer_msg, tegra_i2c_init
#include <i2c/i2c.h>                      // for i2c_handle, FSP__I2C__I2C_H
#include <soc-common/i2c-dependencies.h>  // for appfw_mutex_acquire, appfw_...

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
CT_ASSERT(FSP__ERROR__COMMON_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__ATTRIBUTES_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__I2C__I2C_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__I2C__I2C_CONFIG_H, "Header file missing or invalid.")
CT_ASSERT(FSP__I2C__I2C_TEGRA_H, "Header file missing or invalid.")
CT_ASSERT(FSP__I2C__I2C_H, "Header file missing or invalid.")
CT_ASSERT(FSP__SOC_COMMON__I2C_DEPENDENCIES_H, "Header file missing or invalid.")

/* Custom Defines */
/* First msg contains the slave address and second contains data to transfer */
#define I2C_REG_XFER_NUM_MSGS       2U
#define I2C_XFER_NUM_MSGS           1U

/* Struct Definitions and Declarations */

/* API Definitions */

#ifdef FSP_I2C_HW_POLLING
error_t i2c_start_hw_polling(const struct i2c_handle *hi2c, uint16_t slave_address,
                           uint8_t reg_address, uint16_t flags, uint16_t poll_mask,
                           uint16_t poll_value, uint16_t period)
{
    error_t ret;

    if ((hi2c == NULL) || (period == 0)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid (%s) params provided, ret - 0x%x\n", __func__,
                    ((hi2c == NULL) ? "hi2c" : "period"), (int32_t)ret);
        goto out;
    }

    ret = tegra_i2c_start_hw_polling(hi2c->hi2c_tegra, slave_address, reg_address,
                                     flags, poll_mask, poll_value, period);

out:
    return ret;
}

error_t i2c_get_hw_poll_data(const struct i2c_handle *hi2c, uint16_t *poll_count,
                           uint16_t *poll_data)
{
    error_t ret;

    if ((hi2c == NULL) || (poll_count != NULL) || (poll_data != NULL)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid (%s) params provided, ret - 0x%x\n", __func__,
                    ((hi2c == NULL) ? "hi2c" :
                        ((poll_count == NULL) ? "poll_data" : "poll_data")),
                    (int32_t)ret);
        goto out;
    }

    ret = tegra_i2c_get_hw_poll_data(hi2c->hi2c_tegra, poll_count, poll_data);

out:
    return ret;
}

error_t i2c_stop_hw_polling(const struct i2c_handle *hi2c)
{
    error_t ret;

    if ((hi2c == NULL)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid hi2c params provided, ret - 0x%x\n", __func__,
                     ret);
        goto out;
    }

    ret = tegra_i2c_stop_hw_polling(hi2c->hi2c_tegra);

out:
    return ret;
}

error_t i2c_get_poll_intr(const struct i2c_handle *hi2c, uint32_t *value)
{
    error_t ret;

    if ((hi2c == NULL)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid hi2c params provided, ret - 0x%x\n", __func__,
                     ret);
        goto out;
    }

    ret = tegra_i2c_get_poll_intr(hi2c->hi2c_tegra, value);

out:
    return ret;
}

error_t i2c_reset_poll_intr(const struct i2c_handle *hi2c, uint32_t value)
{
    error_t ret;

    if ((hi2c == NULL)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid hi2c params provided, ret - 0x%x\n", __func__,
                     ret);
        goto out;
    }

    ret = tegra_i2c_reset_poll_intr(hi2c->hi2c_tegra, value);

out:
    return ret;
}

error_t i2c_poll_ctrl_enable(const struct i2c_handle *hi2c)
{
    error_t ret;

    if ((hi2c == NULL)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid hi2c params provided, ret - 0x%x\n", __func__,
                     ret);
        goto out;
    }

    ret = tegra_i2c_poll_ctrl_enable(hi2c->hi2c_tegra);

out:
    return ret;
}
#endif

#ifndef FSP_DETACH_STRING_H
error_t i2c_reg_write_data(const struct i2c_handle *hi2c, uint16_t slave_address,
                           uint8_t reg_address, uint16_t flags, uint8_t const *pdata,
                           uint16_t num_data, uint32_t timeout)
{
    struct i2c_xfer_msg msg;
    error_t ret;
    uint8_t data[I2C_PKT_XFER_MAX_BYTES];

    data[0] = reg_address;

    if ((hi2c == NULL) || (pdata == NULL) || (num_data == 0U)
            || (num_data > (I2C_PKT_XFER_MAX_BYTES - 1U))) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid (%s) params provided, ret - 0x%x\n", __func__,
                    ((hi2c == NULL) ? "hi2c" :
                        ((pdata == NULL) ? "pdata" : "num_data")), (int32_t)ret);
        goto out;
    }

    UNUSED((memcpy(&data[1], pdata, (size_t)num_data)));
    msg.dev_addr = slave_address;
    msg.pwbuf = data;
    msg.buf_len = num_data + 1U;
    msg.xfer_flags = flags;

    ret = i2c_do_transfer(hi2c, &msg, I2C_XFER_NUM_MSGS, timeout);

out:
    return ret;
}
#endif

error_t i2c_reg_read_data(const struct i2c_handle *hi2c, uint16_t slave_address,
                          uint8_t reg_address, uint16_t flags, uint8_t *pdata,
                          uint16_t num_data, uint32_t timeout)
{
    struct i2c_xfer_msg m[I2C_REG_XFER_NUM_MSGS];
    error_t ret;

    if ((hi2c == NULL) || (pdata == NULL) || (num_data == 0ULL)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid (%s) params provided, ret - 0x%x\n", __func__,
                    ((hi2c == NULL) ? "hi2c" :
                        ((pdata == NULL) ? "pdata" : "num_data")), (int32_t)ret);
        goto out;
    }

    m[0].dev_addr = slave_address;
    m[0].pwbuf = &reg_address;
    m[0].buf_len = 1U;
    m[0].xfer_flags = flags;

    m[1].dev_addr = slave_address;
    m[1].prbuf = pdata;
    m[1].buf_len = num_data;
    m[1].xfer_flags = flags;
    m[1].xfer_flags |= (uint16_t)I2C_XFER_FLAG_RD;

    ret = i2c_do_transfer(hi2c, m, I2C_REG_XFER_NUM_MSGS, timeout);

out:
    return ret;
}

error_t i2c_send_data(const struct i2c_handle *hi2c, uint16_t slave_address,
                      uint16_t flags, const uint8_t *pdata, uint32_t num_data,
                      uint32_t timeout)
{
    struct i2c_xfer_msg m;
    error_t ret;

    if ((hi2c == NULL) || (pdata == NULL) || (num_data == 0U)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid (%s) params provided, ret - 0x%x\n", __func__,
                    ((hi2c == NULL) ? "hi2c" :
                        ((pdata == NULL) ? "pdata" : "num_data")), (int32_t)ret);
        goto out;
    }

    m.dev_addr = slave_address;
    m.pwbuf = pdata;
    m.buf_len = (uint16_t)num_data;
    m.xfer_flags = flags;

    ret = i2c_do_transfer(hi2c, &m, I2C_XFER_NUM_MSGS, timeout);

out:
    return ret;
}

error_t i2c_receive_data(const struct i2c_handle *hi2c, uint16_t slave_address,
                         uint16_t flags, uint8_t *pdata, uint32_t num_data,
                         uint32_t timeout)
{
    struct i2c_xfer_msg m;
    error_t ret;

    if ((hi2c == NULL) || (pdata == NULL) || (num_data == 0U)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid (%s) params provided, ret - 0x%x\n", __func__,
                    ((hi2c == NULL) ? "hi2c" :
                        ((pdata == NULL) ? "pdata" : "num_data")), (int32_t)ret);
        goto out;
    }

    m.dev_addr = slave_address;
    m.prbuf = pdata;
    m.buf_len = (uint16_t)num_data;
    m.xfer_flags = flags;
    m.xfer_flags |= (uint16_t)I2C_XFER_FLAG_RD;

    ret = i2c_do_transfer(hi2c, &m, I2C_XFER_NUM_MSGS, timeout);

out:
    return ret;
}

error_t i2c_do_transfer(const struct i2c_handle *hi2c,
                        struct i2c_xfer_msg *msgs,
                        uint32_t num_msgs, uint32_t timeout)
{
    error_t ret;
    error_t tmp;
    uint32_t i;

    if ((hi2c == NULL) || (msgs == NULL) || (num_msgs == 0UL)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid (%s) params provided, ret - 0x%x\n", __func__,
                    ((hi2c == NULL) ? "hi2c" :
                        ((msgs == NULL) ? "msgs" : "num_data")), (int32_t)ret);
        goto out;
    }

    for (i = 0U; i < num_msgs; i++) {
        if (msgs[i].buf_len == 0U){
            ret = E_INVALID_PARAM;
            i2c_pr_error("%s: invalid msg[%lu].buf_len, ret - 0x%x\n", __func__,
                            i, (int32_t)ret);
            goto out;
        }
    }

    ret = appfw_mutex_acquire(hi2c->ctrl_id, timeout);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to acquire mutex, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    ret = tegra_i2c_xfer(hi2c->hi2c_tegra, msgs, num_msgs, timeout);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: tegra_i2c_xfer failed!, ret - 0x%x\n", __func__,
                        (int32_t)ret);
    }

    tmp = appfw_mutex_release(hi2c->ctrl_id);
    if (ret == E_SUCCESS) {
        if (tmp != E_SUCCESS) {
            ret = tmp;
            i2c_pr_error("%s: failed to release mutex, ret - 0x%x\n", __func__,
                            (int32_t)ret);
        }
    }

out:
    return ret;
}

error_t i2c_get_bus_state(const struct i2c_handle *hi2c, uint32_t *state)
{
    error_t ret = E_SUCCESS;

    if ((hi2c == NULL) || (state == NULL)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid (%s) params provided, ret - 0x%x\n", __func__,
                    ((hi2c == NULL) ? "hi2c" : "state"), (int32_t)ret);
        goto out;
    }

    ret = tegra_i2c_get_bus_state(hi2c->hi2c_tegra, state);

out:
    return ret;
}

error_t i2c_suspend(const struct i2c_handle *hi2c)
{
    error_t ret;

    if (hi2c == NULL) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid hi2c params provided, ret - 0x%x\n", __func__,
                    (int32_t)ret);
        goto out;
    }

    ret = tegra_i2c_suspend(hi2c->hi2c_tegra);

out:
    return ret;
}

error_t i2c_resume(const struct i2c_handle *hi2c)
{
    error_t ret;

    if (hi2c == NULL) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid hi2c params provided, ret - 0x%x\n", __func__,
                    (int32_t)ret);
        goto out;
    }

    ret = tegra_i2c_resume(hi2c->hi2c_tegra);

out:
    return ret;
}

error_t i2c_controller_pre_init(uint32_t ctrl_id, struct i2c_handle *hi2c)
{
    error_t ret;
    const struct i2c_config_data *pi2c_config;

    if (ctrl_id > I2C_MAX_CTRLS) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid ctrl_id - %lu, allowed MAX - %u, ret - 0x%x\n",
                        __func__, ctrl_id, I2C_MAX_CTRLS, (int32_t)ret);
        goto out;
    }

    if (hi2c != NULL) {
        if (hi2c->enabled) {
            i2c_pr_debug("%s: i2c controller already enabled\n", __func__);
            ret = E_SUCCESS;
            goto out;
        }
    } else {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: hi2c not declared, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

#ifdef I2C_CUSTOM_PORT_INIT
    ret = appfw_port_init(ctrl_id);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: appfw_port_init failed, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }
#else
    ret = appfw_mutex_create(ctrl_id);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to acquire mutex, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }
#endif

    pi2c_config = i2c_get_config_data(ctrl_id);
    if (pi2c_config == NULL) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid pi2c_config\n", __func__);
        goto out;
    }

    if ((pi2c_config->ctrl_clk_rate < I2C_CLK_RATE_SM) ||
            (pi2c_config->bus_clk_rate < I2C_CLK_RATE_SM)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid bus_clk_rate(%u)/ctrl_clk_rate(%u),"
                        " ret - 0x%x\n", __func__, pi2c_config->ctrl_clk_rate,
                        pi2c_config->bus_clk_rate, (int32_t)ret);
        goto out;
    }

    hi2c->hi2c_tegra = i2c_get_tegra_handle(ctrl_id);
    if (hi2c->hi2c_tegra == NULL) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: hi2c->hi2c_tegra not declared, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    ret = tegra_i2c_pre_init(ctrl_id, hi2c->hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: tegra_i2c_pre_init failed, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    hi2c->pre_init_done = true;

out:
    return ret;
}

error_t i2c_controller_init(uint32_t ctrl_id, struct i2c_handle *hi2c)
{
    error_t ret;

    if (ctrl_id > I2C_MAX_CTRLS) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid ctrl_id - %lu, allowed MAX - %u, ret - 0x%x\n",
                        __func__, ctrl_id, I2C_MAX_CTRLS, (int32_t)ret);
        goto out;
    }

    if (hi2c != NULL) {
        if (hi2c->enabled) {
            i2c_pr_debug("%s: i2c controller already enabled\n", __func__);
            ret = E_SUCCESS;
            goto out;
        }
    } else {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: hi2c not declared, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    if (!hi2c->pre_init_done) {
        ret = i2c_controller_pre_init(ctrl_id, hi2c);
        if (ret != E_SUCCESS) {
            i2c_pr_error("%s: i2c_controller_pre_init failed, ret - 0x%x\n",
                            __func__, (int32_t)ret);
            goto out;
        }
    }

    ret = tegra_i2c_init(ctrl_id, hi2c->hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: tegra_i2c_init failed, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    i2c_pr_info("%s: i2c controller init success\n", __func__);
    hi2c->ctrl_id = ctrl_id;
    hi2c->enabled = true;
out:
    return ret;
}
