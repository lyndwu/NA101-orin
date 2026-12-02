/*
 * SPDX-FileCopyrightText: Copyright (c) 2019-2024 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef SOC_COMMON__I2C_DEPENDENCIES_H
#define SOC_COMMON__I2C_DEPENDENCIES_H
#define FSP__SOC_COMMON__I2C_DEPENDENCIES_H             1

/* Compiler headers */
#include <stdint.h>
#include <stdbool.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */
#include <ari2c.h>                        // for I2C_I2C_INTERFACE_TIMING_0_...

/* Late FSP headers */
#include <misc/bitops.h>
#include <error/common-errors.h>

/* Module-specific FSP headers */
#include <processor/i2c-tegra-hw.h>
#include <soc-common/i2c-defs.h>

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
CT_ASSERT(FSP__MISC__BITOPS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__ERROR__COMMON_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__PROCESSOR__I2C_TEGRA_HW_H, "Header file missing or invalid.")
CT_ASSERT(FSP__SOC_COMMON__I2C_DEFS_H, "Header file missing or invalid.")

/** Assign prod settings based on selected mode */
#define I2C_PRODS(prod,_mode)                        \
    prod.tlow = I2C_I2C_INTERFACE_TIMING_0_0_TLOW__PROD_C_##_mode;  \
    prod.thigh = I2C_I2C_INTERFACE_TIMING_0_0_THIGH__PROD_C_##_mode; \
    prod.tsu_sta = I2C_I2C_INTERFACE_TIMING_1_0_TSU_STA__PROD_C_##_mode; \
    prod.thd_sta = I2C_I2C_INTERFACE_TIMING_1_0_THD_STA__PROD_C_##_mode; \
    prod.tsu_sto = I2C_I2C_INTERFACE_TIMING_1_0_TSU_STO__PROD_C_##_mode; \
    prod.tbuf = I2C_I2C_INTERFACE_TIMING_1_0_TBUF__PROD_C_##_mode; \
    prod.thd_dat = I2C_I2C_INTERFACE_TIMING_2_0_THD_DAT__PROD;  \
    prod.mstr_tcapture = I2C_I2C_MSTR_DATA_CAPTURE_TIMING_0_TCAPTURE_DAT__PROD; \
    prod.slv_tcapture = I2C_I2C_SLV_DATA_CAPTURE_TIMING_0_TCAPTURE_DAT__PROD;

/**
 * @defgroup I2C_PORT_APIS Client Firmware Dependent Apis.
 * @{
 */
#ifdef I2C_CUSTOM_PORT_INIT
/* @brief Custom port init. Any FW specific OS implementations can be added in
 * this API.
 *
 * @param[in] ctrl_id         I2C Controller ID
 * @retval    E_SUCCESS       Message complete signalled.
 * @retval    E_INVALID_PARAM Invalid ctrl_id.
 * @retval    FW_error_code   error from FW event signal api.
 */
error_t appfw_port_init(uint32_t ctrl_id);
#else

/**
 * @brief Create Mutex lock.
 *
 * @param[in] ctrl_id         I2C Controller ID
 * @retval    E_SUCCESS       Message complete signalled.
 * @retval    E_INVALID_PARAM Invalid ctrl_id.
 * @retval    FW_error_code   error from FW event signal api.
 */
error_t appfw_mutex_create(uint32_t ctrl_id);
#endif

/**
 * @brief Release Mutex lock.
 *
 * @param[in] ctrl_id         I2C Controller ID
 * @retval    E_SUCCESS       Message complete signalled.
 * @retval    E_INVALID_PARAM Invalid ctrl_id.
 * @retval    FW_error_code   error from FW event signal api.
 */
error_t appfw_mutex_release(uint32_t ctrl_id);

/**
 * @brief Acquire Mutex lock.
 *
 * @param[in] ctrl_id         I2C Controller ID
 * @param[in] timeout         timeout for the acquire operation.
 * @retval    E_SUCCESS       Message complete signalled.
 * @retval    E_INVALID_PARAM Invalid ctrl_id.
 * @retval    FW_error_code   error from FW event signal api.
 */
error_t appfw_mutex_acquire(uint32_t ctrl_id, uint32_t timeout);

/**
 * @brief Wait I2C controller interrupt.
 *
 * @param[in] ctrl_id         I2C Controller ID
 * @param[in] timeout         timeout in ms
 * @retval    E_SUCCESS       Succesfully received IRQ
 * @retval    E_TIMEOUT       IRQ not received within timeout
 */
error_t appfw_wait_irq(uint32_t ctrl_id, uint32_t timeout);

/**
 * @brief Get the current timer value in microseconds.
 *
 * @retval    64-bit             Current timer value
 */
uint64_t appfw_timer_cur_us(void);

/**
 * @brief Halt the task execution for specified microseconds.
 *
 * @param[in] delay           Time to halt the task execution.
 */
void appfw_udelay(uint32_t delay);

/**
 * @brief Assert, delay and deassert the reset signal.
 *
 * @param[in] ctrl_id         I2C Controller ID
 * @param[in] delay           Delay between assert and deassert
 * @retval    E_SUCCESS       Message complete signalled.
 * @retval    E_INVALID_PARAM Invalid ctrl_id.
 * @retval    FW_error_code   error from FW event signal api.
 */
error_t appfw_clk_reset_pulse(uint32_t ctrl_id, uint32_t delay);

/**
 * @brief Configure the clock rate for the controller corresponding to the
 * controller ID passed. In case the FW has a clk_init before i2c_init,
 * clk_get_rate() can be returned. If the FW does not have a dedicated clk_init,
 * clk_set_rate() is to be returned.
 *
 * @param[in] ctrl_id         I2C Controller ID
 * @retval    E_SUCCESS       Message complete signalled.
 * @retval    E_INVALID_PARAM Invalid ctrl_id.
 * @retval    FW_error_code   error from FW event signal api.
 */
int64_t appfw_configure_ctrl_clk_rate(uint32_t ctrl_id);

/**
 * @brief Enable the clk for the controller corresponding to the controller ID.
 *
 * @param[in] ctrl_id         I2C Controller ID
 * @retval    E_SUCCESS       Message complete signalled.
 * @retval    E_INVALID_PARAM Invalid ctrl_id.
 * @retval    FW_error_code   error from FW event signal api.
 */
error_t appfw_clk_enable(uint32_t ctrl_id);

/**
 * @brief Disable the clk for the controller corresponding to the controller ID.
 *
 * @param[in] ctrl_id         I2C Controller ID
 * @retval    E_SUCCESS       Message complete signalled.
 * @retval    E_INVALID_PARAM Invalid ctrl_id.
 * @retval    FW_error_code   error from FW event signal api.
 */
error_t appfw_clk_disable(uint32_t ctrl_id);

/**
 * @brief Enable the irq corresponding to the controller id passed
 *
 * @param[in] ctrl_id         I2C Controller ID
 */
void appfw_irq_enable(uint32_t ctrl_id);

/**
 * @brief Disable the irq corresponding to the controller id passed
 *
 * @param[in] ctrl_id         I2C Controller ID
 */
void appfw_irq_disable(uint32_t ctrl_id);

/**
 * @brief Return the configuration data corresponding to the controller id passed.
 *
 * @param[in] ctrl_id         I2C Controller ID
 * @retval    NULL            Invalid controller ID
 * @retval    struct_pointer  Pointer to valid structure
 */
struct i2c_config_data *i2c_get_config_data(uint32_t ctrl_id);

/**
 * @brief Return the pointer to the i2c_tegra_handle structure corresponding to
 * the controller id passed.
 *
 * @param[in] ctrl_id         I2C Controller ID
 * @retval    NULL            Invalid controller ID
 * @retval    struct_pointer  Pointer to valid structure
 */
struct i2c_tegra_handle *i2c_get_tegra_handle(uint32_t ctrl_id);
/** @} */

#endif      /* I2C_DEPENDENCIES_H */
