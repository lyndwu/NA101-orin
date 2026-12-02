/*
 * Copyright (c) 2025 NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <drivers/delay_timer.h>
#include <lib/mmio.h>
#include <lib/xlat_tables/xlat_tables_v2.h>
#include <tegra_def.h>
#include <tsc_sync.h>

/*
 * 0x1285 is the number of TSC counter value for 512 univ_sec_clk cycles.
 * univ_sec_clk runs at 108Mhz, TSC unit is 1ns, so 512 univ_sec_clk
 * cycles is equivalent to 1000 * 512 / 108 = 0x1285
 */
#define TSC_COUNTER_VAL_FOR_512_CYCLES	0x1285

/* timeout for aligning capture window: 64ms */
#define CAPTURE_TIMEOUT	64000000U

/*******************************************************************************
 * tegra264_mmap_for_tsc_sync
 *
 * This function maps all necessary device apertures for tsc glitch workaround.
 * This should be called before any MMIO access is made.
 ******************************************************************************/
static int32_t tegra264_add_mmap_for_tsc_sync(void)
{
	int32_t  ret;

	ret = mmap_add_dynamic_region(
		TEGRA_TSC_SYSCTR_BASE, TEGRA_TSC_SYSCTR_BASE,
		TEGRA_TSC_SYSCTR_SIZE, MT_DEVICE | MT_RW | MT_SECURE);
	if (ret != 0) {
		return ret;
	}

	ret = mmap_add_dynamic_region(
		TEGRA_TSC_BASE, TEGRA_TSC_BASE,
		TEGRA_TSC_SIZE, MT_DEVICE | MT_RW | MT_SECURE);
	if (ret != 0) {
		return ret;
	}

	ret = mmap_add_dynamic_region(
		TEGRA_RTC2_BASE, TEGRA_RTC2_BASE,
		TEGRA_RTC2_SIZE, MT_DEVICE | MT_RW | MT_SECURE);
	if (ret != 0) {
		return ret;
	}

	ret = mmap_add_dynamic_region(
		TEGRA_TKE_TOP_BASE, TEGRA_TKE_TOP_BASE,
		TEGRA_TKE_TOP_SIZE, MT_DEVICE | MT_RW | MT_SECURE);

	return ret;
}

/*******************************************************************************
 * tegra264_mmap_free_for_tsc_sync
 *
 * This function removes all mappings for device apertures used for tsc glitch
 * workaround. This should be called after all the MMIO accesses are done.
 ******************************************************************************/
static int32_t tegra264_remove_mmap_for_tsc_sync(void)
{
	uint32_t ret;

	ret = mmap_remove_dynamic_region(TEGRA_TSC_SYSCTR_BASE,
						TEGRA_TSC_SYSCTR_SIZE);
	if (ret != 0) {
		return ret;
	}

	ret = mmap_remove_dynamic_region(TEGRA_TSC_BASE, TEGRA_TSC_SIZE);
	if (ret != 0) {
		return ret;
	}

	ret = mmap_remove_dynamic_region(TEGRA_RTC2_BASE, TEGRA_RTC2_SIZE);
	if (ret != 0) {
		return ret;
	}
	ret = mmap_remove_dynamic_region(TEGRA_TKE_TOP_BASE,
						TEGRA_TKE_TOP_SIZE);
	return ret;
}

/*******************************************************************************
 * tegra264_tsc_sync
 *
 * There is a possibility for univ_sec_clk to glitch during SC7, since TSC is
 * directly driven by univ_sec_clk, TSC is affected. A software workaround for
 * this problem is devised. The solution consists two parts, one part runs
 * right before SC7 entry, the other part runs right after SC7 exit. The entry
 * part is implemented in EL3, specifically, in this function. It captures
 * TSC values aligned to one CLK32 rising edge, then saves all the relevant
 * register value in scratch registers. At exit time, resume firmware implements
 * the other half of SW WAR, and uses both currently captured TSC values and
 * saved ones in scratch registers to compute the adjustment required to
 * compensate for errors introduced by univ_sec_clk glitch.
 ******************************************************************************/
void tegra264_wa_univ_sec_clk_glitch(void)
{
	int32_t  ret;
	uint32_t loop, val, capture_status, initial_capture_status;
	uint32_t rising_edge_count, rising_edge_count_prev = 0U;
	uint64_t tsc_cpu_captured; /* captured value of TSC node for CPU */
	uint64_t ar_incr_rate; /* increment rate of always-running CLK32 */
	uint64_t tke_top_captured;
	uint64_t tke_top_shared_1_recapture;
	uint64_t tsc_counter_synced;
	uint64_t shadow_seconds, shadow_seconds_prev = 0U;
	uint64_t shadow_seconds_earliest = 0U;

	ret = tegra264_add_mmap_for_tsc_sync();
	assert(ret == 0);

	/*
	 * Enable CK32 timestamping. We need to use TSC32 which is running
	 * during suspend to calibrate the clock and compensate for glitch
	 */
	val = mmio_read_32(TEGRA_TSC_BASE + TSC_CAPTURE_CONFIG_MISC);
	val &= ~TSC_CAPTURE_CFG_MISC_SRC_MASK;
	val |= TSC_CAPTURE_CFG_MISC_SRC_SEL_CK32; /* select CK32 */
	val |= (TSC_CAPTURE_CFG_MISC_EDGE_RISING << /* select posedge */
					TSC_CAPTURE_CFG_MISC_EDGE_SEL_SHIFT);
	mmio_write_32(TEGRA_TSC_BASE + TSC_CAPTURE_CONFIG_MISC, val);

	/* Enable updates to capture value reg */
	mmio_write_32(TEGRA_TSC_BASE + TSC_CAPTURE_CONTROL_MISC,
					TSC_CAPTURE_CONTROL_UPDATE);

	/*
	 * Enable captures. We need to ensure the capture is done
	 * after one rising edge of TSC32
	 */
	val |= TSC_CAPTURE_CFG_MISC_EN;
	mmio_write_32(TEGRA_TSC_BASE + TSC_CAPTURE_CONFIG_MISC, val);

	/*
	 * initial_capture_status will be used later to check whether capture
	 * has happened at least once
	 */
	initial_capture_status = mmio_read_32(TEGRA_TSC_BASE +
						TSC_CAPTURE_STATUS_MISC);
	initial_capture_status = (initial_capture_status >>
					TSC_CAPTURE_STATUS_MISC_COUNT_SHIFT) &
					TSC_CAPTURE_STATUS_MISC_COUNT_MASK;

	tsc_counter_synced = mmio_read_32(TEGRA_TKE_TOP_BASE +
						TKE_TOP_SHARED_1);
	tsc_counter_synced <<= 32U;
	tsc_counter_synced |= mmio_read_32(TEGRA_TKE_TOP_BASE +
						TKE_TOP_SHARED_0);

	/*
	 * Following loop ensures the timing value is captured after one
	 * rising edge of CLK32 of TSC. The timing value will be saved
	 * in scratch registers later
	 */
	loop = 0U;
	do {
		/*
		 * reading capture_status until it's changed from initial
		 * value
		 */
		capture_status = mmio_read_32(TEGRA_TSC_BASE +
						TSC_CAPTURE_STATUS_MISC);
		capture_status = (capture_status >>
					TSC_CAPTURE_STATUS_MISC_COUNT_SHIFT) &
					TSC_CAPTURE_STATUS_MISC_COUNT_MASK;

		/* Capture value from TKE_TOP_SHARED */
		tke_top_captured = mmio_read_32(TEGRA_TKE_TOP_BASE +
							TKE_TOP_SHARED_1);
		tke_top_captured <<= 32U;
		tke_top_captured |= mmio_read_32(TEGRA_TKE_TOP_BASE +
							TKE_TOP_SHARED_0);
		tke_top_shared_1_recapture = mmio_read_32(TEGRA_TKE_TOP_BASE +
							TKE_TOP_SHARED_1);
		tke_top_shared_1_recapture <<= 32U;

		/*
		 * shadow_seconds is basically a concatenation of RTC2_RTCSSCR
		 * RTC2_RTCMCR. The actual time value is computed from these two
		 * values. The concatenation is done here to simplify
		 * comparison. The resume firmware will compute the actual time
		 * with value saved in scratch space.
		 */
		shadow_seconds = mmio_read_32(TEGRA_RTC2_BASE + RTC2_RTCSSCR_0);
		shadow_seconds <<= 32U;
		shadow_seconds |= mmio_read_32(TEGRA_RTC2_BASE + RTC2_RTCMCR_0);

		/*
		 * rising edge count must change at least once.
		 */
		rising_edge_count = mmio_read_32(TEGRA_RTC2_BASE +
								RTC2_RTCBRCR_0);

		loop++;

		if (loop > 2U) {
			/**
			 * We re-read the TKE_TOP_SHARED_1 to check if TKE overflowed.
			 * If it did, we need to re-run the loop to capture the correct value.
			 * To detect overflow, we re-capture TKE_TOP_SHARED_1 and compare
			 * it with the previously captured value.
			 * If the re-capture is greater, this means TKE_TOP_SHARED_0 overflowed
			 * between our two captures and we need to re-run the loop to
			 * capture the correct value.
			 * Since we have 0'd out the 32-LSBs in the re-capture, the re-capture
			 * should always be less than the previously captured value in the
			 * standard case.
			 */
			if ((rising_edge_count == rising_edge_count_prev) &&
				(capture_status != initial_capture_status) &&
				(shadow_seconds_prev != shadow_seconds_earliest) &&
				(tke_top_captured > tke_top_shared_1_recapture)) {
				break;
			}
		}
		shadow_seconds_earliest = shadow_seconds_prev;
		shadow_seconds_prev = shadow_seconds;
		rising_edge_count_prev = rising_edge_count;
	} while (tke_top_captured < (tsc_counter_synced + CAPTURE_TIMEOUT));

	/* save tke_top_captured */
	mmio_write_32(TEGRA_SCRATCH_BASE + SCRATCH_TSC_CAPTURE_VAL0_MISC,
					(uint32_t)tke_top_captured);
	mmio_write_32(TEGRA_SCRATCH_BASE + SCRATCH_TSC_CAPTURE_VAL1_MISC,
					(uint32_t)(tke_top_captured >> 32U));

	/* save shadow_seconds */
	mmio_write_32(TEGRA_SCRATCH_BASE + SCRATCH_RTC2_RTCMCR_0,
					(uint32_t)shadow_seconds);
	mmio_write_32(TEGRA_SCRATCH_BASE + SCRATCH_RTC2_RTCSSCR_0,
					(uint32_t)(shadow_seconds >> 32U));

	/* save rising_edge_count */
	mmio_write_32(TEGRA_SCRATCH_BASE +
				SCRATCH_RTC2_RTCBRCR_0, rising_edge_count);

	/* save AR_1 (containing 15MSB of increment rate) to scratch register */
	val = mmio_read_32(TEGRA_TSC_BASE + TSC_LOCKING_TSC32_RATE_AR_1);
	mmio_write_32(TEGRA_SCRATCH_BASE +
			SCRATCH_TSC_LOCKING_TSC32_RATE_AR1, val);
	ar_incr_rate = (val & TSC_LOCKING_TSC32_RATE_AR_1_MASK) <<
					TSC_LOCKING_TSC32_RATE_AR_0_MSB;


	/* save AR_0 (containing 20LSB of increment rate) to scratch register */
	val = mmio_read_32(TEGRA_TSC_BASE + TSC_LOCKING_TSC32_RATE_AR_0);
	mmio_write_32(TEGRA_SCRATCH_BASE +
			SCRATCH_TSC_LOCKING_TSC32_RATE_AR0, val);
	ar_incr_rate |= (val & TSC_LOCKING_TSC32_RATE_AR_0_MASK);

	/* disable system counter */
	mmio_write_32(TEGRA_TSC_SYSCTR_BASE + TSC_SYSCTR0_CNTCR, 0U);

	/* read and store tsc_cpu_captured */
	val = mmio_read_32(TEGRA_TSC_BASE + TSC_SOURCE_TN_CAPTURED_CPU_1);
	mmio_write_32(TEGRA_SCRATCH_BASE +
			SCRATCH_TSC_SOURCE_TSC_TN_CAPTURED_CPU1, val);
	tsc_cpu_captured = val;
	tsc_cpu_captured <<= 32;

	val = mmio_read_32(TEGRA_TSC_BASE + TSC_SOURCE_TN_CAPTURED_CPU_0);
	mmio_write_32(TEGRA_SCRATCH_BASE +
			SCRATCH_TSC_SOURCE_TSC_TN_CAPTURED_CPU0, val);
	tsc_cpu_captured |= val;
	tsc_cpu_captured += TSC_COUNTER_VAL_FOR_512_CYCLES;

	/* read and store captured SOC tsc value */
	val = mmio_read_32(TEGRA_TSC_BASE + TSC_SOURCE_TN_CAPTURED_SOC_1);
	mmio_write_32(TEGRA_SCRATCH_BASE +
			SCRATCH_TSC_SOURCE_TSC_TN_CAPTURED_SOC1, val);
	val = mmio_read_32(TEGRA_TSC_BASE + TSC_SOURCE_TN_CAPTURED_SOC_0);
	mmio_write_32(TEGRA_SCRATCH_BASE +
			SCRATCH_TSC_SOURCE_TSC_TN_CAPTURED_SOC0, val);

	/* read and store always-running tsc value */
	val = mmio_read_32(TEGRA_TSC_BASE + TSC_SOURCE_TN_CAPTURED_AR_1);
	mmio_write_32(TEGRA_SCRATCH_BASE +
			SCRATCH_TSC_SOURCE_TSC_TN_CAPTURED_AR1, val);
	val = mmio_read_32(TEGRA_TSC_BASE + TSC_SOURCE_TN_CAPTURED_AR_0);
	mmio_write_32(TEGRA_SCRATCH_BASE +
			SCRATCH_TSC_SOURCE_TSC_TN_CAPTURED_AR0, val);

	/* disable captures */
	val = mmio_read_32(TEGRA_TSC_BASE + TSC_CAPTURE_CONFIG_MISC);
	val &= ~TSC_CAPTURE_CFG_MISC_EN;
	mmio_write_32(TEGRA_TSC_BASE + TSC_CAPTURE_CONFIG_MISC, val);

	/* reprogram CNTCV */
	mmio_write_32(TEGRA_TSC_SYSCTR_BASE + TSC_SYSCTR0_CNTCV0,
						(uint32_t)tsc_cpu_captured);
	mmio_write_32(TEGRA_TSC_SYSCTR_BASE + TSC_SYSCTR0_CNTCV1,
						tsc_cpu_captured >> 32U);

	mmio_write_32(TEGRA_TSC_BASE + TSC_SOURCE_CONFIG_AR, TSC_SRC_CFG_ENABLE);
	mmio_write_32(TEGRA_TSC_BASE + TSC_SOURCE_CONFIG_SOC, TSC_SRC_CFG_ENABLE);
	mmio_write_32(TEGRA_TSC_BASE + TSC_SOURCE_CONFIG_CPU, TSC_SRC_CFG_ENABLE);

	/*
	 * wait 5us so TSC signal reaches clock network edge for BPMP-FW to
	 * process further
	 */
	udelay(5);

	/* remove all the MMIO mappings */
	ret = tegra264_remove_mmap_for_tsc_sync();
	assert(ret == 0);
}
