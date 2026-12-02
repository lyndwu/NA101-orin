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

#ifndef GPIO__TEGRA_GPIO_H
#define GPIO__TEGRA_GPIO_H
#define FSP__GPIO__TEGRA_GPIO_H  1

/* Compiler headers */
#include <stdbool.h>              // for bool
#include <stdint.h>               // for uint32_t

/* Early FSP headers */
#include <misc/ct-assert.h>       // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <error/common-errors.h>  // for E_SUCCESS, error_t
#include <misc/macros.h>          // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module FSP headers */
#include <gpio/tegra-gpio-priv.h> // for struct tegra_gpio_id

/*
 * Compile-time check for FSP header files
 *   Each FSP header file contains a signature unique to that file, and the
 *   FSP project.  The CT_ASSERT macro (contained in misc/ct-assert.h) can
 *   check for this signature.  If it does not exist, then the build will
 *   abort.
 *
 *   This is a trap for projects which have their own include files of the
 *   same names, but different contents.  This trap ensures that only the
 *   files from the FSP project, are built int32_to the FSP source code.
 */
#ifndef DOXYGEN_SHOULD_SKIP_THIS
CT_ASSERT(FSP__ERROR__COMMON_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
#endif

/** Maximum value for GPIO debounce interval */
#define MAX_GPIO_DEBOUNCE_INTERVAL 0xFF

// IWYU pragma: no_forward_declare tegra_gpio_id
struct tegra_gpio_id;

/**
 * Define data types for GPIO IRQ type and level
 */
typedef uint32_t tegra_gpio_irq_type;
typedef uint32_t tegra_gpio_irq_level;

/**
 * @defgroup IRQ_TYPES Define IRQ trigger types
 * @brief Defines IRQ trigger types supported by the GPIO
 * @{
 */
/** Macro defining no trigger for GPIO IRQ */
#define TEGRA_GPIO_IRQ_NONE          ((tegra_gpio_irq_type)0UL)
/** Macro defining level trigger IRQ */
#define TEGRA_GPIO_IRQ_LEVEL         ((tegra_gpio_irq_type)1UL)
/** Macro defining single edge trigger IRQ type */
#define TEGRA_GPIO_IRQ_SINGLE_EDGE   ((tegra_gpio_irq_type)2UL)
/** Macro defining double edge trigger IRQ type */
#define TEGRA_GPIO_IRQ_DOUBLE_EDGE   ((tegra_gpio_irq_type)3UL)
/** @} */

/**
 * @defgroup IRQ_LEVELS Define IRQ levels
 * @brief Defines different IRQ levels supported by the GPIO
 * @{
 */
/** Macro defining low level IRQ trigger */
#define TEGRA_GPIO_IRQ_LOW_LEVEL     ((tegra_gpio_irq_level)0UL)
/** Macro defining falling edge IRQ trigger */
#define TEGRA_GPIO_IRQ_FALLING_EDGE  ((tegra_gpio_irq_level)0UL)
/** Macro defining high level IRQ trigger */
#define TEGRA_GPIO_IRQ_HIGH_LEVEL    ((tegra_gpio_irq_level)1UL)
/** Macro defining rising edge IRQ trigger */
#define TEGRA_GPIO_IRQ_RISING_EDGE   ((tegra_gpio_irq_level)1UL)
/** @} */
#ifndef DOXYGEN_SHOULD_SKIP_THIS
#endif

/**
 * @brief Construct a global GPIO ID.
 *
 * Since this function wraps uint8_t controller ID and uint16_t local GPIO ID,
 * to uint32_t type, data overflow cannot happen.
 * Hence, no error-range checking is performed on the input parameters.
 * Validity of the global GPIO ID is performed in the respective runtime APIs
 * dealing with the GPIO client requests
 *
 * @param[in] ctrl_id    The unique ID of the GPIO controller.
 * @param[in] gpio       The GPIO ID local to the controller.
 *
 * @retval global_gpio_id The global GPIO ID.
 */
static inline uint32_t gpio_global_id(uint8_t ctrl_id,
                                      uint16_t gpio)
{
    return ((uint32_t)ctrl_id << 16) + (uint32_t)gpio;
}

/**
 * @brief Initialize the GPIO controller
 *
 * This function enables the interrupts for the GPIO controller
 * populated through the SoC data and maps them to the generic GPIO
 * interrupt handler. It also registers the input controller along with its data
 * with the GPIO driver. The GPIO driver uses the SoC data provided as part of this function
 * to generate the corresponding register address for the incoming requests.
 * 
 * @param[in] ids       Array of pointer to the controller SoC data.
 * @param[in] num_ctrls Number of GPIO controllers to be initialized. [1 - MAX_GPIO_CONTROLLERS]
 *
 * @retval E_SUCCESS                    For Success
 * @retval E_GPIO_INVALID_GPIO_IRQ      For invalid controller IRQ data
 * @retval E_GPIO_INVALID_CTRL_DATA     NULL pointer to the controller data OR Number
 *                                      of controllers exceeds the maximum limit
 */
error_t tegra_gpio_init(struct tegra_gpio_id **ids, uint32_t num_ctrls);

/**
 * @brief Disable the GPIO interrupts across SC7 entry/power
 * gating the hardware.
 *
 * This function disables the interrupts for the GPIO controllers
 * populated through the SoC data. This function is a NOP for the clients choosing to use
 * custom IRQ handler for the GPIO controller interrupts.
 *
 * @pre GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] ctrl_id ID of the GPIO controller to be suspended. [0 - (MAX_GPIO_CONTROLLERS - 1)]
 *
 * @retval E_SUCCESS                    For Success
 * @retval E_GPIO_INVALID_GPIO_IRQ      For invalid controller IRQ data
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID  Invalid controller ID
 * @retval E_GPIO_INVALID_CTRL_DATA     NULL pointer to the controller data corresponding to input ctrl_id
 */
error_t tegra_gpio_suspend(uint32_t ctrl_id);

/**
 * @brief Enable the GPIO interrupts across SC7 exit/un-power gating
 * the hardware.
 *
 * This function disables the interrupts for the GPIO controller
 * populated through the SoC data.This function is a NOP for the clients choosing to use
 * custom IRQ handler for the GPIO controller interrupts
 *
 * @pre GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] ctrl_id ID of the GPIO controller to be resumed.[0 - (MAX_GPIO_CONTROLLERS - 1)]
 *
 * @retval E_SUCCESS                    For Success
 * @retval E_GPIO_INVALID_GPIO_IRQ      For invalid controller IRQ data
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID  Invalid controller ID
 * @retval E_GPIO_INVALID_CTRL_DATA     NULL pointer to the controller data
 */
error_t tegra_gpio_resume(uint32_t ctrl_id);

/**
 * @brief Configure a GPIO for input mode
 *
 * @pre GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] gpio Global GPIO number. Valid range is set based on the controller data
 *                 set by the client.
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 */
error_t tegra_gpio_direction_in(uint32_t gpio);

/**
 * @brief Configure a GPIO for output mode and set its initial output value.
 *
 * @pre GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] gpio  Global GPIO number. Valid range is based on the 
 *                  controller data set by the client.
 * @param[in] value The value to drive on the GPIO.
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CFQ_REQ        Interrupt/Timestamping
 *                                       function enabled for the GPIO
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 */
error_t tegra_gpio_direction_out(uint32_t gpio,
                                 bool value);

/**
 * @brief Get direction of the GPIO
 *
 * Returns direction of GPIO as an integer value
 *
 * 0: GPIO configured for input mode
 *
 * 1: GPIO configured for output mode.
 *
 * @param[in]  gpio      Global GPIO number.Valid range is based on the
 *                       controller data set by the client.
 * @param[out] gpio_dir  An in/out parameter that captures direction of the GPIO
 *
 * @pre GPIO controller is initialized as part of tegra_gpio_init
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 * @retval E_GPIO_NULL_INPUT_PARAMETER   NULL pointer to the output parameter
 */
error_t tegra_gpio_get_direction(uint32_t gpio,
                                 uint32_t *gpio_dir);

/**
 * @brief Retrieve the raw state of a GPIO.
 *
 * Returns raw value at the pin.
 *
 * false:       State is low.
 *
 * true:        State is high.
 *
 * @param[in]  gpio        Global GPIO number. Valid range is based on
 *                         controller data set by the client
 * @param[out] gpio_val    An in/out parameter that captures the raw value
 *                         at the pin
 *
 * @pre GPIO controller is initialized as part of tegra_gpio_init
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 * @retval E_GPIO_NULL_INPUT_PARAMETER   NULL pointer to the output parameter
 */
error_t tegra_gpio_get_value(uint32_t gpio,
                             bool *gpio_val);

/**
 * @brief Retrieve the state of an output GPIO.
 *
 * Returns raw value at the pin.
 *
 * false:       Output state is low.
 *
 * true:        Output state is high.
 *
 * @pre
 * - GPIO must be configured for output mode
 * - GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in]  gpio        Global GPIO number. Valid range is based on the
 *                         controller data set by the client
 * @param[out] gpio_val    An in/out parameter that captures the raw value
 *                         at the pin
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CFQ_REQ        Output mode not enabled on the GPIO
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 * @retval E_GPIO_NULL_INPUT_PARAMETER   NULL pointer to the output parameter
 */
error_t tegra_gpio_get_output_value(uint32_t gpio,
                                    bool *gpio_val);

/**
 * @brief Retrieve the state of an input GPIO.
 *
 * Returns raw value at the pin
 *
 * false:       Input state is low.
 *
 * true:        Input state is high.
 *
 * @pre
 * - GPIO must be configured for input mode.
 * - GPIO controller should have been initialized as part of tegra_gpio_init
 *
 * @param[in]  gpio        Global GPIO number. Valid range is based on the
 *                         controller data set by the client
 * @param[out] gpio_val    An in/out parameter that captures the raw value
 *                         at the pin
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CFQ_REQ        Output mode enabled on the GPIO
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 * @retval E_GPIO_NULL_INPUT_PARAMETER   NULL pointer to the output parameter
 */
error_t tegra_gpio_get_input_value(uint32_t gpio,
                                   bool *gpio_val);

/**
 * @brief Set the output state for a GPIO.
 *
 * Sets raw value at the pin.
 *
 * Request to drive the GPIO can take one of the following values
 *
 * true:  Drive output state to high
 *
 * false: Driver output state to low
 *
 * @pre
 * - GPIO must be configured for output mode.
 * - GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] gpio  Global GPIO number. Valid range is based on the controller
 *                  data set by the client
 * @param[in] value The value/state to drive on the GPIO.
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CFQ_REQ        Output mode not enabled on the GPIO
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 */
error_t tegra_gpio_set_value(uint32_t gpio,
                             bool value);

/**
 * @brief Disable/enable debounce feature and set required debounce interval
 *
 * For non-zero input debounce interval, the function enables the debounce
 * feature and configures the corresponding register with the new interval.
 *
 * For zero input debounce interval, the function disables the debounce feature
 * and retains the old debounce interval.
 * 
 * @pre
 * - GPIO must be configured for output mode
 * - GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] gpio        Global GPIO number. Valid range is based on the
 *                        controller data set by the client
 * @param[in] debounce_ms The value to program for debounce in milliseconds [0 - MAX_GPIO_DEBOUNCE_INTERVAL].
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CFQ_REQ        Output mode enabled on the GPIO
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 */
error_t tegra_gpio_set_debounce(uint32_t gpio,
                                uint32_t debounce_ms);

/**
 * @brief Set the irq type for a GPIO.
 *
 * @pre
 * - GPIO must be configured for input mode
 * - GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] gpio   Global GPIO number. Valid range is based on the controller
 *                   data set by the client 
 * @param[in] type   Indicates the type based on tegra_gpio_irq_type.
 *                   For valid range refer IRQ_TYPES macros
 * @param[in] level  Indicates the level based on tegra_gpio_irq_level.
 *                   For valid range refer IRQ_LEVEL macros
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CFQ_REQ        Output mode enabled on the GPIO
 * @retval E_GPIO_INVALID_IRQ_LEVEL      Invalid IRQ level
 * @retval E_GPIO_INVALID_IRQ_TYPE       Invalid IRQ type
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 */
error_t tegra_gpio_set_irq_type(uint32_t gpio,
                                tegra_gpio_irq_type type,
                                tegra_gpio_irq_level level);

/**
 * @brief Enable interrupt on the GPIO pin.
 *
 * @pre
 * - GPIO must be configured for input mode
 * - GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] gpio   Global GPIO number. Valid range is based on the controller
 *                   data set by the client
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CFQ_REQ        Output mode enabled on the GPIO
 * @retval E_GPIO_INVALID_GPIO_IRQ       Invalid controller IRQ data 
 * @retval E_GPIO_INAVLID_IRQ_HANDLER    NULL GPIO IRQ handler
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 */
error_t tegra_gpio_enable_irq(uint32_t gpio);

/**
 * @brief Enable the timestamping functionality for a GPIO.
 *
 * This function enables event based monitoring for GPIO interrupts
 * using the HW timestamping engine.
 *
 * @pre
 * - GPIO must be configured for input mode
 * - GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] gpio   Global GPIO number. Valid range is based on the
 *                   controller data set by the client
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CFQ_REQ        Output mode enabled on the GPIO
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 */
error_t tegra_gpio_enable_timestamp(uint32_t gpio);

/**
 * @brief Disable the timestamping functionality for a GPIO.
 *
 * @pre
 * - GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] gpio   Global GPIO number. Valid range is based on the
 *                   controller data set by the client
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 */
error_t tegra_gpio_disable_timestamp(uint32_t gpio);

/**
 * @brief Disable interrupt on a GPIO pin.
 *
 * @pre
 * - GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] gpio   Global GPIO number. Valid range is based on the
 *                   controller data set by the client
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_GPIO_IRQ       Invalid controller IRQ data 
 * @retval E_GPIO_INAVLID_IRQ_HANDLER    NULL GPIO IRQ handler
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 */
error_t tegra_gpio_disable_irq(uint32_t gpio);

/**
 * @brief Register a handler for the GPIO pin interrupt
 *
 * @pre
 * - GPIO must be configured for input mode
 * - GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] gpio      Global GPIO number. Valid range is based on the
 *                      controller data set by the client
 * @param[in] handler   Pointer to the service routine.
 * @param[in] data      opaque data pointer for the service routine.
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CFQ_REQ        Output mode enabled on the GPIO
 * @retval E_GPIO_INVALID_GPIO_IRQ       Invalid controller IRQ data 
 * @retval E_GPIO_INAVLID_IRQ_HANDLER    NULL GPIO IRQ handler
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 */
error_t tegra_gpio_set_irq_handler(uint32_t gpio,
                                   void (*handler)(void *hdata),
                                   void *data);

/**
 * @brief Unregister the handler for a GPIO pin interrupt
 *
 * @pre
 * - GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] gpio  Global GPIO number. Valid range is based on the
 *                  controller data set by the client
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_GPIO_IRQ       Invalid controller IRQ data or
 *                                       interrupt function enabled on the
 *                                       GPIO pin.
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 */
error_t tegra_gpio_clear_irq_handler(uint32_t gpio);

/**
 * @brief Read IRQ status of a GPIO pin
 *
 * @pre
 * - GPIO must be configured for input mode
 * - GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in]  gpio        Global GPIO number. Valid range is based on the
 *                         controller data set by the client
 * @param[out] irq_status  An in/out parameter to save IRQ status of the GPIO
 *                         pin.
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CFQ_REQ        Output mode enabled on the GPIO
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 * @retval E_GPIO_NULL_INPUT_PARAMETER   NULL pointer to the output parameter
 */
error_t tegra_gpio_read_irq_status(uint32_t gpio, bool *irq_status);

/**
 * @brief Clear IRQ status of a GPIO pin
 *
 * @pre
 * - GPIO must be configured for input mode
 * - GPIO controller is initialized as part of tegra_gpio_init
 *
 * @param[in] gpio Global GPIO number. Valid range is based on the
 *                 controller data set by the client
 *
 * @retval E_SUCCESS                     Success
 * @retval E_GPIO_INVALID_GPIO_CTRL_ID   Invalid controller ID
 * @retval E_GPIO_INVALID_GPIO           Invalid GPIO number
 * @retval E_GPIO_INVALID_CFQ_REQ        Output mode enabled on the GPIO
 * @retval E_GPIO_INVALID_CTRL_DATA      NULL pointer to the controller data
 */
error_t tegra_gpio_clear_irq_status(uint32_t gpio);

/**
 * @brief GPIO interrupt handler.
 *
 * This function calls the interrupt handler corresponding to the
 * GPIO pin as mapped by the client using tegra_gpio_set_irq_handler().
 *
 * With static mapping of interrupts, the client shall map this function to
 * the GPIO controller interrupts populated in the SoC data
 *
 * @pre
 * - GPIO controller is initialized as part of tegra_gpio_init.
 *
 * @param[in] data Pointer to the GPIO controller data
 *
 * @return None
 */
void tegra_gpio_irq_handler(void *data);

#endif
