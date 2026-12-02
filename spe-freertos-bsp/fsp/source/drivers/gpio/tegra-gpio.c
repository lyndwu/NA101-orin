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
#include <stdint.h>                        //for uint32_t
#include <stddef.h>                        //for NULL
#include <stdbool.h>                       //for bool

/* Early FSP headers */
#include <misc/ct-assert.h>                // for CT_ASSERT
#include <soc-common/hw-const.h>           // for MK_U32_CONSTANT

/* Hardware headers */
#include <argpio_sw.h>                     // for GPIO_X_ENABLE_CONFIG_00_0...

/* Late FSP headers */
#include <reg-access/reg-access.h>         // for readl_base_offset, writel_base_offset
#include <irq/safe-irqs.h>                      // for irq_safe_enable, irq_safe_set_handler, ...
#include <misc/bitops.h>                   // for BIT, BIT32, bit_number
#include <misc/macros.h>                   // for START_RFD_BLOCk, END_RFD_BLOCK, INLINE_RFD
#include <error/common-errors.h>           // for E_SUCCESS, error_t
#include <misc/nvrm_drf.h>                 // for NV_FLD_SET_DRF_NUM, NV_DRF_NUM

/* Module headers */
#include <gpio/gpio-error.h>               // For E_GPIO_INVALID_GPIO_IRQ,E_GPIO_INVALID_IRQ_HANDLER
#include <gpio/sections-gpio.h>            // Immune from CT_ASSERT protection
#include <gpio/tegra-gpio.h>               // For tegra_gpio_direction_in.....
#include <gpio/tegra-gpio-priv.h>          // For struct tegra_gpio_id....
#include <processor/tegra-gpio-hw.h>
#include <soc-common/gpio-defs.h>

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
CT_ASSERT(FSP__SOC_COMMON__HW_CONST_H, "Header file missing or invalid.")
CT_ASSERT(FSP__REG_ACCESS__REG_ACCESS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__IRQ__SAFE_IRQS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__BITOPS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__ERROR__COMMON_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__NVRM_DRF_H, "Header file missing or invalid.")
CT_ASSERT(FSP__GPIO__GPIO_ERROR_H, "Header file missing or invalid.")
CT_ASSERT(FSP__GPIO__TEGRA_GPIO_H, "Header file missing or invalid.")
CT_ASSERT(FSP__GPIO__TEGRA_GPIO_PRIV_H, "Header file missing or invalid.")
CT_ASSERT(FSP__PROCESSOR__GPIO_TEGRA_HW_H, "Header file missing or invalid.")
CT_ASSERT(FSP__SOC_COMMON__GPIO_DEFS_H, "Header file missing or invalid.")
#endif

/**
 * @defgroup PRIVATE_DATA
 * @{
 */
/** Maximum number of IRQ types supported by the GPIO */
#define TEGRA_GPIO_IRQ_TYPES    0x4U
/** Maximum number of IRQ levels supported by the GPIO */
#define TEGRA_GPIO_IRQ_LEVELS   0x2U

/* Static global variables saving copy of GPIO SoC data and
number of controllers registered */
static struct tegra_gpio_id **ctrls;
/** Variable to store number of controllers requested by the client */
static uint32_t nctrls;

/** Default mask for bank gpio IRQ */
#define TEGRA_GPIO_IRQ_MASK    0xFFUL
/** @} */


/**
 * @defgroup PRIVATE_API
 * @{
 */
/**
 * @brief Extract a GPIO controller ID from a global GPIO ID.
 *
 * No error-range-checking is performed on the parameters or returned value.
 *
 * @param[in] global_id    The global ID of the GPIO.
 *
 * @retval ctrl_id The GPIO controller ID.
 */
static inline uint32_t gpio_ctrl_id_of_global_id(uint32_t global_id)
{
    return global_id >> 16;
}

/**
 * @brief Extract a controller-relative GPIO ID from a global GPIO ID.
 *
 * No error-range-checking is performed on the parameters or returned value.
 *
 * @param[in] global_id    The global ID of the GPIO.
 *
 * @retval gpio_id The controller-relative GPIO ID of the GPIO.
 */
static inline uint32_t gpio_gpio_id_of_global_id(uint32_t global_id)
{
    return global_id & 0xffffUL;
}

/**
 * @brief Check if the input GPIO ID is valid
 *
 * @param[in] id   Pointer to the GPIO controller data
 * @param[in] gpio Input GPIO number local to the controller
 *
 * @retval true  GPIO is valid
 * @retval false GPIO is invalid
 */

static inline bool gpio_valid(const struct tegra_gpio_id *id,
                              uint32_t gpio)
{
    uint32_t bank = gpio >> MK_U32_CONST(3);
    uint32_t gpio_id = gpio % GPIOS_PER_BANK;

    return (bank < id->bank_count) && (gpio_id < id->num_pins[bank]);
}

/**
 * @brief Generate GPIO register address.
 *
 * @param[in] id          Pointer to the GPIO controller data corresponding to the pin
 * @param[in] bank_gpio   GPIO number local to the SW controller corresponding to the pin
 * @param[in] gpio_regnum Offset of GPIO configuration register relative to
 *                        GPIO_ENABLE_CONFIG_00_0
 *
 * @retval u32_value Absolute address of the GPIO register
 */
static inline uint32_t gpio_reg(const struct tegra_gpio_id *id,
                           uint32_t bank_gpio,
                           uint32_t gpio_regnum)
{
    uint32_t bank = bank_gpio / GPIOS_PER_BANK;
    uint32_t gpio = bank_gpio % GPIOS_PER_BANK;
    uint32_t bank_base = id->bank_bases[bank];

    return id->base_addr + bank_base + (gpio_regnum - GPIO_ENABLE_CONFIG_00_0) +
        (gpio * (GPIO_ENABLE_CONFIG_01_0 - GPIO_ENABLE_CONFIG_00_0));
}

/**
 * @brief Check if GPIO is configured in output/bidirectional mode
 *
 * @param[in] gpio GPIO number local to the SW controller corresponding to the pin
 *
 * @retval true If GPIO is configured in output mode
 * @retval false If GPIO is configured in input mode
 */
SECTION_GPIO_TEXT
static bool is_gpio_direction_out(const struct tegra_gpio_id *id, uint32_t gpio_id)
{
    uint32_t reg, out_en = 0UL;
    volatile uint32_t out_driven = 0UL;
  
    /* Check output enable bit in the GPIO_ENABLE_CONFIG register */
    reg = readl(gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
    out_en = NV_DRF_VAL(GPIO, ENABLE_CONFIG_00, IN_OUT, reg);

#ifdef HAS_GPIO_INOUT_FOR_INMODE
    /* Check output control bit in the GPIO_OUTPUT_CONTROL register */
    reg = readl(gpio_reg(id, gpio_id, GPIO_OUTPUT_CONTROL_00_0));
    out_driven = NV_DRF_VAL(GPIO, OUTPUT_CONTROL_00, GPIO_OUT_CONTROL, reg);
#endif

    return ((out_driven == 0UL) && (out_en != 0UL));
}
/** @} */

SECTION_GPIO_TEXT
error_t tegra_gpio_enable_irq(uint32_t gpio)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    uint32_t                   gpio_bank;
    uint32_t                   gpio_pin;
    uint32_t                   val;
    const struct tegra_gpio_id *id;
    error_t                    err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    /* Return error if GPIO is configured for output mode */
    if (is_gpio_direction_out(id, gpio_id) == true) {
        err = E_GPIO_INVALID_CFQ_REQ;
        goto out;
    }

    gpio_bank = gpio_id / GPIOS_PER_BANK;
    gpio_pin = gpio_id % GPIOS_PER_BANK;

    if (id->isr_status == true) {
        if ((id->irqs == NULL) || (id->nirqs == 0U)) {
            err = E_GPIO_INVALID_GPIO_IRQ;
            goto out;
        } else if (id->gpio_irq_handlers[gpio_id].handler == NULL) {
            err = E_GPIO_INVALID_IRQ_HANDLER;
            goto out;
        } else {
            id->bank_irq_status[gpio_bank] |= (uint8_t)((1UL << gpio_pin) & TEGRA_GPIO_IRQ_MASK);
        }
    }

    val = readl(gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
    val |= NV_DRF_DEF(GPIO, ENABLE_CONFIG_00, INTERRUPT_FUNCTION, ENABLE);
    writel(val, gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_enable_timestamp(uint32_t gpio)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    uint32_t                   val;
    const struct tegra_gpio_id *id;
    error_t                    err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    /* Return error if GPIO is configured for output mode */
    if (is_gpio_direction_out(id, gpio_id) == true) {
        err = E_GPIO_INVALID_CFQ_REQ;
        goto out;
    }

    val = readl(gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
    val |= NV_DRF_DEF(GPIO, ENABLE_CONFIG_00, TIMESTAMPING_FUNCTION, ENABLE);
    writel(val, gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_disable_timestamp(uint32_t gpio)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    uint32_t     val;
    const struct tegra_gpio_id *id;
    error_t      err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    val = readl(gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
    val &= ~NV_DRF_DEF(GPIO, ENABLE_CONFIG_00, TIMESTAMPING_FUNCTION, ENABLE);
    writel(val, gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_disable_irq(uint32_t gpio)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    uint32_t                   gpio_bank;
    uint32_t                   gpio_pin;
    uint32_t     val;
    const struct tegra_gpio_id *id;
    error_t      err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    gpio_bank = gpio_id / GPIOS_PER_BANK;
    gpio_pin = gpio_id % GPIOS_PER_BANK;

    if (id->isr_status == true) {
        if ((id->irqs == NULL) || (id->nirqs == 0U)) {
            err = E_GPIO_INVALID_GPIO_IRQ;
            goto out;
        } else if (id->gpio_irq_handlers[gpio_id].handler == NULL) {
            err = E_GPIO_INVALID_IRQ_HANDLER;
            goto out;
        } else {
            id->bank_irq_status[gpio_bank] &= (uint8_t)((uint32_t)(~(1UL << gpio_pin))
                                                 & TEGRA_GPIO_IRQ_MASK);
        }
    }

    val = readl(gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
    val &= ~NV_DRF_DEF(GPIO, ENABLE_CONFIG_00, INTERRUPT_FUNCTION, ENABLE);
    writel(val, gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_set_irq_type(uint32_t gpio,
                                tegra_gpio_irq_type type,
                                tegra_gpio_irq_level level)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    uint32_t     val;
    const struct tegra_gpio_id *id;
    error_t      err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    /* Return error if GPIO is configured for output mode */
    if (is_gpio_direction_out(id, gpio_id) == true) {
        err = E_GPIO_INVALID_CFQ_REQ;
        goto out;
    }

    if (level >= TEGRA_GPIO_IRQ_LEVELS) {
        err = E_GPIO_INVALID_IRQ_LEVEL;
        goto out;
    }

     if(type >= TEGRA_GPIO_IRQ_TYPES) {
        err = E_GPIO_INVALID_IRQ_TYPE;
        goto out;
     }
    val = readl(gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
    val = NV_FLD_SET_DRF_NUM(GPIO, ENABLE_CONFIG_00, TRIGGER_LEVEL,
                             level, val);
    val = NV_FLD_SET_DRF_NUM(GPIO, ENABLE_CONFIG_00, TRIGGER_TYPE,
                             type, val);
    writel(val, gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));

out:
    return err;
}

/**
 * @addtogroup PRIVATE_API
 * @{
 */
/**
 * @brief Clear interrupt on a GPIO pin
 *
 * @param[in] id   Input GPIO controller data corresponding to the pin
 * @param[in] gpio GPIO number local the SW controller mapped to the pin
 *
 * @retval None
 */
SECTION_GPIO_TEXT
static void tegra_gpio_clear_irq(const struct tegra_gpio_id *id,
                                 uint32_t gpio)
{
    uint32_t val;

    val = NV_DRF_DEF(GPIO, INTERRUPT_CLEAR_00, GPIO_INTERRUPT_CLEAR, CLEAR);
    writel(val, gpio_reg(id, gpio, GPIO_INTERRUPT_CLEAR_00_0));
}
/** @} */

SECTION_GPIO_TEXT
error_t tegra_gpio_clear_irq_status(uint32_t gpio)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    const struct tegra_gpio_id *id;
    error_t      err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    /* Return error if GPIO is configured for output mode */
    if (is_gpio_direction_out(id, gpio_id) == true) {
        err = E_GPIO_INVALID_CFQ_REQ;
        goto out;
    }

    tegra_gpio_clear_irq(id, gpio_id);

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_read_irq_status(uint32_t gpio, bool *irq_status)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    uint32_t                   gpio_pin = gpio_id % GPIOS_PER_BANK;
    uint32_t                   gpio_bank = gpio_id / GPIOS_PER_BANK;
    uint32_t                   val;
    const struct tegra_gpio_id *id;
    error_t      err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (irq_status == NULL) {
        err = E_GPIO_NULL_INPUT_PARAMETER;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    /* Return error if GPIO is configured for output mode */
    if (is_gpio_direction_out(id, gpio_id) == true) {
        err = E_GPIO_INVALID_CFQ_REQ;
        goto out;
    }

    val = readl(id->base_addr + id->bank_bases[gpio_bank] + id->irq_status_offset);
    *irq_status = ((val & (1UL << gpio_pin)) != 0U);

out:
    return err;
}

SECTION_GPIO_TEXT void tegra_gpio_irq_handler(void *data)
{
    const struct tegra_gpio_id *id;
    uint32_t             bank;
    uint32_t             gpio;
    uint32_t             val;

    if (data == NULL) {
        goto irq_exit;
    }

    id = (struct tegra_gpio_id const *)data;
    for (bank = 0; bank < id->bank_count; bank++) {
        if (id->bank_irq_status[bank] == 0U) {
               continue;
        }
        val = readl(id->base_addr + id->bank_bases[bank] + id->irq_status_offset);
        while (val != 0UL) {
            gpio = bit_number(val);
            val &= ~BIT32_FN(gpio);
            gpio += bank * GPIOS_PER_BANK;
            tegra_gpio_clear_irq(id, gpio);
            if (id->gpio_irq_handlers[gpio].handler != NULL) {
                id->gpio_irq_handlers[gpio].handler(
                        id->gpio_irq_handlers[gpio].data);
            }
        }
    }

irq_exit:
    return;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_set_irq_handler(uint32_t gpio,
                                          void (*handler)(void *hdata),
                                          void *data)
{
    uint32_t             ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t             gpio_id = gpio_gpio_id_of_global_id(gpio);
    const struct tegra_gpio_id *id;
    error_t              err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    /* Return error if GPIO is configured for output mode */
    if (is_gpio_direction_out(id, gpio_id) == true) {
        err = E_GPIO_INVALID_CFQ_REQ;
        goto out;
    }

    if ((id->irqs == NULL) || (id->nirqs == 0U)) {
        err = E_GPIO_INVALID_GPIO_IRQ;
        goto out;
    }

    if (handler == NULL) {
        err = E_GPIO_INVALID_IRQ_HANDLER;
        goto out;
    }
    enter_critical();
    id->gpio_irq_handlers[gpio_id].handler = handler;
    id->gpio_irq_handlers[gpio_id].data = data;
    exit_critical();

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_clear_irq_handler(uint32_t gpio)
{
    uint32_t             ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t             gpio_id = gpio_gpio_id_of_global_id(gpio);
    const struct tegra_gpio_id *id;
    uint32_t             val;
    uint32_t             irq_en;
    error_t              err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    if ((id->irqs == NULL) || (id->nirqs == 0U)) {
        err = E_GPIO_INVALID_GPIO_IRQ;
        goto out;
    }

    val = readl(gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
    irq_en = NV_DRF_VAL(GPIO, ENABLE_CONFIG_00, INTERRUPT_FUNCTION, val);
    if (irq_en != 0UL) {
        err = E_GPIO_INVALID_GPIO_IRQ;
        goto out;
    }
    enter_critical();
    id->gpio_irq_handlers[gpio_id].handler = NULL;
    id->gpio_irq_handlers[gpio_id].data = NULL;
    exit_critical();

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_set_debounce(uint32_t gpio,
                                uint32_t debounce_ms)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    uint32_t                   val = 0UL;
    const struct tegra_gpio_id *id;
    error_t                    err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    /* Return error if GPIO is configured for output mode */
    if (is_gpio_direction_out(id, gpio_id) == true) {
        err = E_GPIO_INVALID_CFQ_REQ;
        goto out;
    }

    if (debounce_ms == 0UL) {
        val = readl(gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
        val &= ~NV_DRF_DEF(GPIO, ENABLE_CONFIG_00, DEBOUNCE_FUNCTION, ENABLE);
        writel(val, gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
        goto out;
    }

    val |= NV_DRF_NUM(GPIO, DEBOUNCE_THRESHOLD_00, DEBOUNCE_THRESHOLD, debounce_ms);
    writel(val, gpio_reg(id, gpio_id, GPIO_DEBOUNCE_THRESHOLD_00_0));
    val = readl(gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
    val |= NV_DRF_DEF(GPIO, ENABLE_CONFIG_00, DEBOUNCE_FUNCTION, ENABLE);
    writel(val, gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_direction_in(uint32_t gpio)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    uint32_t                   val;
    const struct tegra_gpio_id *id;
    error_t                    err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    val = readl(gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
    val |=
        NV_DRF_DEF(GPIO, ENABLE_CONFIG_00, GPIO_ENABLE, ENABLE) |
        NV_DRF_DEF(GPIO, ENABLE_CONFIG_00, IN_OUT, IN);
    writel(val, gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));

#ifdef HAS_GPIO_INOUT_FOR_INMODE
    val =
        NV_DRF_DEF(GPIO, X_OUTPUT_CONTROL_00, GPIO_OUT_CONTROL, FLOATED);
    writel(val, gpio_reg(id, gpio_id, GPIO_OUTPUT_CONTROL_00_0));

    val = readl(gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
    val |= NV_DRF_DEF(GPIO, X_ENABLE_CONFIG_00, IN_OUT, OUT);
    writel(val, gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
#endif

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_direction_out(uint32_t gpio,
                                 bool value)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    uint32_t                   val, irq_en, tms_en;
    const struct tegra_gpio_id *id;
    error_t                    err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    val = readl(gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
    irq_en = NV_DRF_VAL(GPIO, ENABLE_CONFIG_00, INTERRUPT_FUNCTION, val);
    tms_en = NV_DRF_VAL(GPIO, ENABLE_CONFIG_00, TIMESTAMPING_FUNCTION, val);

    /* Return error if interrupt or timestamping function is enabled for the GPIO */
    if ((irq_en != 0U) || (tms_en != 0U)) {
        err = E_GPIO_INVALID_CFQ_REQ;
        goto out;
    }

    val =
        NV_DRF_NUM(GPIO, OUTPUT_VALUE_00, GPIO_OUT_VAL, value ? 1UL : 0UL);
    writel(val, gpio_reg(id, gpio_id, GPIO_OUTPUT_VALUE_00_0));

    val =
        NV_DRF_DEF(GPIO, OUTPUT_CONTROL_00, GPIO_OUT_CONTROL, DRIVEN);
    writel(val, gpio_reg(id, gpio_id, GPIO_OUTPUT_CONTROL_00_0));

    val = readl(gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));
    val |=
        NV_DRF_DEF(GPIO, ENABLE_CONFIG_00, GPIO_ENABLE, ENABLE) |
        NV_DRF_DEF(GPIO, ENABLE_CONFIG_00, IN_OUT, OUT);
    writel(val, gpio_reg(id, gpio_id, GPIO_ENABLE_CONFIG_00_0));

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_get_direction(uint32_t gpio, uint32_t *gpio_dir)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    const struct tegra_gpio_id *id;
    error_t                    err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (gpio_dir == NULL) {
        err = E_GPIO_NULL_INPUT_PARAMETER;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    *gpio_dir = is_gpio_direction_out(id, gpio_id) ? 1UL: 0UL;

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_get_output_value(uint32_t gpio,
                                    bool *gpio_val)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    uint32_t                   val;
    const struct tegra_gpio_id *id;
    error_t                    ret = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        ret = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        ret = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        ret = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (gpio_val == NULL) {
        ret = E_GPIO_NULL_INPUT_PARAMETER;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        ret = E_GPIO_INVALID_GPIO;
        goto out;
    }

    if (is_gpio_direction_out(id, gpio_id) == false) {
        ret = E_GPIO_INVALID_CFQ_REQ;
    }
    val = readl(gpio_reg(id, gpio_id, GPIO_OUTPUT_VALUE_00_0));
    *gpio_val = NV_DRF_VAL(GPIO, OUTPUT_VALUE_00, GPIO_OUT_VAL, val) != 0U;

out:
    return ret;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_get_input_value(uint32_t gpio,
                                   bool     *gpio_val)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    uint32_t                   val;
    const struct tegra_gpio_id *id;
    error_t                    ret = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        ret = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        ret = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        ret = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (gpio_val == NULL) {
        ret = E_GPIO_NULL_INPUT_PARAMETER;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        ret = E_GPIO_INVALID_GPIO;
        goto out;
    }

    /* Return error if GPIO is configured for output mode */
    if (is_gpio_direction_out(id, gpio_id) == true) {
        ret = E_GPIO_INVALID_CFQ_REQ;
        goto out;
    }

    val = readl(gpio_reg(id, gpio_id, GPIO_INPUT_00_0));

    *gpio_val = NV_DRF_VAL(GPIO, INPUT_00, GPIO_IN, val) != 0U;

out:
    return ret;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_get_value(uint32_t gpio,
                             bool *gpio_val)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    uint32_t                   val;
    const struct tegra_gpio_id *id;
    error_t                    err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (gpio_val == NULL) {
        err = E_GPIO_NULL_INPUT_PARAMETER;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    if (is_gpio_direction_out(id, gpio_id) == false) {
        val = readl(gpio_reg(id, gpio_id, GPIO_INPUT_00_0));
        *gpio_val = NV_DRF_VAL(GPIO, INPUT_00, GPIO_IN, val) != 0U;
    } else {
        val = readl(gpio_reg(id, gpio_id, GPIO_OUTPUT_VALUE_00_0));
        *gpio_val = NV_DRF_VAL(GPIO, OUTPUT_VALUE_00, GPIO_OUT_VAL, val) != 0U;
    }

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_set_value(uint32_t gpio,
                             bool value)
{
    uint32_t                   ctrl_id = gpio_ctrl_id_of_global_id(gpio);
    uint32_t                   gpio_id = gpio_gpio_id_of_global_id(gpio);
    uint32_t                   val;
    const struct tegra_gpio_id *id;
    error_t                    err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];

    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (!gpio_valid(id, gpio_id)) {
        err = E_GPIO_INVALID_GPIO;
        goto out;
    }

    /* Return error if GPIO is configured for input mode */
    if (is_gpio_direction_out(id, gpio_id) == false) {
        err = E_GPIO_INVALID_CFQ_REQ;
        goto out;
    }

    val =
        NV_DRF_NUM(GPIO, OUTPUT_VALUE_00, GPIO_OUT_VAL, value ? 1UL : 0UL);
    writel(val, gpio_reg(id, gpio_id, GPIO_OUTPUT_VALUE_00_0));

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_suspend(uint32_t ctrl_id)
{
    struct tegra_gpio_id       const *id;
    uint32_t                   i;
    error_t                    err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];
    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if ((id->isr_status == false) || (id->irqs == NULL) || (id->nirqs == 0U)) {
        goto out;
    }

    for (i = 0UL; i < id->nirqs; i++) {
        if (id->irqs[i] == UINT32_MAX) {
            err = E_GPIO_INVALID_GPIO_IRQ;
        }
        if (err == E_SUCCESS) {
            err = irq_safe_disable(id->irqs[i]);
        }
        if (err != E_SUCCESS) {
            break;
        }
    }

out:
    return err;
}

SECTION_GPIO_TEXT
error_t tegra_gpio_resume(uint32_t ctrl_id)
{
    struct tegra_gpio_id       const *id;
    uint32_t                   i;
    error_t                    err = E_SUCCESS;

    if (ctrl_id >= nctrls) {
        err = E_GPIO_INVALID_GPIO_CTRL_ID;
        goto out;
    }

    if (ctrls == NULL) {
        /** Return error if the controllers are not registered using tegra_gpio_init */
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    id = ctrls[ctrl_id];
    if (id == NULL) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if ((id->isr_status == false) || (id->irqs == NULL) || (id->nirqs == 0U)) {
        goto out;
    }

    for (i = 0UL; i < id->nirqs; i++) {
        if (id->irqs[i] == UINT32_MAX) {
            err = E_GPIO_INVALID_GPIO_IRQ;
        }
        if (err == E_SUCCESS) {
            err = irq_safe_disable(id->irqs[i]);
        }
        if (err != E_SUCCESS) {
            break;
        }
    }

out:
    return err;
}

/**
 * @addtogroup PRIVATE_API
 * @{
 */
/**
 * @brief Register input GPIO controller to the driver.
 *
 * If the client chooses to use driver defined generic IRQ handler, this function
 * maps the GPIO controller interrupts to tegra_gpio_irq_handler() for handling
 * interrupt event on the GPIO pins.
 *
 * @param[in] id Input GPIO controller data
 *
 * @retval E_GPIO_INVALID_CTRL_DATA NULL/Invalid controller data
 * @retval E_GPIO_INVALID_GPIO_IRQ  Invalid controller IRQ data
 * @retval E_VIC_INVALID_VECTOR     Invalid controller IRQ mapped to VIC.
 * @retval E_SUCCESS                Input GPIO controller registered successfully
 */
SECTION_GPIO_INIT_TEXT
static error_t tegra_gpio_do_init(struct tegra_gpio_id *id)
{
    uint32_t             i;
    error_t              err = E_SUCCESS;

    if ((id == NULL) || (id->bank_bases == NULL) || (id->num_pins == NULL)) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    if (!id->isr_status) {
        goto out;
    }

    if ((id->irqs == NULL) || (id->nirqs == 0U) || (id->gpio_irq_handlers == NULL) ||
        (id->bank_irq_status == NULL)) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    for (i = 0UL; i < id->nirqs; i++) {
        if (id->irqs[i] == UINT32_MAX) {
            err = E_GPIO_INVALID_GPIO_IRQ;
        }
        if (err == E_SUCCESS) {
            err = irq_safe_set_handler(id->irqs[i], &tegra_gpio_irq_handler, id);
        }
        if (err == E_SUCCESS) {
            err = irq_safe_enable(id->irqs[i]);
        }
        if (err != E_SUCCESS) {
            break;
        }
    }

out:
    return err;
}
/** @} */

SECTION_GPIO_INIT_TEXT
error_t tegra_gpio_init(struct tegra_gpio_id **ids, uint32_t num_ctrls)
{
    uint32_t             i;
    error_t              err = E_SUCCESS;

    if (ids == NULL) {
        err = E_GPIO_NULL_INPUT_PARAMETER;
        goto out;
    }

    if (num_ctrls > MAX_GPIO_CONTROLLERS) {
        err = E_GPIO_INVALID_CTRL_DATA;
        goto out;
    }

    ctrls = ids;
    nctrls = num_ctrls;

    for (i = 0U; i < nctrls; i++) {
        err = tegra_gpio_do_init(ctrls[i]);
        if (err != E_SUCCESS) {
            break;
        }
    }

out:
    return err;
}
