/*
 * SPDX-FileCopyrightText: Copyright (c) 2019-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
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
#include <stdbool.h>                      // for false, true, bool
#include <stddef.h>                       // for NULL
#include <stdint.h>                       // for uint32_t, uint8_t, UINT32_C

/* Early FSP headers */
#include <misc/ct-assert.h>               // for CT_ASSERT

/* Hardware headers */
#include <soc-common/hw-const.h>
#include <ari2c.h>                        // for I2C_I2C_INTERFACE_TIMING_0_...

/* Late FSP headers */
#include <error/common-errors.h>          // for E_SUCCESS, E_INVALID_PARAM,...
#include <misc/attributes.h>              // for UNUSED
#include <misc/macros.h>                  // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD
#include <misc/nvrm_drf.h>                // for NV_FLD_SET_DRF_NUM, NV_DRF_NUM
#include <reg-access/reg-access.h>        // for readl, readl_base_offset

/* Module-specific FSP headers */
#include <i2c/i2c-config.h>               // for i2c_config_data, tegra_i2c_prod
#include <i2c/i2c-errors.h>               // for E_I2C_IO, E_I2C_ARB_LOST
#include <i2c/i2c-tegra.h>                // for i2c_tegra_handle, i2c_xfer_msg
#include <i2c/i2c.h>                      // for I2C_BUS_BUSY, I2C_SCL_BUSY
#include <processor/i2c-tegra-hw.h>       // for i2c_hw_handle, i2c_get_hw_h...
#include <soc-common/i2c-defs.h>          // for I2C_TX_FIFO, I2C_FIFO_CONTROL
#include <soc-common/i2c-dependencies.h>  // for appfw_udelay, appfw_timer_c...
#ifdef I2C_ASYNC_XFER
#include <i2c/i2c-tegra-async.h>          // for tegra_i2c_acquire, tegra_i2...
#endif

/** @file i2c-tegra.c */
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
CT_ASSERT(FSP__ERROR__COMMON_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__ATTRIBUTES_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__NVRM_DRF_H, "Header file missing or invalid.")
CT_ASSERT(FSP__REG_ACCESS__REG_ACCESS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__I2C__I2C_CONFIG_H, "Header file missing or invalid.")
CT_ASSERT(FSP__I2C__I2C_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__I2C__I2C_TEGRA_H, "Header file missing or invalid.")
CT_ASSERT(FSP__I2C__I2C_H, "Header file missing or invalid.")
CT_ASSERT(FSP__PROCESSOR__I2C_TEGRA_HW_H, "Header file missing or invalid.")
CT_ASSERT(FSP__SOC_COMMON__I2C_DEFS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__SOC_COMMON__I2C_DEPENDENCIES_H, "Header file missing or invalid.")
#ifdef I2C_ASYNC_XFER
CT_ASSERT(FSP__I2C__I2C_TEGRA_ASYNC_H, "Header file missing or invalid.")
#endif
#endif

/* Custom Defines */
/* Common apis need to be exposed to i2c-tegra-async.c */
#ifdef I2C_ASYNC_XFER
#define SUPPORT_APIS(x) x
#else
#define SUPPORT_APIS(x) static x
#endif

/**
 * @defgroup I2C_INTERNAL_MACROS Macros internal to tegra i2c driver
 * @{
 */
/** Convert Bytes to Words */
#define CONV_TO_WORD_CEIL(x)            ((((x) % 4U) != 0U) ? \
                                            (((x) / 4U) + 1U) : ((x) / 4U))

/** Convert Seconds to Micro Seconds */
#define I2C_SECONDS_TO_US               1000000ULL
/** Register read polling delay in Micro Seconds */
#define I2C_REG_POLL_DELAY_US           1U
/** Register read polling timeout in Micro Seconds */
#define I2C_REG_POLL_TIMEOUT_US         (2U * 1000U)
/** Delay between CLK assert and Deassert */
#define RESET_DELAY                     5U
/** Bit field for stopping the transfer after current message */
#define MSG_END_STOP                    0U
/** Bit field to send repeated start after current message is transferred */
#define MSG_END_REPEAT_START            1U
/** Bit field to continue transfer without repeated start */
#define MSG_END_CONTINUE                2U
/**
 * Magic value written to transfer return state variable before starting a
 * transaction
 * */
#define TEGRA_I2C_ISR_RET_MAGIC         0xBABA
/** msg is a read operation */
#define msg_is_read(msg) (((uint32_t)(msg)->xfer_flags & I2C_XFER_FLAG_RD) != 0U)
/** msg does not use repeated start for the transfer */
#define msg_nostart(msg) (((uint32_t)(msg)->xfer_flags & I2C_XFER_FLAG_NOSTART) != 0U)
/** msg continues without ACK from slave */
#define msg_ignore_nak(msg) (((uint32_t)(msg)->xfer_flags & I2C_XFER_FLAG_IGNORE_NAK) != 0U)
#define MASKED_REG_READ(x, mask) ((readl(x)) & (mask))

/** @} */

/* API definitions */
/** @defgroup I2C_TEGRA_INTERNAL_APIS Internal Static APIs */
/**
 * @brief Return the remaining timeout in microseconds.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] timeout   Timeout value which should not exceed.
 * @param[in] start     Timer value at the beginning of the transfer.
 * @retval <value > 0>  Timeout remaining.
 * @retval 0            Timeout reached/exceeded.0
 */
static uint32_t tegra_i2c_timeout_remaining(uint32_t timeout, uint64_t start)
{
    uint64_t timer_elapsed = 0ULL;
    uint32_t ret = 0U;

    timer_elapsed = appfw_timer_cur_us() - start;
    if (timer_elapsed <= (uint64_t)timeout) {
        ret = timeout - ((uint32_t)timer_elapsed);
    }

    return ret;
}

/**
 * @brief Read from an I2C controller specific register.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_hw   i2c_hw_handle structure corresponding to the controller.
 * @param[in] reg       Offset of the register to be read.
 * @retval 32-bit_ret   Value read from the register.
 */
static uint32_t tegra_i2c_readl(const struct i2c_hw_handle *hi2c_hw,
            uint32_t reg)
{
    return readl_base_offset(hi2c_hw->base, reg);
}

/**
 * @brief Write to an I2C controller specific register.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_hw   i2c_hw_handle structure corresponding to the controller.
 * @param[in] val       value to be written to the register.
 * @param[in] reg       Offset of the register to be read.
 */
static void tegra_i2c_writel(const struct i2c_hw_handle *hi2c_hw, uint32_t val,
            uint32_t reg)
{
    writel_base_offset(val, hi2c_hw->base, reg);
}

/**
 * @brief Mask specific interrupt bits in the Interrupt mask register.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_hw   i2c_hw_handle structure corresponding to the controller.
 * @param[in] mask      mask value to be written.
 */
static void tegra_i2c_mask_irq(const struct i2c_hw_handle *hi2c_hw, uint32_t mask)
{
    uint32_t int_mask = tegra_i2c_readl(hi2c_hw, I2C_INTERRUPT_MASK_REGISTER_0);

    int_mask &= ~mask;
    tegra_i2c_writel(hi2c_hw, int_mask, I2C_INTERRUPT_MASK_REGISTER_0);
}

/**
 * @brief Unmask specific interrupt bits in the Interrupt mask register.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_hw   i2c_hw_handle structure corresponding to the controller.
 * @param[in] mask      mask value to be written.
 */
static void tegra_i2c_unmask_irq(const struct i2c_hw_handle *hi2c_hw, uint32_t mask)
{
    uint32_t int_mask = tegra_i2c_readl(hi2c_hw, I2C_INTERRUPT_MASK_REGISTER_0);

    int_mask |= mask;
    tegra_i2c_writel(hi2c_hw, int_mask, I2C_INTERRUPT_MASK_REGISTER_0);
}

/**
 * @brief Set/Clear specific bits from a register value.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_hw   i2c_hw_handle structure corresponding to the controller.
 * @param[in] reg       Offset of the register to be read.
 * @param[in] clr       Bits to be cleared.
 * @param[in] set       Bits to be set.
 */
static void tegra_i2c_modifyl(const struct i2c_hw_handle *hi2c_hw, uint32_t reg,
             uint32_t clr, uint32_t set)
{
    uint32_t value = readl_base_offset(hi2c_hw->base, reg);
    value &= ~clr;
    value |= set;
    writel_base_offset(value, hi2c_hw->base, reg);
}

/**
 * @brief Poll a specific register address for a value.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] address   address of the register to be read.
 * @param[in] mask      mask for the register value.
 * @param[in] value     Expected value.
 * @param[in] timeout   Timeout for polling.
 * @retval E_SUCCESS    Expected value read from the register.
 * @retval E_FAULT      Expected value not read from the register.
 */
static error_t tegra_i2c_poll_reg(const uint32_t address, const uint32_t mask,
                const uint32_t value, uint32_t timeout)
{
    error_t ret = E_FAULT;
    uint64_t timer_start;
    uint64_t timer_cur;

    timer_start = appfw_timer_cur_us();
    do {
        if (MASKED_REG_READ(address, mask) == value) {
            ret = E_SUCCESS;
            break;
        }
        /*
         * NOTE: no yield in interrupt state
         * 10 times polled in the given timeout in non-interrupt mode.
         */
        appfw_udelay(I2C_REG_POLL_DELAY_US);
        timer_cur = appfw_timer_cur_us();
    } while ((timer_cur - timer_start) < timeout);

    if (ret != E_SUCCESS) {
        if (MASKED_REG_READ(address, mask) == value) {
            ret = E_SUCCESS;
        }
    }

    return ret;
}

/**
 * @brief Apply prod settings corresponding to mode of operation.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 */
static void tegra_i2c_apply_prod(const struct i2c_tegra_handle *hi2c_tegra)
{
    struct tegra_i2c_prod const *prod = &hi2c_tegra->pi2c_config->prod_data;
    uint32_t val;

    val = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_I2C_INTERFACE_TIMING_0_0);
    if ((prod->tlow != 0U) && (prod->tlow <= MK_U32_CONST(UINT8_MAX))) {
        val = NV_FLD_SET_DRF_NUM(I2C, I2C_INTERFACE_TIMING_0, TLOW,
                                    prod->tlow, val);
    }
    if ((prod->thigh != 0U) && (prod->thigh <= MK_U32_CONST(UINT8_MAX))) {
        val = NV_FLD_SET_DRF_NUM(I2C, I2C_INTERFACE_TIMING_0, THIGH,
                                    prod->thigh, val);
    }
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, val, I2C_I2C_INTERFACE_TIMING_0_0);

    val = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_I2C_INTERFACE_TIMING_1_0);
    if ((prod->tsu_sta != 0U) && (prod->tsu_sta <= MK_U32_CONST(UINT8_MAX))) {
        val = NV_FLD_SET_DRF_NUM(I2C, I2C_INTERFACE_TIMING_1, TSU_STA,
                                    prod->tsu_sta, val);
    }
    if ((prod->thd_sta != 0U) && (prod->thd_sta <= MK_U32_CONST(UINT8_MAX))) {
        val = NV_FLD_SET_DRF_NUM(I2C, I2C_INTERFACE_TIMING_1, THD_STA,
                                    prod->thd_sta, val);
    }
    if ((prod->tsu_sto != 0U) && (prod->tsu_sto <= MK_U32_CONST(UINT8_MAX))) {
        val = NV_FLD_SET_DRF_NUM(I2C, I2C_INTERFACE_TIMING_1, TSU_STO,
                                    prod->tsu_sto, val);
    }
    if ((prod->tbuf != 0U) && (prod->tbuf <= MK_U32_CONST(UINT8_MAX))) {
        val = NV_FLD_SET_DRF_NUM(I2C, I2C_INTERFACE_TIMING_1, TBUF,
                                    prod->tbuf, val);
    }
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, val, I2C_I2C_INTERFACE_TIMING_1_0);

    /* following registers are only in >t194 */
    val = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_I2C_INTERFACE_TIMING_2_0);
    if ((prod->thd_dat != 0U) && (prod->thd_dat <= MK_U32_CONST(UINT8_MAX))) {
        val = NV_FLD_SET_DRF_NUM(I2C, I2C_INTERFACE_TIMING_2, THD_DAT,
                                    prod->thd_dat, val);
    }
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, val, I2C_I2C_INTERFACE_TIMING_2_0);

    val = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_I2C_MSTR_DATA_CAPTURE_TIMING_0);
    if ((prod->mstr_tcapture != 0U) && (prod->mstr_tcapture <= MK_U32_CONST(UINT16_MAX))) {
        val = NV_FLD_SET_DRF_NUM(I2C, I2C_MSTR_DATA_CAPTURE_TIMING, TCAPTURE_DAT,
                                    prod->mstr_tcapture, val);
    }
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, val, I2C_I2C_MSTR_DATA_CAPTURE_TIMING_0);

    val = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_I2C_SLV_DATA_CAPTURE_TIMING_0);
    if ((prod->slv_tcapture != 0U) && (prod->slv_tcapture <= MK_U32_CONST(UINT16_MAX))) {
        val = NV_FLD_SET_DRF_NUM(I2C, I2C_SLV_DATA_CAPTURE_TIMING, TCAPTURE_DAT,
                                    prod->slv_tcapture, val);
    }
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, val, I2C_I2C_SLV_DATA_CAPTURE_TIMING_0);

#if defined(I2C_PROD_DT) && defined(TEGRA_SOC_T264)
    val = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_I2C_FAIRNESS_ARBITRATION_0);
    if ((prod->fairness_arbitration != 0U) && (prod->fairness_arbitration <= UINT8_MAX)) {
        val = NV_FLD_SET_DRF_NUM(I2C, I2C_FAIRNESS_ARBITRATION, TIDLE_WINDOW,
                                prod->fairness_arbitration, val);
    }
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, val, I2C_I2C_FAIRNESS_ARBITRATION_0);
#endif
}

/**
 * @brief Configure the clock rate specified in the port layer.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 * @retval appfw_*_returns  return value from port layer apis.
 * @retval E_INVALID_PARAM  Invalid configuration parameters.
 */
#ifdef I2C_PROD_DT
static error_t tegra_i2c_clock_conf(const struct i2c_tegra_handle *hi2c_tegra)
{
    uint32_t clk_divider;
    const struct i2c_config_data *pi2c_config = hi2c_tegra->pi2c_config;
    const struct i2c_hw_handle *hi2c_hw = hi2c_tegra->hi2c_hw;

    clk_divider = pi2c_config->prod_data.clk_divider;

    if (pi2c_config->bus_clk_rate <= I2C_CLK_RATE_FMPLUS) {
        clk_divider <<= I2C_CLK_DIVISOR_STD_FAST_MODE_SHIFT;
    }

    tegra_i2c_modifyl(hi2c_hw, I2C_CLK_DIVISOR, I2C_CLK_DIVISOR_STD_FAST_MASK,
                            clk_divider);

    tegra_i2c_writel(hi2c_hw, I2C_MST_CORE_CLKEN_OVR, I2C_CLKEN_OVERRIDE);

    return E_SUCCESS;
}
#else
static error_t tegra_i2c_clock_conf(const struct i2c_tegra_handle *hi2c_tegra)
{
    int64_t  ret;
    uint64_t val = 0U;
    uint64_t t_val;
    uint32_t clk_divider, x;
    uint32_t tlow, thigh, reg;
    const struct i2c_config_data *pi2c_config = hi2c_tegra->pi2c_config;
    const struct i2c_hw_handle *hi2c_hw = hi2c_tegra->hi2c_hw;

    ret = appfw_configure_ctrl_clk_rate(hi2c_hw->ctrl_id);
    if (ret < 0) {
        i2c_pr_error("%s: failed to configure requested clock rate, ret - %x\n",
                        __func__, (int32_t)ret);
        goto out;
    }
    val = (uint64_t)ret;

    /* Read tlow and thigh from hardware */
    reg = tegra_i2c_readl(hi2c_hw, I2C_I2C_INTERFACE_TIMING_0_0);
    tlow = NV_DRF_VAL(I2C, I2C_INTERFACE_TIMING_0, TLOW, reg);
    thigh = NV_DRF_VAL(I2C, I2C_INTERFACE_TIMING_0, THIGH, reg);

    /*
     * w.r.t T186_I2C_IAS 11.1.1
     * bus_clk_rate = (source_clk) / (Tlow+Thigh+x)*(N+1)
     * if N > 3 then x = 2
     * if N <=3 then x = 3
     * Solve for N, x with above eq
     * if N > 3
     * => N+1 > 4
     * => (source_clk) / (bus_clk_rate) > 4(Tlow+Thigh)+8
     * If above exp is true => x = 2 and N can be calculated.
     * Similarly for N <= 3
     */
    x = ((val / pi2c_config->bus_clk_rate) > ((4U * (tlow + thigh)) + 8U))
        ? 2U : 3U;

    /*
     * clk_divider value is rounded up so that we do not
     * exceed the bus_clk_rate value
     */
    t_val = (val /
                (((uint64_t)tlow + thigh + x) *
                (uint64_t)pi2c_config->bus_clk_rate));
    if (t_val > UINT32_MAX) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid t_val param\n", __func__);
        goto out;
    }
    clk_divider = (uint32_t)t_val;
    if ((val % (((uint64_t)tlow + thigh + x) *
                (uint64_t)pi2c_config->bus_clk_rate)) != 0U) {
        if (clk_divider != UINT32_MAX) {
            clk_divider++;
        }
    }

    /*
     clk divisor is n+1 divisor, write n to the I2C_CLK_DIVISOR
     register, hw increments it by 1.
    */
    if (clk_divider != 0U) {
        clk_divider--;
    }

    if (pi2c_config->bus_clk_rate <= I2C_CLK_RATE_FMPLUS) {
        clk_divider <<= I2C_CLK_DIVISOR_STD_FAST_MODE_SHIFT;
    }

    tegra_i2c_modifyl(hi2c_hw, I2C_CLK_DIVISOR, I2C_CLK_DIVISOR_STD_FAST_MASK,
                            clk_divider);

    tegra_i2c_writel(hi2c_hw, I2C_MST_CORE_CLKEN_OVR, I2C_CLKEN_OVERRIDE);

out:
    if (ret >= 0) {
        ret = E_SUCCESS;
    }

    return (error_t)ret;
}
#endif

/**
 * @brief Flush I2C Controller specific FIFOs.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_hw   i2c_hw_handle structure corresponding to the controller.
 * @retval carry_return returns value returned from tegra_i2c_poll_reg().
 */
static error_t tegra_i2c_flush_fifos(const struct i2c_hw_handle *hi2c_hw)
{
    error_t err;

    tegra_i2c_modifyl(hi2c_hw, I2C_FIFO_CONTROL, 0U,
             I2C_FIFO_CONTROL_TX_FLUSH | I2C_FIFO_CONTROL_RX_FLUSH);

    err = tegra_i2c_poll_reg(hi2c_hw->base + I2C_FIFO_CONTROL,
            I2C_FIFO_CONTROL_TX_FLUSH | I2C_FIFO_CONTROL_RX_FLUSH,
            0U, I2C_REG_POLL_TIMEOUT_US);
    if (err != E_SUCCESS) {
    }

    return err;
}

/**
 * @brief Load controller specific configuration.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_hw   i2c_hw_handle structure corresponding to the controller.
 * @retval carry_return returns value returned from tegra_i2c_poll_reg().
 */
static error_t tegra_i2c_config_load(const struct i2c_hw_handle *hi2c_hw)
{
    error_t err;
    uint32_t val;

    val = NV_DRF_NUM(I2C, I2C_CONFIG_LOAD, MSTR_CONFIG_LOAD, 1U);
    tegra_i2c_writel(hi2c_hw, val, I2C_I2C_CONFIG_LOAD_0);

    /** I2C IAS section 7.1.1.5:
     *
     * SW has to wait until these bits are auto-cleared before
     * going for any further programming. The wait time is not
     * more than 100ns for apb_clk = 100MHz and i2c_clk =
     * 100MHz. And at apb_clk = 20MHz and i2c_clk = 20MHz, it is
     * not more than 500ns time.
     */
    err = tegra_i2c_poll_reg(hi2c_hw->base + I2C_I2C_CONFIG_LOAD_0,
            I2C_I2C_CONFIG_LOAD_0_MSTR_CONFIG_LOAD_FIELD, 0U, I2C_REG_POLL_TIMEOUT_US);
    if (err != E_SUCCESS) {
    }

    return err;
}

/**
 * @brief Issue controller soft reset.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_hw   i2c_hw_handle structure corresponding to the controller.
 */
static void tegra_i2c_master_reset(const struct i2c_hw_handle *hi2c_hw)
{
    tegra_i2c_modifyl(hi2c_hw, I2C_MSTR_RESET, 0U, I2C_MSTR_SOFT_RESET);
    appfw_udelay(2);
    tegra_i2c_modifyl(hi2c_hw, I2C_MSTR_RESET, I2C_MSTR_SOFT_RESET, 0);
    appfw_udelay(2);
}

/**
 * @brief Copy data from RX FIFO to caller msg buffer.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_tegra       i2c_tegra_handle corresponding to the controller.
 * @param[in] msg              pointer to message contents.
 * @retval E_SUCCESS           data transferred to buffer from RX FIFO.
 * @retval E_I2C_RX_FIFO_ERROR buffer length and RX FIFO data length mismatch.
 */
static error_t tegra_i2c_read_rx_msg(struct i2c_tegra_handle *hi2c_tegra,
                                      const struct i2c_xfer_msg *msg)
{
    error_t ret = E_SUCCESS;
    uint32_t i = 0U;
    uint32_t cnt;
    uint32_t val;
    uint32_t rx_index = hi2c_tegra->rx_index;

    /* check that RX fifo has (at least) expected amount of data */
    val = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_MST_FIFO_STATUS_0);
    cnt = NV_DRF_VAL(I2C, MST_FIFO_STATUS, RX_FIFO_FULL_CNT, val);

    cnt = min(cnt, CONV_TO_WORD_CEIL(hi2c_tegra->bytes_to_xfer));

    /* Stop when required number of (4 words) are read */
    while (i < cnt) {
        val = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_I2C_RX_FIFO_0);

        if (rx_index < msg->buf_len) {
            msg->prbuf[rx_index] = (uint8_t)(val & 0xffU);
            ++rx_index;
        }
        if (rx_index < msg->buf_len) {
            msg->prbuf[rx_index] = (uint8_t)((val >> 8U) & 0xffU);
            ++rx_index;
        }
        if (rx_index < msg->buf_len) {
            msg->prbuf[rx_index] = (uint8_t)((val >> 16U) & 0xffU);
            ++rx_index;
        }
        if (rx_index < msg->buf_len) {
            msg->prbuf[rx_index] = (uint8_t)((val >> 24U) & 0xffU);
            ++rx_index;
        }
        ++i;
    }

    hi2c_tegra->rx_index = rx_index;
    if (rx_index > msg->buf_len) {
        ret = E_I2C_RX_FIFO_ERROR;
        i2c_pr_error("%s: failed to read index %lu, buf_len - %hu, ret - 0x%x\n",
                __func__, rx_index, msg->buf_len, (int32_t)ret);
    } else {
        hi2c_tegra->bytes_to_xfer = msg->buf_len - rx_index;
    }

    return ret;
}

/**
 * @brief Create and send packet header for the message being transferred.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_tegra       i2c_tegra_handle corresponding to the controller.
 * @param[in] xfer_msg         pointer to message contents.
 * @param[in] msg_end          message end configuration<br>
 *                              MSG_END_STOP, MSG_END_REPEAT_START, MSG_END_CONTINUE
 * @retval E_SUCCESS           data transferred to buffer from RX FIFO.
 * @retval E_I2C_RX_FIFO_ERROR buffer length and RX FIFO data length mismatch.
 */
static void tegra_i2c_send_packet_hdr(const struct i2c_tegra_handle *hi2c_tegra,
                 const struct i2c_xfer_msg *xfer_msg,
                 uint32_t msg_end)
{
    uint32_t xfer_packet_header;
    uint32_t xfer_payload_size;
    uint32_t xfer_io_header;

    xfer_packet_header =
        PACKET_HEADER0_PROTOCOL_I2C
        | (hi2c_tegra->hi2c_hw->ctrl_id << PACKET_HEADER0_CONT_ID_SHIFT)
        | (1UL << PACKET_HEADER0_PACKET_ID_SHIFT);

    xfer_payload_size = xfer_msg->buf_len - 1UL;

    xfer_io_header = I2C_HEADER_IE;
    xfer_io_header |=
        ((msg_end == MSG_END_CONTINUE) ?
          I2C_HEADER_CONTINUE_XFER :
          ((msg_end == MSG_END_REPEAT_START) ?
            I2C_HEADER_REPEAT_START : 0U));

    xfer_io_header |=
        (((xfer_msg->xfer_flags & I2C_XFER_FLAG_TEN) != 0U) ?
          (uint32_t)(xfer_msg->dev_addr | I2C_HEADER_10BIT_ADDR) :
          ((uint32_t)xfer_msg->dev_addr << I2C_HEADER_SLAVE_ADDR_SHIFT));

    xfer_io_header |=
        ((msg_ignore_nak(xfer_msg)) ? I2C_HEADER_CONT_ON_NAK : 0U);

    xfer_io_header |=
        ((msg_is_read(xfer_msg)) ? I2C_HEADER_READ : 0U);

    xfer_io_header |=
        ((hi2c_tegra->pi2c_config->bus_clk_rate == I2C_CLK_RATE_HS)
            ? (I2C_HEADER_HIGHSPEED_MODE |
                ((uint32_t)(hi2c_tegra->pi2c_config->hs_master_code & 0x7U)
                << I2C_HEADER_MASTER_ADDR_SHIFT))
            : 0U);

    tegra_i2c_writel(hi2c_tegra->hi2c_hw, xfer_packet_header, I2C_TX_FIFO);
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, xfer_payload_size, I2C_TX_FIFO);
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, xfer_io_header, I2C_TX_FIFO);
}

/**
 * @brief Copy data from msg buffer to TX FIFO.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_tegra       i2c_tegra_handle corresponding to the controller.
 * @param[in] msg              pointer to message contents.
 */
static void tegra_i2c_send_tx_data(struct i2c_tegra_handle *hi2c_tegra,
                                   const struct i2c_xfer_msg *msg)
{
    uint32_t i = 0U;
    uint32_t cnt;
    uint32_t val = 0U;
    uint32_t tx_index = hi2c_tegra->tx_index;

    cnt = min(msg->buf_len, 512U);

    /* Stop when required number of (4 words) are written */
    while (i < CONV_TO_WORD_CEIL(cnt)) {
        if (tx_index < msg->buf_len) {
            val = msg->pwbuf[tx_index];
            ++tx_index;
        }
        if (tx_index < msg->buf_len) {
            val |= (uint32_t)msg->pwbuf[tx_index] << 8U;
            ++tx_index;
        }
        if (tx_index < msg->buf_len) {
            val |= (uint32_t)msg->pwbuf[tx_index] << 16U;
            ++tx_index;
        }
        if (tx_index < msg->buf_len) {
            val |= (uint32_t)msg->pwbuf[tx_index] << 24U;
            ++tx_index;
        }
        ++i;

        tegra_i2c_writel(hi2c_tegra->hi2c_hw, val, I2C_I2C_TX_PACKET_FIFO_0);
    }

    hi2c_tegra->tx_index = tx_index;
    hi2c_tegra->bytes_to_xfer = msg->buf_len - tx_index;
}

/**
 * @brief Message end bit logic
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] next              next message to be transferred.
 * @retval MSG_END_STOP         no more messages to transfer.
 * @retval MSG_END_CONTINUE     continue without a repeated start.
 * @retval MSG_END_REPEAT_START send repeat start after current message.
 */
static uint32_t msg_end_type(const struct i2c_xfer_msg *next)
{
    uint32_t msg_end;

    if (next == NULL) {
        msg_end = MSG_END_STOP;
    } else if (msg_nostart(next)) {
        msg_end = MSG_END_CONTINUE;
    } else {
        msg_end = MSG_END_REPEAT_START;
    }

    return msg_end;
}

/**
 * @brief Configure and load configuration for the i2c controller.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 * @retval carry_return     return value returned from tegra_i2c_flush_fifos()
 * @retval carry_return     return value returned from tegra_i2c_config_load()
 */
static error_t tegra_i2c_conf(const struct i2c_tegra_handle *hi2c_tegra)
{
    error_t err;
    uint32_t val;

    val = I2C_CNFG_NEW_MASTER_FSM | I2C_CNFG_PACKET_MODE_EN |
            I2C_CNFG_MULTI_MASTER_MODE;
    if (hi2c_tegra->pi2c_config->bus_clk_rate <= I2C_CLK_RATE_FM) {
        val |= ((uint32_t)0x2U << I2C_CNFG_DEBOUNCE_CNT_SHIFT);
    }

    tegra_i2c_writel(hi2c_tegra->hi2c_hw, val, I2C_CNFG_REG);

    err = tegra_i2c_flush_fifos(hi2c_tegra->hi2c_hw);
    if (err != E_SUCCESS) {
        i2c_pr_error("%s: failed to flush fifos, ret - 0x%x\n", __func__,
                        (int32_t)err);
        goto out;
    }

    err = tegra_i2c_config_load(hi2c_tegra->hi2c_hw);
    /* The following test technically isn't needed because the return
     * value falls through to return err.  However, without this test,
     * MISRA generates a Directive 4.7 violation (required). */
    if (err != E_SUCCESS) {
        i2c_pr_error("%s: tegra_i2c_config_load failed\n", __func__);
        goto out;
    }

    tegra_i2c_writel(hi2c_tegra->hi2c_hw, 0U, I2C_INTERRUPT_MASK_REGISTER_0);
out:
    return err;
}

#ifndef DOXYGEN_SHOULD_SKIP_THIS
SUPPORT_APIS(error_t tegra_i2c_hw_init(const struct i2c_tegra_handle *hi2c_tegra))
{
    error_t err;

    err = appfw_clk_reset_pulse(hi2c_tegra->ctrl_id, RESET_DELAY);
    if (err != E_SUCCESS) {
        i2c_pr_error("%s: appfw_clk_reset_pulse failed, ret - 0x%x\n", __func__,
                        (int32_t)err);
        goto out;
    }

    tegra_i2c_apply_prod(hi2c_tegra);

    err = tegra_i2c_clock_conf(hi2c_tegra);
    if (err != E_SUCCESS) {
        i2c_pr_error("%s: tegra_i2c_clock_conf failed, ret - 0x%x\n", __func__,
                        (int32_t)err);
        goto out;
    }

    err = tegra_i2c_conf(hi2c_tegra);
    if (err != E_SUCCESS) {
        i2c_pr_error("%s: tegra_i2c_conf failed, ret - 0x%x\n", __func__,
                        (int32_t)err);
        goto out;
    }

    /* Programming trigger levels to 1 word. */
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, 0U, I2C_FIFO_CONTROL);

    if (!hi2c_tegra->is_initialized) {
        tegra_i2c_master_reset(hi2c_tegra->hi2c_hw);
    }

out:
    return err;
}
#endif

/**
 * @brief Recover the state machine from Arbitration loss.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 */
static void tegra_i2c_arb_lost_recovery(const struct i2c_tegra_handle *hi2c_tegra)
{
    uint32_t v = 0;

    /* NOTE: all error return values in this function are
     * intentionally suppressed. The I2C transaction is already
     * failed. This routine tries to recover the bus with best effort
     * principle */

    if (!hi2c_tegra->hi2c_hw->is_multimaster) {
        UNUSED((tegra_i2c_hw_init(hi2c_tegra)));

        v |= NV_DRF_NUM(I2C, I2C_BUS_CLEAR_CONFIG, BC_SCLK_THRESHOLD, 9U);
        v |= NV_DRF_NUM(I2C, I2C_BUS_CLEAR_CONFIG, BC_STOP_COND, 1U);
        v |= NV_DRF_NUM(I2C, I2C_BUS_CLEAR_CONFIG, BC_TERMINATE, 1U);

        tegra_i2c_writel(hi2c_tegra->hi2c_hw, v, I2C_I2C_BUS_CLEAR_CONFIG_0);
        UNUSED((tegra_i2c_config_load(hi2c_tegra->hi2c_hw)));
        v |= NV_DRF_NUM(I2C, I2C_BUS_CLEAR_CONFIG, BC_ENABLE, 1U);
        tegra_i2c_writel(hi2c_tegra->hi2c_hw, v, I2C_I2C_BUS_CLEAR_CONFIG_0);
        UNUSED((tegra_i2c_config_load(hi2c_tegra->hi2c_hw)));

        appfw_udelay(10U);
        tegra_i2c_writel(hi2c_tegra->hi2c_hw, I2C_INT_BUS_CLEAR_DONE, I2C_INTERRUPT_STATUS_REGISTER_0);
    }
}

#ifndef DOXYGEN_SHOULD_SKIP_THIS
SUPPORT_APIS(error_t tegra_i2c_validate_msgs(const struct i2c_xfer_msg *msgs,
                                                uint32_t num))
{
    error_t ret = 1;
    uint32_t i;
    const struct i2c_xfer_msg *msg;

    if ((msgs == NULL) || (num == 0U)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid (%s) params, ret - 0x%x\n", __func__,
                    (msgs == NULL) ? "msgs" : "num", (int32_t)ret);
        goto out;
    }

    for (i = 0U; i < num; ++i) {
        msg = &msgs[i];
        if (msg->buf_len == 0U) {
            ret = E_INVALID_PARAM;
            i2c_pr_error("%s: msg[%lu] validation failed, ret - 0x%x\n",
                            __func__, i, (int32_t)ret);
            break;
        }
    }

out:
    return ret;
}

SUPPORT_APIS(error_t tegra_i2c_acquire(const struct i2c_tegra_handle *hi2c_tegra))
{
    error_t err;

    /* In case of suspended state i2c-acquire should fail */
    if (hi2c_tegra->is_suspended) {
        err = E_INVALID_STATE;
        i2c_pr_error("%s: controller in suspended state, ret - 0x%x\n", __func__,
                        (int32_t)err);
        goto out;
    }

    err = appfw_clk_enable(hi2c_tegra->ctrl_id);

out:
    return err;
}

SUPPORT_APIS(error_t tegra_i2c_release(const struct i2c_tegra_handle *hi2c_tegra))
{
    return appfw_clk_disable(hi2c_tegra->ctrl_id);
}
#endif

/**
 * @brief Return the interrupt status register value.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 * @retval reg_value        value read from the interrupt status register.
 */
static uint32_t tegra_i2c_intr_status(const struct i2c_tegra_handle *hi2c_tegra)
{
    uint32_t val;

    val = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_INTERRUPT_STATUS_REGISTER_0);
    /* Discard FIFO status interrupt bits, they are always
     * masked and irrelevant to the logic of this driver */
    val = NV_FLD_SET_DRF_NUM(I2C, INTERRUPT_STATUS_REGISTER, TFIFO_DATA_REQ, 0U, val);
    val = NV_FLD_SET_DRF_NUM(I2C, INTERRUPT_STATUS_REGISTER, RFIFO_DATA_REQ, 0U, val);

    return val;
}

#ifndef DOXYGEN_SHOULD_SKIP_THIS
SUPPORT_APIS(error_t tegra_i2c_check_state(
                            const struct i2c_tegra_handle *hi2c_tegra))
{
    error_t ret = E_SUCCESS;
    uint32_t val;

    /* expect that TX and RX fifos are empty */
    val = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_MST_FIFO_STATUS_0);
    if (val != NV_RESETVAL(I2C, MST_FIFO_STATUS)) {
        ret = E_I2C_FIFO_STATUS;
        i2c_pr_error("%s: TX/RX fifos not empty, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    /* no interrupt should be pending */
    if (tegra_i2c_intr_status((const struct i2c_tegra_handle *)hi2c_tegra)
                    != 0U) {
        ret = E_I2C_STALE_INT;
        i2c_pr_error("%s: stale interrupts present, ret - 0x%x\n", __func__,
                        (int32_t)ret);
    }
out:
    return ret;
}
#endif

/**
 * @brief Disable packet mode for the i2c controller.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 */
static void tegra_i2c_disable_packet_mode(const struct i2c_tegra_handle *hi2c_tegra)
{
    uint32_t val;

    val = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_CNFG_REG);
    val = val & ~I2C_CNFG_PACKET_MODE_EN;
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, val, I2C_CNFG_REG);
    /* We will reinit hw again and the error returned can be ignored */
    UNUSED(tegra_i2c_config_load(hi2c_tegra->hi2c_hw));
}

#ifndef DOXYGEN_SHOULD_SKIP_THIS
void tegra_i2c_irq_handler(uint32_t ctrl_id)
{
    struct i2c_tegra_handle *hi2c_tegra = i2c_get_tegra_handle(ctrl_id);
    const struct i2c_xfer_msg *cur = &hi2c_tegra->msgs[hi2c_tegra->msg_index];
    error_t ret = E_SUCCESS;
    uint32_t status;
    bool end_xfer = false;

    hi2c_tegra->xfer_status = I2C_XFER_IN_PROGRESS;
    status = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_INTERRUPT_STATUS_REGISTER_0);
    i2c_pr_debug("%s: interrupt status reg - 0x%lx\n", __func__, status);

    if ((status & I2C_INT_NO_ACK) != 0U) {
        tegra_i2c_disable_packet_mode(hi2c_tegra);
        ret = E_I2C_NACK;
        i2c_pr_error("%s: NACK error - Slave not present, ret - 0x%x\n",
                        __func__, (int32_t)ret);
        end_xfer = true;
        goto out;
    }

    if ((status & I2C_INT_ARB_LOST) != 0U) {
        tegra_i2c_arb_lost_recovery(hi2c_tegra);
        ret = E_I2C_ARB_LOST;
        i2c_pr_error("%s: ARB lost error, ret - 0x%x\n", __func__, ret);
        end_xfer = true;
        goto out;
    }

    if ((msg_is_read(cur)) && ((status & I2C_INT_RX_FIFO_DATA_REQ) != 0U)) {
        if (hi2c_tegra->bytes_to_xfer > 0U) {
            ret = tegra_i2c_read_rx_msg(hi2c_tegra, cur);
            if (ret != E_SUCCESS) {
                i2c_pr_error("%s: failed to read msg from RX FIFO, ret - 0x%x\n",
                                __func__, (int32_t)ret);
                end_xfer = true;
            }
        } else {
            ret = E_I2C_RX_FIFO_UNDERFLOW;
            i2c_pr_error("%s: RX FIFO underflow, ret - 0x%x\n", __func__,
                            (int32_t)ret);
            end_xfer = true;
        }
    }

    if ((!msg_is_read(cur)) && ((status & I2C_INT_TX_FIFO_DATA_REQ) != 0U)) {
        if (hi2c_tegra->bytes_to_xfer > 0U) {
            tegra_i2c_send_tx_data(hi2c_tegra, cur);
            ret = E_SUCCESS;
        } else {
            tegra_i2c_mask_irq(hi2c_tegra->hi2c_hw, I2C_INT_TX_FIFO_DATA_REQ);
        }
    }

    if ((status & I2C_INT_PACKET_XFER_COMPLETE) != 0U) {
        if (hi2c_tegra->bytes_to_xfer != 0U) {
            ret = E_I2C_XFER_COMPLETE;
        } else {
            hi2c_tegra->msg_index++;
            hi2c_tegra->bytes_to_xfer =
                        hi2c_tegra->msgs[hi2c_tegra->msg_index].buf_len;
            tegra_i2c_mask_irq(hi2c_tegra->hi2c_hw, I2C_INT_PACKET_XFER_COMPLETE);
            ret = E_SUCCESS;
            if (hi2c_tegra->msg_index < hi2c_tegra->num_msgs) {
                /* We are only ending the current msg transfer here. */
                end_xfer = true;
            }
        }
    }

    if ((status & I2C_INT_ALL_PACKETS_XFER_COMPLETE) != 0U) {
        hi2c_tegra->xfer_status = I2C_XFER_COMPLETED;
        end_xfer = true;
    }

out:
    if (ret != E_SUCCESS) {
        /* Error occured, mask all interrupts */
        tegra_i2c_mask_irq(hi2c_tegra->hi2c_hw, I2C_INT_NO_ACK |
                        I2C_INT_ARB_LOST | I2C_INT_PACKET_XFER_COMPLETE |
                        I2C_INT_ALL_PACKETS_XFER_COMPLETE |
                        I2C_INT_RX_FIFO_DATA_REQ |
                        I2C_INT_TX_FIFO_DATA_REQ);
    }

    tegra_i2c_writel(hi2c_tegra->hi2c_hw, status, I2C_INTERRUPT_STATUS_REGISTER_0);

    hi2c_tegra->end_xfer = end_xfer;
    hi2c_tegra->isr_ret = ret;

#ifdef I2C_ASYNC_XFER
    if (hi2c_tegra->is_async_xfer &&
            hi2c_tegra->end_xfer &&
            (hi2c_tegra->async_xfer_cb != NULL)) {
        hi2c_tegra->async_xfer_cb(hi2c_tegra->client_data, ret);
    }
#endif
}
#endif

/**
 * @brief Start the i2c transfer with the validated messages.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 * @param[in] cur           current message being transferred.
 * @param[in] next          next message to be transferred.
 */
static void tegra_i2c_xfer_start(struct i2c_tegra_handle *hi2c_tegra,
                              const struct i2c_xfer_msg *cur,
                              const struct i2c_xfer_msg *next)
{
    uint32_t msg_end = msg_end_type(next);
    uint32_t mask = I2C_INT_ARB_LOST |
                    I2C_INT_NO_ACK |
                    I2C_INT_TX_FIFO_OVERFLOW |
                    I2C_INT_RX_FIFO_UNDERFLOW;

    tegra_i2c_unmask_irq(hi2c_tegra->hi2c_hw, mask);

    tegra_i2c_send_packet_hdr(hi2c_tegra, cur, msg_end);

    if (!msg_is_read(cur)) {
        tegra_i2c_send_tx_data(hi2c_tegra, cur);
    } else {
        mask |= I2C_INT_RX_FIFO_DATA_REQ;
    }

    mask |= I2C_INT_PACKET_XFER_COMPLETE;
    tegra_i2c_unmask_irq(hi2c_tegra->hi2c_hw, mask);
}

/**
 * @brief Poll the isr return value for successful transfer.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 * @param[in] timeout       polling timeout value.
 * @param[in] delay         time to wait and start polling.
 * @retval E_SUCCESS        Transfer successful.
 * @retval E_TIMEOUT        poll timed out.
 * @retval carry_return     returns error returned by appfw_wait_irq()
 * @retval carry_return     returns error assigned in tegra_i2c_irq_handler()
 */
static error_t tegra_i2c_poll_isr_ret(const struct i2c_tegra_handle *hi2c_tegra,
                                        uint32_t timeout, uint32_t delay)
{
    error_t ret = E_TIMEOUT;
    uint64_t timer_start = appfw_timer_cur_us();
    uint32_t timeout_remaining = timeout;
#ifdef I2C_POLLING_XFER
    uint32_t status;
    uint32_t int_mask;
#endif

    do {
#ifdef I2C_POLLING_XFER
        appfw_udelay((timeout_remaining == timeout) ? delay :
                                            I2C_REG_POLL_DELAY_US);

        int_mask = tegra_i2c_readl(hi2c_tegra->hi2c_hw,
                                        I2C_INTERRUPT_MASK_REGISTER_0);
        status = tegra_i2c_readl(hi2c_tegra->hi2c_hw,
                                    I2C_INTERRUPT_STATUS_REGISTER_0);
        if ((status & int_mask) != 0U) {
            tegra_i2c_irq_handler(hi2c_tegra->ctrl_id);
            ret = hi2c_tegra->isr_ret;
        }

        if (hi2c_tegra->end_xfer) {
            break;
        }
#else
        /* Pass remaining timeout as available timeout */
        ret = appfw_wait_irq(hi2c_tegra->ctrl_id, timeout_remaining);
        if (ret == E_SUCCESS) {
            ret = hi2c_tegra->isr_ret;
        } else {
            ret = E_TIMEOUT;
        }

        /* delay check is just to avoid misra and cert-c unused var errors */
        if (hi2c_tegra->end_xfer || (delay > timeout)) {
            break;
        }
#endif
        timeout_remaining = tegra_i2c_timeout_remaining(timeout,
                                                            timer_start);
    } while (timeout_remaining > 0U);

    return ret;
}

/**
 * @brief process the return value from isr.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 * @param[in] timeout       timeout value for the transfer.
 * @param[in] delay         time to wait and start processing the transfer.
 * @retval E_SUCCESS        Transfer is successful.
 * @retval carry_return     returns error returned by tegra_i2c_poll_isr_ret()
 */
static error_t tegra_i2c_process_xfer(const struct i2c_tegra_handle *hi2c_tegra,
                                uint32_t timeout, uint32_t delay)
{
    error_t ret = E_SUCCESS;

#ifndef I2C_POLLING_XFER
    appfw_irq_enable(hi2c_tegra->ctrl_id);
#endif
    ret = tegra_i2c_poll_isr_ret(hi2c_tegra, timeout, delay);
#ifndef I2C_POLLING_XFER
    appfw_irq_disable(hi2c_tegra->ctrl_id);
#endif

    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: Polling for isr return failed\n", __func__);
        /*
         * NACK is a normal bus condition (slave not responding) and does
         * not require a full module reset. On shared controllers (e.g.
         * I2C10 shared between DCE and TSEC), CMD_RESET_MODULE resets
         * the HW mutex and disrupts the other firmware.
         *
         * For NACK, do a soft recovery: flush FIFOs, clear stale
         * interrupts, and reconfigure — avoiding the destructive
         * module reset. For other errors, do the full HW reinit.
         */
        if (ret == E_I2C_NACK) {
            UNUSED(tegra_i2c_flush_fifos(hi2c_tegra->hi2c_hw));
            tegra_i2c_writel(hi2c_tegra->hi2c_hw,
                             tegra_i2c_readl(hi2c_tegra->hi2c_hw,
                                             I2C_INTERRUPT_STATUS_REGISTER_0),
                             I2C_INTERRUPT_STATUS_REGISTER_0);
            UNUSED(tegra_i2c_conf(hi2c_tegra));
        } else {
            UNUSED(tegra_i2c_hw_init(hi2c_tegra));
        }
    }

    return ret;
}

#ifndef DOXYGEN_SHOULD_SKIP_THIS
SUPPORT_APIS(uint64_t tegra_i2c_xfer_one_msg(struct i2c_tegra_handle *hi2c_tegra,
                            const struct i2c_xfer_msg *this,
                            const struct i2c_xfer_msg *next))
{
    uint32_t bytes_to_xfer;
    uint16_t buf_len_w;
    uint32_t fifo_trig_words;
    uint32_t fifo_trig = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_FIFO_CONTROL);
    uint64_t wait_time;

    /* Set state variables for each message */
    hi2c_tegra->end_xfer = false;
    hi2c_tegra->isr_ret = TEGRA_I2C_ISR_RET_MAGIC;
    hi2c_tegra->rx_index = 0;
    hi2c_tegra->tx_index = 0;

    /* set trigger to one interrupt for all DATA REQ optimisation */
    buf_len_w = CONV_TO_WORD_CEIL(this->buf_len);
    fifo_trig_words = min(buf_len_w, I2C_FIFO_MAX_SIZE_W);
    if (!msg_is_read(this)) {
        fifo_trig &= fifo_trig_words << I2C_FIFO_CONTROL_TX_TRIG_SHIFT;
    } else {
        fifo_trig &= fifo_trig_words << I2C_FIFO_CONTROL_RX_TRIG_SHIFT;
    }
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, fifo_trig, I2C_FIFO_CONTROL);

    tegra_i2c_xfer_start(hi2c_tegra, this, next);

    /*
     * Wait time(in us) for data to be written on bus. Adding the packet
     * header bytes in the calculation to account for HW delays in transfer
     * initiation. The time needed for transferring 1B of data is 9 clock
     * cycles.
     *
     * Note: This is not ideal wait time, but fixes most of the timing
     * mismatches in HW while transferring more than one message. The
     * trade-off on performance for the extra delay is negligible.
     */
    bytes_to_xfer = (I2C_PACKET_HEADER_SIZE_W + fifo_trig_words) * WORD_TO_BYTES;
    wait_time = DIV_ROUND_UP(I2C_SECONDS_TO_US * bytes_to_xfer,
            hi2c_tegra->pi2c_config->bus_clk_rate);
    wait_time *= 9U;

    return wait_time;
}
#endif

/**
 * @brief Transfer the messages one after another.
 * @addtogroup I2C_TEGRA_INTERNAL_APIS
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 * @param[in] msgs          messages to be transferred.
 * @param[in] num_msgs      number of messages to be transferred.
 * @param[in] timeout       timeout for the complete transfer.
 * @retval E_SUCCESS        transfer completed successfully.
 * @retval E_TIMEOUT        Timeout before successful transfer.
 * @retval carry_return     returns error returned by tegra_i2c_process_xfer()
 */
static error_t tegra_i2c_xfer_msg_by_msg(struct i2c_tegra_handle *hi2c_tegra,
                              struct i2c_xfer_msg *msgs, uint32_t num_msgs,
                              uint32_t timeout)
{
    error_t ret = 0;
    uint32_t tmp;
    const struct i2c_xfer_msg *this;
    const struct i2c_xfer_msg *next;
    uint64_t timer_start = appfw_timer_cur_us();
    uint32_t timeout_remaining = timeout;
    uint64_t wait_time;

    hi2c_tegra->msgs = msgs;
    hi2c_tegra->num_msgs = num_msgs;
    hi2c_tegra->msg_index = 0;

    for (tmp = 0U; tmp < num_msgs; tmp++) {
        this = &msgs[tmp];
        next = ((tmp + 1U) < num_msgs) ? &msgs[tmp + 1U] : NULL;

        hi2c_tegra->bytes_to_xfer = this->buf_len;
        wait_time = tegra_i2c_xfer_one_msg(hi2c_tegra, this, next);

        timeout_remaining = tegra_i2c_timeout_remaining(timeout, timer_start);
        i2c_pr_debug("%s: Processing msg[%d], timeout remaining - %d\n",
                     __func__, tmp, timeout_remaining);

        if ((timeout_remaining > 0U) &&
                (wait_time < (uint64_t)timeout_remaining)) {
            ret = tegra_i2c_process_xfer(hi2c_tegra, timeout_remaining,
                                         (uint32_t)wait_time);
        } else {
            ret = E_TIMEOUT;
            i2c_pr_error("%s: transfer timedout. msgs xfered(%lu)."
                   " remaining(%lu), ret - 0x%x\n",
                            __func__, tmp, num_msgs - tmp, (int32_t)ret);
        }

        if (ret != E_SUCCESS) {
            i2c_pr_error("%s: msg[%lu] failed to xfer, ret - 0x%x\n", __func__,
                            tmp, (int32_t)ret);
            break;
        }
        hi2c_tegra->xfer_status = I2C_XFER_IN_PROGRESS;
    }

    return ret;
}

error_t tegra_i2c_xfer(struct i2c_tegra_handle *hi2c_tegra,
                              struct i2c_xfer_msg *msgs, uint32_t num_msgs,
                              uint32_t timeout)
{
    error_t ret;
    error_t tmp;

#ifdef I2C_ASYNC_XFER
    hi2c_tegra->is_async_xfer = false;
    hi2c_tegra->async_xfer_cb = NULL;
    hi2c_tegra->client_data = NULL;
    hi2c_tegra->xfer_status = I2C_XFER_REQUESTED;
#endif

    ret = tegra_i2c_acquire(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to acquire controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    ret = tegra_i2c_check_state(hi2c_tegra);
    if (ret != E_SUCCESS) {
        /* Assuming the worst possible scenario in the previous transfer */
        UNUSED((tegra_i2c_hw_init(hi2c_tegra)));
        i2c_pr_error("%s: i2c hw not ready for transfer, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto release;
    }

    ret = tegra_i2c_validate_msgs(msgs, num_msgs);
    if (ret < 0) {
        i2c_pr_error("%s: msgs validation failed, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto release;
    }

    ret = tegra_i2c_xfer_msg_by_msg(hi2c_tegra, msgs, num_msgs,
                                        timeout);

release:
    tmp = tegra_i2c_release(hi2c_tegra);
    if (tmp != E_SUCCESS) {
        i2c_pr_error("%s: failed to release controller, ret - 0x%x\n", __func__,
                        (int32_t)tmp);
        ret = (ret == E_SUCCESS) ? tmp : ret;
    }

out:
    return ret;
}

error_t tegra_i2c_get_bus_state(const struct i2c_tegra_handle *hi2c_tegra,
                    uint32_t *state)
{
    error_t ret;
    uint32_t bus_status;
    *state = 0U;

    ret = tegra_i2c_acquire(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to acquire controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    bus_status = tegra_i2c_readl(hi2c_tegra->hi2c_hw, I2C_BUS_STATUS);

    ret = tegra_i2c_release(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to release controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    if ((bus_status & I2C_BUS_STATUS_SCL_MASK) != 0U) {
        *state |= I2C_SCL_BUSY;
    }

    if ((bus_status & I2C_BUS_STATUS_SDA_MASK) != 0U) {
        *state |= I2C_SDA_BUSY;
    }

    if ((bus_status & I2C_BUS_STATUS_BUSY_MASK) != 0U) {
        *state |= I2C_BUS_BUSY;
    }

out:
    return ret;
}

#ifdef FSP_I2C_HW_POLLING
error_t tegra_i2c_start_hw_polling(struct i2c_tegra_handle *hi2c_tegra,
                              uint16_t slave_address, uint8_t reg_address,
                              uint16_t flags, uint16_t poll_mask,
                              uint16_t poll_value, uint16_t period)
{
    error_t ret;
    uint32_t val;

    /* Stop the previous polling */
    ret = tegra_i2c_stop_hw_polling(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to stop hw polling, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    ret = tegra_i2c_acquire(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to acquire controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    val = slave_address;
    val |= (reg_address << I2C_I2C_TARGET_SUB_ADDR_SHIFT);
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, val, I2C_I2C_POLL_ADDR_0);

    tegra_i2c_writel(hi2c_tegra->hi2c_hw, poll_mask, I2C_I2C_POLL_MASK_0);
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, poll_value, I2C_I2C_POLL_VALUE_0);

    val = I2C_I2C_POLL_ENABLE;
    val |= ((((flags & I2C_XFER_FLAG_TEN) == 0U) ?
                I2C_I2C_TARGET_7BIT_ADDR_MODE : I2C_I2C_TARGET_10BIT_ADDR_MODE)
            << I2C_I2C_TARGET_ADDR_MODE_SHIFT);
    val |= (flags & I2C_I2C_EXACT_MATCH_MASK);
    val |= ((period * I2C_I2C_POLL_PERIOD_CONV) << I2C_I2C_POLL_PERIOD_SHIFT);
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, val, I2C_I2C_POLL_CTRL_0);

    tegra_i2c_writel(hi2c_tegra->hi2c_hw, I2C_I2C_POLL_INTERRUPT_0_ENABLE,
                    I2C_I2C_POLL_INTERRUPT_0);

    ret = tegra_i2c_release(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to release controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
    }

out:
    return ret;
}

error_t tegra_i2c_get_hw_poll_data(struct i2c_tegra_handle *hi2c_tegra,
                              uint16_t* poll_count, uint16_t *poll_data)
{
    error_t ret;

    ret = tegra_i2c_acquire(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to acquire controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    *poll_count = (uint16_t)tegra_i2c_readl(hi2c_tegra->hi2c_hw,
                    I2C_I2C_POLL_TXN_COUNT_0);

    *poll_data = (uint16_t)tegra_i2c_readl(hi2c_tegra->hi2c_hw,
                    I2C_I2C_POLL_DATA_0);

out:
    ret = tegra_i2c_release(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to release controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    return ret;
}

error_t tegra_i2c_poll_ctrl_enable(struct i2c_tegra_handle *hi2c_tegra)
{
    error_t ret;
    uint16_t poll_ctrl_data;

    ret = tegra_i2c_acquire(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to acquire controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }


    poll_ctrl_data = (uint16_t)tegra_i2c_readl(hi2c_tegra->hi2c_hw,
                    I2C_I2C_POLL_CTRL_0);
    poll_ctrl_data |= I2C_I2C_POLL_ENABLE;
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, poll_ctrl_data, I2C_I2C_POLL_CTRL_0);

out:
    ret = tegra_i2c_release(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to release controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
    }

    return ret;
}

error_t tegra_i2c_get_poll_intr(struct i2c_tegra_handle *hi2c_tegra, uint32_t *value)
{
    error_t ret;
    uint32_t intrStatus;

    ret = tegra_i2c_acquire(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to acquire controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    intrStatus = tegra_i2c_readl(hi2c_tegra->hi2c_hw,
                         I2C_I2C_POLL_INTERRUPT_0);
    *value =  NV_DRF_VAL(I2C,I2C_POLL_INTERRUPT,INTR_STS,intrStatus);

out:
    ret = tegra_i2c_release(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to release controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
    }

    return ret;
}

error_t tegra_i2c_reset_poll_intr(struct i2c_tegra_handle *hi2c_tegra, uint32_t value)
{
    error_t ret;

    ret = tegra_i2c_acquire(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to acquire controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    value =  NV_DRF_NUM(I2C,I2C_POLL_INTERRUPT,INTR_STS,value);
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, value, I2C_I2C_POLL_INTERRUPT_0);

out:
    ret = tegra_i2c_release(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to release controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
    }

    return ret;
}

error_t tegra_i2c_stop_hw_polling(struct i2c_tegra_handle *hi2c_tegra)
{
    error_t ret;

    ret = tegra_i2c_acquire(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to acquire controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    tegra_i2c_writel(hi2c_tegra->hi2c_hw, 0x0U, I2C_I2C_POLL_ADDR_0);
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, I2C_I2C_POLL_CTRL_0_RESET,
                    I2C_I2C_POLL_CTRL_0);
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, 0x0U, I2C_I2C_POLL_MASK_0);
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, 0x0U, I2C_I2C_POLL_VALUE_0);
    tegra_i2c_writel(hi2c_tegra->hi2c_hw, 0x2U, I2C_I2C_POLL_INTERRUPT_0);

out:
    ret = tegra_i2c_release(hi2c_tegra);
    if (ret != E_SUCCESS) {
        i2c_pr_error("%s: failed to release controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
    }

    return ret;
}
#endif

error_t tegra_i2c_suspend(struct i2c_tegra_handle *hi2c_tegra)
{
    error_t ret = E_SUCCESS;

    if ((hi2c_tegra == NULL) || (hi2c_tegra->hi2c_hw == NULL)) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid (%s) params, ret - 0x%x\n", __func__,
                        (hi2c_tegra == NULL) ? "hi2c_tegra" :
                            "hi2c_tegra->hi2c_hw", (int32_t)ret);
        goto out;
    }

    if (hi2c_tegra->is_suspended) {
        ret = E_INVALID_STATE;
        i2c_pr_error("%s: controller already suspended, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    hi2c_tegra->is_suspended = true;
out:
    return ret;
}

error_t tegra_i2c_resume(struct i2c_tegra_handle *hi2c_tegra)
{
    error_t ret = E_SUCCESS;
    error_t tmp = E_SUCCESS;

    if (hi2c_tegra == NULL) {
        ret = E_INVALID_PARAM;
        i2c_pr_error("%s: hi2c_tegra not declared, ret - 0x%x\n", __func__,
                        (int32_t)ret);
        goto out;
    }

    if (!hi2c_tegra->is_suspended) {
        ret = E_INVALID_STATE;
        i2c_pr_error("%s: controller not in suspended state, ret - 0x%x\n",
                        __func__, (int32_t)ret);
        goto out;
    }

    /* Allow access to HW */
    hi2c_tegra->is_suspended = false;

    ret = tegra_i2c_acquire(hi2c_tegra);
    if (ret == E_SUCCESS) {
        ret = tegra_i2c_hw_init(hi2c_tegra);
        if(ret != E_SUCCESS) {
            i2c_pr_error("%s: tegra_i2c_hw_init failed, ret - 0x%x\n", __func__,
                            (int32_t)ret);
        }
    } else {
        i2c_pr_error("%s: failed to acquire controller, ret - 0x%x\n", __func__,
                        (int32_t)ret);
    }

    tmp = tegra_i2c_release(hi2c_tegra);
    if (tmp != E_SUCCESS) {
        i2c_pr_error("%s: failed to release controller, ret - 0x%x", __func__,
                        (int32_t)tmp);
        ret = (ret == E_SUCCESS) ? tmp : ret;
    }

out:
    if (hi2c_tegra != NULL) {
        hi2c_tegra->is_suspended = (ret != E_SUCCESS);
    }
    return ret;
}

#ifndef DOXYGEN_SHOULD_SKIP_THIS
error_t tegra_i2c_pre_init(uint32_t ctrl_id, struct i2c_tegra_handle *hi2c_tegra)
{
    error_t err = E_SUCCESS;

    hi2c_tegra->ctrl_id = ctrl_id;
    hi2c_tegra->hi2c_hw = i2c_get_hw_handle(ctrl_id);
    hi2c_tegra->pi2c_config = i2c_get_config_data(ctrl_id);

    if ((hi2c_tegra->hi2c_hw == NULL) ||
        (hi2c_tegra->pi2c_config == NULL)) {
        err = E_INVALID_PARAM;
        i2c_pr_error("%s: invalid (%s) params provided, ret - 0x%x\n", __func__,
                    (hi2c_tegra->hi2c_hw == NULL) ? "hi2c_tegra->hi2c_hw" :
                        "hi2c_tegra->pi2c_config", (int32_t)err);
    }

    hi2c_tegra->pre_init_done = true;

    return err;
}

error_t tegra_i2c_init(uint32_t ctrl_id, struct i2c_tegra_handle *hi2c_tegra)
{
    error_t err = E_SUCCESS;
    error_t tmp = E_SUCCESS;

    /* Setting to default values */
    hi2c_tegra->is_initialized = false;
    hi2c_tegra->is_suspended = false;

    if (!hi2c_tegra->pre_init_done) {
        err = tegra_i2c_pre_init(ctrl_id, hi2c_tegra);
        if (err != E_SUCCESS) {
            i2c_pr_error("%s: tegra_i2c_pre_init failed, ret - 0x%x\n", __func__,
                            (int32_t)err);
            goto out;
        }
    }

    err = tegra_i2c_acquire(hi2c_tegra);
    if (err == E_SUCCESS) {
        err = tegra_i2c_hw_init(hi2c_tegra);
    } else {
        i2c_pr_error("%s: failed to acquire mutex, ret - 0x%x\n", __func__,
                        (int32_t)err);
    }

    tmp = tegra_i2c_release(hi2c_tegra);
    if (tmp != E_SUCCESS) {
        i2c_pr_error("%s: failed to release mutex, ret - 0x%x\n", __func__,
                        (int32_t)tmp);
        err = (err == E_SUCCESS) ? tmp : err;
    }

    if (err == E_SUCCESS) {
        hi2c_tegra->is_initialized = true;
    }

out:
    return err;
}
#endif

