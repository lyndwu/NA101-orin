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

#ifndef I2C__I2C_CONFIG_H
#define I2C__I2C_CONFIG_H
#define FSP__I2C__I2C_CONFIG_H                          1

/* Compiler headers */
#include <stdint.h>

/* Early FSP headers */

/* Hardware headers */

/* Late FSP headers */

/* Module-specific FSP headers */

/** @file i2c-config.h */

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

/**
 * @defgroup I2C_SUPPORTED_CLKS Clock rate macros
 * @brief Defines for clock rates corresponding to i2c modes
 * @{
 */
/** Standard Mode */
#define I2C_CLK_RATE_SM                 100000U
/** Fast Mode */
#define I2C_CLK_RATE_FM                 400000U
/** Fast Mode + */
#define I2C_CLK_RATE_FMPLUS             1000000U
/** High Speed Mode */
#define I2C_CLK_RATE_HS                 3400000U
/** @} */

// IWYU pragma: no_forward_declare i2c_xfer_msg
struct i2c_handle;
struct i2c_xfer_msg;
struct tegra_i2c_prod;
struct i2c_config_data;

#ifdef I2C_ASYNC_XFER
/**
 * Define callback function type for transfer completion.
 */
typedef void (*i2c_async_callback)(void *i2c_client_data,
                error_t xfer_ret);
#endif

/**
 * @struct tegra_i2c_prod
 * @brief Struct Definitions and Declarations
 *
 * @{
 */
struct tegra_i2c_prod {
    /** Low period of the SCL clock */
    uint32_t tlow;
    /** High period of the SCL clock */
    uint32_t thigh;
    /** Set-up time for a Repeated START condition */
    uint32_t tsu_sta;
    /** Hold time for a (repeated) START condition */
    uint32_t thd_sta;
    /** Set-up time for STOP condition **/
    uint32_t tsu_sto;
    /** Bus free time between STOP and START conditions */
    uint32_t tbuf;
    /** Data hold time in SM/FM/Fm+ speed modes */
    uint32_t thd_dat;
    /**
     * Used to tune the Master Controller Data Capture Period. <br>
     * Shifts the sampling point of SDA line by (Tcpature_dat+1) i2c_clk cycles
     * from SCL rising edge. <br>
     * 0 = This field is not used, SDA line is sampled on SCL rising edge. <br>
     * Program to a value that is less than 3 or I2C_CLK_DIVISOR_STD_FAST_MODE
     * or I2C_CLK_DIVISOR_HSMODE whichever is lower based on speed mode.
     */
    uint32_t mstr_tcapture;
    /**
     * Used to tune the Slave Controller Data Capture Period. <br>
     * Shifts the sampling point of SDA line by (Tcpature_dat+1) i2c_clk cycles
     * from SCL rising edge. <br>
     * 0 = This field is not used, SDA line is sampled on SCL rising edge. <br>
     * Program to a value that is less than half (1/2) of SCL High time in
     * number of i2c_clk cycles.
     */
    uint32_t slv_tcapture;
#ifdef I2C_PROD_DT
    /** Clock divisor for the SM/FM/FMPLUS/HS speed modes */
    uint32_t clk_divider;
#ifdef TEGRA_SOC_T264
    /**
     * Fairness arbitration TIDLE_WINDOW value (8-bit hardware field).
     * Valid range: [0, 255]
     * 0 = Fairness arbitration disabled
     */
    uint8_t fairness_arbitration;
#endif
#endif
};
/** @} */

/**
 * @struct i2c_config_data
 * @brief I2C controller and bus configuration data.
 *
 * @{
 */
struct i2c_config_data
{
/**
 * Controller clock rate in Hz. <br>
 *  Valid range - <100000, 4294967295>
 */
    uint32_t ctrl_clk_rate;
/**
 * Bus clock rate in Hz. <br>
 *  Standard Mode  - 100000 <br>
 *  Fast Mode      - 400000 <br>
 *  Fast Mode Plus - 1000000
 */
    uint32_t bus_clk_rate;
/** I2C prod settings data */
    struct tegra_i2c_prod prod_data;
/**
 * High speed master code. <br>
 *  Valid range - <0, 4294967295>
 */
    uint32_t hs_master_code;
};
/** @} */

/**
 * @struct i2c_handle
 * @brief Contains all relevant data for an i2c controller.
 *
 * @{
 */
struct i2c_handle
{
/** ID of the controller. */
    uint32_t ctrl_id;
/** Configuration data specific to the HW */
    struct i2c_tegra_handle *hi2c_tegra;
/** State variable for pre-init sequence */
    bool pre_init_done;
/**
 * State of controller <br>
 *  Enabled - True <br>
 *  Disabled - False
 */
    bool enabled;
};
/** @} */

/**
 * @struct i2c_xfer_msg
 * @brief I2C transfer message structure contains the message information -
 * slave address, transfer flags, message data buffer and message length.
 *
 * @{
 */
struct i2c_xfer_msg
{
/** Slave address. It can be 7-bit or 10-bit address. */
    uint16_t dev_addr;
/**
 * Transfer flags. Multiple transfer flags can be combined with OR
 * operation. Check - SW Defined I2C Transfer flags section.
 */
    uint16_t xfer_flags;
/**
 * Length of the message. <br>
 * Valid range - <1, 512>
 */
    uint16_t buf_len;
/** Pointer to read message buffer. */
    uint8_t *prbuf;
/** Pointer to write message buffer. */
    const uint8_t *pwbuf;
};
/** @} */

#endif        /* FSP_I2C_I2C_CONFIG_H */
