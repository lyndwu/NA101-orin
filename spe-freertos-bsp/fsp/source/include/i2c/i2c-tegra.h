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

#ifndef I2C__I2C_TEGRA_H
#define I2C__I2C_TEGRA_H
#define FSP__I2C__I2C_TEGRA_H                           1

/* Compiler headers */
#include <stdint.h>
#include <stdbool.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <error/common-errors.h>
#include <misc/macros.h>          // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */
#include <i2c/i2c-config.h>

/** @file i2c-tegra.h */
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
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
#endif

/**
 * @defgroup I2C_XFER_FLAGS Flags for I2C transfer
 * @brief Defines for I2C transfer flags constants.
 *
 * @{
 */
/** This flag tells that given transfer is read type i.e master reads data from slave. */
#define I2C_XFER_FLAG_RD                       BIT(0)
/** This flag tells that slave address is 10-bit address. */
#define I2C_XFER_FLAG_TEN                      BIT(1)
/** This flag tells that data transfer happens without repeat start. */
#define I2C_XFER_FLAG_NOSTART                  BIT(2)
/** This flag tells that transfer will continue even if there no ACK from slave. */
#define I2C_XFER_FLAG_IGNORE_NAK               BIT(3)
/** @} */

#ifdef FSP_I2C_HW_POLLING
#define I2C_POLL_EXACT_MATCH                   BIT(2)
#endif

#define I2C_PKT_XFER_MAX_BYTES                 500U
#define I2C_FIFO_MAX_SIZE_W                    128U
#define I2C_PACKET_HEADER_SIZE_W               3U
#define WORD_TO_BYTES                          4U

struct i2c_tegra_handle;

/**
 * @struct i2c_tegra_handle
 * @brief tegra specific controller data
 *
 * @{
 */
struct i2c_tegra_handle
{
/** Controller id */
    uint32_t ctrl_id;
/** HW specific data which is considered const throughout the unit. */
    const struct i2c_hw_handle *hi2c_hw;
/** Configurable parameters(Clock and HW timing). */
    const struct i2c_config_data *pi2c_config;
/** STate variable for pre-init sequence */
    bool pre_init_done;

    /* used at runtime */
/** suspended state - True; Resumed - False */
    bool is_suspended;
/** initialized state - True; Uninitialized - False */
    bool is_initialized;

    /* transfer specific data */
/** messages being transferred */
    struct i2c_xfer_msg *msgs;
    uint32_t num_msgs;
/** bytes remaining to transfer */
    uint32_t bytes_to_xfer;
/** Status of the current transfer among -<br>
 *  I2C_XFER_REQUESTED <br>
 *  I2C_XFER_STARTED <br>
 *  I2C_XFER_IN_PROGRESS <br>
 *  I2C_XFER_COMPLETED
 */
    uint32_t xfer_status;
/** return value from the irq handler */
    error_t isr_ret;
/** State variable to decide ending transfer */
    bool end_xfer;
/** message index for current message being transferred */
    uint32_t msg_index;
/** msg buffer index for read transfer */
    uint32_t rx_index;
/** msg buffer index for write transfer */
    uint32_t tx_index;
#ifdef I2C_ASYNC_XFER
    bool is_async_xfer;
    i2c_async_callback async_xfer_cb;
    void *client_data;
#endif
};
/** @} */

#ifdef FSP_I2C_HW_POLLING
error_t tegra_i2c_start_hw_polling(struct i2c_tegra_handle *hi2c_tegra,
                              uint16_t slave_address, uint8_t reg_address,
                              uint16_t flags, uint16_t poll_mask,
                              uint16_t poll_value, uint16_t period);

error_t tegra_i2c_get_hw_poll_data(struct i2c_tegra_handle *hi2c_tegra,
                              uint16_t *poll_count, uint16_t *poll_data);

error_t tegra_i2c_stop_hw_polling(struct i2c_tegra_handle *hi2c_tegra);
error_t tegra_i2c_poll_ctrl_enable(struct i2c_tegra_handle *hi2c_tegra);
error_t tegra_i2c_reset_poll_intr(struct i2c_tegra_handle *hi2c_tegra, uint32_t value);
error_t tegra_i2c_get_poll_intr(struct i2c_tegra_handle *hi2c_tegra, uint32_t *value);
#endif

/**
 * Do data transfer over the I2C bus.
 *
 * Implements the data transfer over the bus. The data to be transfer is passed
 * as a parameter to this function.
 *
 * @pre tegra_i2c_init() must be called before calling this function.
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 * @param[in] msgs          messages to be transferred.
 * @param[in] num_msgs      number of messages to be transferred.
 * @param[in] timeout       timeout for the complete transfer.
 * @retval E_SUCCESS        transfer completed successfully.
 * @retval carry_return     returns error returned by tegra_i2c_acquire()
 * @retval carry_return     returns error returned by tegra_i2c_check_state()
 * @retval carry_return     returns error returned by tegra_i2c_validate_msgs()
 * @retval carry_return     returns error returned by tegra_i2c_xfer_msg_by_msg()
 * @retval carry_return     returns error returned by tegra_i2c_release()
 */
error_t tegra_i2c_xfer(struct i2c_tegra_handle *hi2c_tegra,
                              struct i2c_xfer_msg *msgs, uint32_t num_msgs,
                              uint32_t timeout);

/**
 * @brief Get the state of I2C bus HW.
 *
 * Return if the SCL, SDA or BUS is busy or not.
 *
 * @pre tegra_i2c_init() must be called before calling this function.
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 * @param[out] state        State of the bus as defined in I2C_HW_BUS_STATUS
 * @retval E_SUCCESS        bus state returned successfully.
 * @retval carry_return     returns error returned by tegra_i2c_acquire()
 * @retval carry_return     returns error returned by tegra_i2c_release()
 */
error_t tegra_i2c_get_bus_state(const struct i2c_tegra_handle *hi2c_tegra,
                    uint32_t *state);

/**
 * @brief Suspend the I2C bus and controller.
 *
 * Suspend the I2C bus and controller. After this call, no data transfer is
 * possible on the bus until it is resumed by calling i2c_hw_resume().
 *
 * @pre tegra_i2c_init() must be called before calling this function.
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 * @retval E_SUCCESS        bus state returned successfully.
 * @retval E_INVALID_PARAM  Invalid hi2c_tegra structure data.
 * @retval E_INVALID_STATE  Controller already suspended.
 */
error_t tegra_i2c_suspend(struct i2c_tegra_handle *hi2c_tegra);

/**
 * @brief Resume the I2C bus and controller.
 *
 * Resume the I2C bus and controller. After this call, the bus is resumed for
 * new data transfer which was suspended after call i2c_hw_suspend().
 *
 * @pre The function tegra_i2c_init() must be called before this function. The
 * function i2c_hw_suspend() must be called for the bus to be in suspended state.
 *
 * @param[in] hi2c_tegra    i2c_tegra_handle corresponding to the controller.
 *
 * @retval E_SUCCESS        I2C controller resumed successfully.
 * @retval E_INVALID_PARAM  Invalid hi2c_tegra structure data.
 * @retval E_INVALID_STATE  Controller not in suspended state.
 * @retval carry_return     returns error returned by tegra_i2c_acquire()
 * @retval carry_return     returns error returned by tegra_i2c_hw_init()
 * @retval carry_return     returns error returned by tegra_i2c_release()
 */
error_t tegra_i2c_resume(struct i2c_tegra_handle *hi2c_tegra);

/**
 * @brief Interrupt handler for the I2C controller
 *
 * This function is used to implement the I2C interrupt handler. This function
 * is called from the R5 ISR handler when I2C controller raises an interrupt.
 * In case the FW uses threaded IRQs feature, THREADED_IRQS feature needs to
 * defined. The FW needs to define the thread supposed to woken in case of the
 * interrupt.
 * The I2C controller raises the interrupt for the following reasons:
 *
 * - Space in Tx FIFO
 * - Data available in Rx FIFO
 * - Current Packet transfer completed.
 * - All Packet transfer completed.
 * - All Packets transfer Completed
 *
 * @param[in] ctrl_id Controller Id for which the interrupt is raised. This is
 *                    provided when interrupt is setup.
 */
void tegra_i2c_irq_handler(uint32_t ctrl_id);

/**
 * @brief Initialize Tegra I2C controller OS Resources.
 *
 * This function implements the Tegra I2C controller specific OS resources
 * initialization. This function gets the configuration data from the static
 * data in i2c-port.c. If config data is null, corresponding error is returned.
 * Sets pre_init_done to true upon successful pre-init.
 *
 * @param[in]  ctrl_id          I2C Controller ID which need to be initialized.
 *                              The client needs to get the controller ID of
 *                              required I2C bus from i2c-tegra.c.
 * @param[out] hi2c_tegra       Pointer of tegra I2C handle structure where
 *                              tegra specific parameters for an i2c controller
 *                              are stored.
 * @retval E_SUCCESS            Initialization of controller is successful
 * @retval E_INVALID_CONFIG     Null configuration data in i2c-port.c.
 * @retval E_INVALID_PARAM      Input parameter is invalid.
 */
error_t tegra_i2c_pre_init(uint32_t ctrl_id, struct i2c_tegra_handle *hi2c_tegra);

/**
 * @brief Initialize Tegra I2C controller
 *
 * This function implements the Tegra I2C controller specific initialization.
 * This function gets the configuration data from the static data in i2c-port.c
 * If config data is null, corresponding error is returned.
 * Calls tegra_i2c_pre_init internally if pre_init_done not true.
 *
 * @param[in]  ctrl_id          I2C Controller ID which need to be initialized.
 *                              The client needs to get the controller ID of
 *                              required I2C bus from i2c-tegra.c.
 * @param[out] hi2c_tegra       Pointer of tegra I2C handle structure where
 *                              tegra specific parameters for an i2c controller
 *                              are stored.
 * @retval E_SUCCESS            Initialization of controller is successful
 * @retval E_INVALID_CONFIG     Null configuration data in i2c-port.c.
 * @retval E_INVALID_PARAM      Input parameter is invalid.
 * @retval E_TIMEOUT            Possible reasons: <br>
 *                              * Flush Fifos failed due to timeout. <br>
 *                              * Failed to load config register.
 */
error_t tegra_i2c_init(uint32_t ctrl_id, struct i2c_tegra_handle *hi2c_tegra);
#endif        /* FSP_I2C_I2C_TEGRA_H */
