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

#ifndef TKE__TKE_TEGRA_H
#define TKE__TKE_TEGRA_H
#define FSP__TKE__TKE_TEGRA_H                           1

/* Compiler headers */
#include <stdbool.h>
#include <stdint.h>

/* Early FSP headers */
#include <error/common-errors.h>  // for E_SUCCESS, error_t

/* Hardware headers */

/* Late FSP headers */
#include <misc/macros.h>                   // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */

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


/*
 * Declaration for tegra_tke_id that allows the APIs to take a pointer to it
 * without actually defining its contents here.
 */
// IWYU pragma: no_forward_declare tegra_tke_id
struct tegra_tke_id;

/**
 * ISR Callback function - When an interrupt is raised, this function
 * will be called by tegra_tke_isr for the timer that was registered. The
 * callback function is registered during the set-up stage of the timer(function
 * pointer is passed as an argument to the API).
 */
typedef void (*tegra_tke_timer_callback)(void * data);

/**
 * @defgroup TKE_CLOCK TKE clock macros
 * @brief Defines for the available clock sources
 * @{
 */
/** Set TEGRA_TKE_CLK_SRC_USECCNT to 1 MHz */
#define TEGRA_TKE_CLK_SRC_USECCNT       0U
/** Set TEGRA_TKE_CLK_SRC_OSCCNT to clk_m */
#define TEGRA_TKE_CLK_SRC_OSCCNT        1U
/** Set TEGRA_TKE_CLK_SRC_TSC_BIT0 to 31.25 MHz */
#define TEGRA_TKE_CLK_SRC_TSC_BIT0      2U
/** TEGRA_TKE_CLK_SRC_TSC_BIT12 to 7.63 KHz */
#define TEGRA_TKE_CLK_SRC_TSC_BIT12     3U
/** @} */

/**
 * @defgroup TKE_SUPPORTING_MACRO Supporting Macros
 * @brief Defines for other supporting macros
 * @{
 */
/** Maximum divisor for tke timers */
#define TEGRA_TKE_MAX_TIMER 0x20000000UL
/** @} */

/**
 * @brief Initialize TSC and set up TSC to nanosecond conversion.
 *
 */
void tegra_tsc_init(void);

/**
 * @brief Set up and start a Tegra timer.
 *
 * Timer has a PCV counter which starts from one minus the divisor and
 * counts downwards. The interrupt or timer output is triggered when
 * the PCV is 0 and a clock source tick occurs.
 * If the param callback is non-NULL, an interrupt will also be enabled.
 *
 *
 * @param[in] id          The context id struct of the timer block.
 * @param[in] clk_src_sel Clock source used to drive the timer.
 *                        Available CLK sources [0, 3]
 * @param[in] periodic    If true, start timer in periodic mode.
 *                        If false, start timer in one-shot mode.
 * @param[in] divisor     The period of timer in clock source ticks.
 *                        Divisor must be TEGRA_TKE_MAX_TIMER or less.
 * @param[in] callback    The timer expiration callback invoked in irq context.
 * @param[in] data        The parameter to the callback.
 *
 *
 * @retval ERR_TKE_INVALID_INPUT_PARAMETER Invalid input parameter
 * @retval err                             Error codes forwarded from IRQ functions
 * @retval E_SUCCESS                       On success
 */
error_t tegra_tke_set_up_timer(struct tegra_tke_id *id, uint32_t clk_src_sel,
                        bool periodic, uint32_t divisor,
                        tegra_tke_timer_callback callback, void *data);

/**
 * @brief Stop a Tegra timer.
 *
 *
 * @param[in] id        The context id struct of the timer block.
 *
 * @retval err          Error codes forwarded from IRQ functions
 * @retval E_SUCCESS    On success
 */
error_t tegra_tke_stop_timer(const struct tegra_tke_id *id);

/**
 * @brief Get current period counter value of a Tegra timer.
 *
 *
 * @param[in] id        The context id struct of the timer block.
 *
 * @retval				32-bit value indicating Period counter value.
 */
uint32_t tegra_tke_get_pcv(const struct tegra_tke_id *id);

/**
 * @brief Enable the timer interrupt.
 *
 *
 * @param[in] id        The context id struct of the timer block.
 *
 * @retval err          Error codes forwarded from IRQ functions
 * @retval E_SUCCESS    On success
 */
error_t tegra_tke_enable_timer_irq(const struct tegra_tke_id *id);

/**
 * @brief Disable the timer interrupt.
 *
 * @param[in] id        The context id struct of the timer block.
 *
 * @retval err          Error codes forwarded from IRQ functions
 * @retval E_SUCCESS    On success
 */
error_t tegra_tke_disable_timer_irq(const struct tegra_tke_id *id);

/**
 * @brief Clear pending timer interrupt.
 *
 * @param[in] id        The context id struct of the timer block.
 */
void tegra_tke_clear_timer_irq(const struct tegra_tke_id *id);

/**
 * @brief Timer interrupt function.
 *
 * @param[in] tke_id      The context id struct of the timer block.
 */
void tegra_tke_irq(void *tke_id);

/**
 * @brief Get the 64-bit TSC timer from top_tke_base block.
 *
 * @retval	64-bit value indicating current TSC value
 */
uint64_t tegra_tke_get_tsc64(void);

/**
 * @brief Get the TSC timer from top_tke_base block.
 *
 * @param[out] tsc_hi   The upper 32 bits of TSC counter.
 * @param[out] tsc_lo   The lower 32 bits of TSC counter.
 */
void tegra_tke_get_tsc(uint32_t *tsc_hi, uint32_t *tsc_lo);

/**
 * @brief Get the number of microseconds elapsed since given TCS timestamp.
 *
 * Fixed predefined tsc-to-nanoseconds conversion ratio is used.
 *
 * @param[in] prev_tsc_hi    The upper 32 bits of TSC timestamp. [0, UINT32_MAX]
 * @param[in] prev_tsc_low   The lower 32 bits of TSC timestamp. [0, UINT32_MAX]
 *
 * @retval					64-bit value indicating elapsed time in microseconds.
 * @retval					0 on pre-condition not met(only in specific cases mentioned)
 */
uint64_t tegra_tke_get_elapsed_usec(uint32_t prev_tsc_hi, uint32_t prev_tsc_low);

/**
 * @brief Get the usec counter value from top_tke_base.
 *
 * @retval 32-bit value indicating TKE counter value in microseconds
 */
uint32_t tegra_tke_get_usec(void);

/**
 * @brief Get the osc counter value from top_tke_base.
 *
 * @retval 32-bit value indicating OSC counter value.
 */
uint32_t tegra_tke_get_osc(void);

/**
 * @brief Get the low 32 bits of TSC counter value from top_tke_base.
 *
 * @retval 32-bit value indicating Lower 32-bits of TSC Counter value.
 */
uint32_t tegra_tke_get_tsc32(void);

/**
 * @brief Get the current TSC counter value as nanoseconds from top_tke_base.
 *
 * Fixed predefined tsc-to-nanoseconds conversion ratio is used.
 *
 * @retval 64-bit value indicating nanoseconds of TSC Counter value.
 */
uint64_t tegra_tke_get_tsc_ns(void);

/**
 * @brief Converts a TSC timestamp to nanoseconds.
 *
 * Fixed predefined tsc-to-nanoseconds conversion ratio is used.
 *
 * @param[in] tsc Input TSC timestamp value. [0, UINT64_MAX]
 *
 * @retval 64-bit value indicating nanoseconds converted value
 */
uint64_t tegra_tke_tsc_to_ns(uint64_t tsc);

/**
 * @brief Converts nanoseconds to a TSC timestamp.
 *
 * Fixed predefined tsc-to-nanoseconds conversion ratio is used.
 *
 * @param[in] ns Input time in nanoseconds [0, UINT64_MAX]
 *
 * @retval 64-bit value indicating converted TSC timestamp value
 */

uint64_t tegra_tke_ns_to_tsc(uint64_t ns);

/**
 * @brief Set up OS tick timer.
 *
 * @param[in] id            The context id struct of the timer block.
 * @param[in] clk_src       Clock source used to drive the timer.
 *                          Available CLK sources [0, 3]
 * @param[in] divisor       The period of timer in clock source ticks.
 *                          Must be less than or equal to TEGRA_TKE_MAX_TIMER
 *
 * @retval err               Error propogated from tegra_tke_set_up_timer()
 * @retval E_SUCCESS         On success
 */
error_t tegra_tke_set_up_tick(struct tegra_tke_id *id, uint32_t clk_src,
                                uint32_t divisor);

/**
 * @brief get elapsed microseconds
 *
 * @param[in] start         Value of TSC at the start of period [0, UINT64_MAX]
 *
 * @retval                  64-bit value indicating elapsed time in microseconds.
 */
uint64_t tegra_tke_get_elapsed_usecs64(const uint64_t start);

/**
 * @brief Convert a microsecond value to OS tick timer
 *
 * @param[in] value         Value in microseconds to be converted to OS tick timer [0, UINT64_MAX]
 *
 * @retval                  64-bit value indicating Tick value.
 */
uint64_t tegra_tke_convert_usecs_to_ticks(const uint64_t value);

#endif  /* FSP_TKE_TKE_TEGRA_H */
