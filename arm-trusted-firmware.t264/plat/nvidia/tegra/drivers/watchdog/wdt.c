/*
 * Copyright (c) 2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <lib/mmio.h>
#include <tegra_def.h>
#include <wdt.h>

#define tke_read_32(reg)	mmio_read_32(TEGRA_TOP_TKE_BASE + (reg))
#define tke_write_32(reg, val)	mmio_write_32(TEGRA_TOP_TKE_BASE + (reg), val);

static uint32_t wdt0_reset_val;

/* Enable the watchdog timer
 * tsc_bit:
 *     The bit position of TSC (Timestamp Counter) that is used as timing
 *     reference. The value is rounded down to the nearest even number
 * num_timer_periods:
 *     The number of timer periods that watchdog expires on
 */
void tegra_enable_wdt(uint32_t tsc_bit, uint32_t num_timer_periods)
{
	uint32_t reg = 0U;

	/* save the reset value of wdt0 */
	wdt0_reset_val = tke_read_32(TKE_TOP_WDT0_WDTCR);

	/* enable IRQ on first expiry */
	reg |= TKE_WDT0_LOCALIRQEN_BIT;

	/* enable full system Power On Reset (level 1b) at 5th expiry */
	reg |= TKE_WDT0_SYSPORRSTEN_BIT;

	/*
	 * reset error threshold to max, so no error is signaled to HSM
	 * at any expiry
	 */
	reg |= (TKE_WDT0_ERRTHRES_MAX << TKE_WDT0_ERRTHRES_SHIFT)
		& TKE_WDT0_ERRTHRES_MASK;

	/*
	 * select TSC[tsc_bit] as timing reference
	 * WDT period is tsc_period * 2^tsc_bit * num_timer_periods
	 * e.g. for TSC running at 1GHz, tsc_period = 1ns,
	 * let tsc_bit = 24, num_timer_periods = 128, so WDT period = 2.15s
	 */
	reg |= TKE_WDT0_TSCREFEN_BIT;
	reg |= ((tsc_bit >> 1U) << TKE_WDT0_TIMERSRC_SHIFT)
		& TKE_WDT0_TIMERSRC_MASK;
	reg |= (num_timer_periods << TKE_WDT0_PERIOD_SHIFT)
		& TKE_WDT0_PERIOD_MASK;

	/* configure the watchdog timer */
	tke_write_32(TKE_TOP_WDT0_WDTCR, reg);

	/* Enable the start counter bit and keep others as 0 */
	reg = TKE_WDT0_STARTCOUNTER_BIT;
	tke_write_32(TKE_TOP_WDT0_WDTCMDR, reg);
}

/* Disable the watchdog timer */
void tegra_disable_wdt(void)
{
	uint32_t reg;

	/* clear StartCounter bit */
	reg = tke_read_32(TKE_TOP_WDT0_WDTCMDR);
	reg &= ~TKE_WDT0_STARTCOUNTER_BIT;
	tke_write_32(TKE_TOP_WDT0_WDTCMDR, reg);

	/* unlock */
	tke_write_32(TKE_TOP_WDT0_WDTUR, WDT_UNLOCK_PATTERN);

	/* disable watchdog */
	reg |= TKE_WDT0_DISABLECOUNTER_BIT;
	tke_write_32(TKE_TOP_WDT0_WDTCMDR, reg);

	/* restore the reset value of wdt0 */
	tke_write_32(TKE_TOP_WDT0_WDTCR, wdt0_reset_val);
}
