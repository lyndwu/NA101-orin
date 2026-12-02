/*
 * Copyright (c) 2024-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <common/bl_common.h>
#include <common/debug.h>
#include <drivers/delay_timer.h>
#include <errno.h>
#include <lib/mmio.h>
#include <lib/xlat_tables/xlat_tables_v2.h>
#include <slc_ctrl.h>
#include <tegra_def.h>
#include <tegra_platform.h>
#include <unified_logging.h>

/*******************************************************************************
 * Map system-level cache slice ID to memory controller channel ID
 ******************************************************************************/
static uint32_t tegra26x_slc_slice_to_mc_channel(uint32_t slice)
{
	static const uint32_t slc2mc_map[] = {
		 6,  7,  4,  5,
		 2,  3,  0,  1,
		12, 13, 14, 15,
		 8,  9, 10, 11,
	};

	assert(slice < ARRAY_SIZE(slc2mc_map));
	return tegra_chipid_is_t264() ? slice : slc2mc_map[slice];
}

/*******************************************************************************
 * Check if the specified SLC slice is present by reading the
 * MSS disable fuse.
 ******************************************************************************/
bool tegra264_is_slc_slice_present(uint32_t socket, uint32_t slice)
{
	static uint32_t mss_disable = UINT32_MAX;
	uint32_t mc_channel;

	assert(socket < (uint32_t)PLATFORM_SOCKET_COUNT);

	if (mss_disable == UINT32_MAX) {
		mss_disable = mmio_read_32(
			TEGRA_FUSE_BASE
			+ TEGRA_REMOTE_CHIP_MEM_OFFSET(socket)
			+ OPT_MSS_DISABLE) & OPT_MSS_DISABLE_MASK;
	}

	mc_channel = tegra26x_slc_slice_to_mc_channel(slice);
	assert(mc_channel < TEGRA_MC_MAX_CHANNELS_PER_SOCKET);

	return (mss_disable & BIT_32(mc_channel >> 2)) == 0U;
}

/*******************************************************************************
 * Check if the specified SLC slice has its MC channel enabled by reading the
 * MCF channel enable register.
 ******************************************************************************/
static bool is_slc_slice_enabled(uint32_t slc_slice)
{
	static uint32_t enabled_mcf_channels = 0U;
	uint32_t mc_channel;

	assert(slc_slice < SCF_SLICE_ID_MAX);

	mc_channel = tegra26x_slc_slice_to_mc_channel(slc_slice);
	assert(mc_channel < TEGRA_MC_MAX_CHANNELS_PER_SOCKET);

	if (enabled_mcf_channels == 0U) {
		enabled_mcf_channels =
			mmio_read_32(TEGRA_MC_BASE + MCF_CHANNEL_ENABLE)
			& MCF_CHANNEL_ENABLE_MASK;
	}

	return (enabled_mcf_channels & BIT_32(mc_channel)) != 0U;
}

/*******************************************************************************
 * Wait for SCF cache flush finished
 ******************************************************************************/
static int32_t wait_for_scf_cache_flush(void)
{
	uint64_t stat = 0U;
	uint64_t base = TEGRA_MMCRAB_SCC_SLICE_SECURE;
	uint32_t i;
	uint32_t timeout = TIMEOUT_CHECK_SCF_STAT_US;

	/* Check if FSM is done */
	for (i = 0U; i < TEGRA_MC_MAX_CHANNELS_PER_SOCKET; i++) {
		stat = 0U;
		timeout = TIMEOUT_CHECK_SCF_STAT_US;

		if (!is_slc_slice_enabled(i)) {
			continue;
		}

		while ((timeout != 0U) && !(stat & BIT(0))) {
			stat = mmio_read_64( (base + SCC_CREG_FLUSH1_STAT +
				SCC_CREG_SLICE_STRIDE * (uint64_t)(i)) );
			udelay(1);
			timeout--;
		};

		if (timeout == 0U) {
			ERROR("%s: Channel%d slc flush timeout.\n", __func__, i);
			return -ETIMEDOUT;
		}
	}

	return 0;
}

/*******************************************************************************
 * Mapping mss registers for checking slc flush status
 ******************************************************************************/
static uint32_t mmap_mss_registers(void)
{
	uint64_t base = TEGRA_MMCRAB_SCC_SLICE_SECURE;
	uint64_t mmap_addr_align;
	int32_t ret;

	/* Mapping SLC flush status register regions for each slice. */
	for (uint32_t i = 0U; i < TEGRA_MC_MAX_CHANNELS_PER_SOCKET; i++) {
		/* Get page aligned address and map for one page size */
		mmap_addr_align = page_align((base + SCC_CREG_FLUSH1_STAT +
				SCC_CREG_SLICE_STRIDE * (uint64_t)(i)), DOWN);
		ret = mmap_add_dynamic_region(mmap_addr_align,
						mmap_addr_align,
						PAGE_SIZE_4KB,
						MT_DEVICE | MT_RW | MT_SECURE);
		PUBLISH_ERROR_CODE_AND_ASSERT(ERROR_MMAP_MSS_SLICE_REG_FAIL, ret == 0);
	}

	/* Mapping SLC flush global register region */
	base = TEGRA_MMCRAB_SCC_SLICE_SECURE_GLOBAL;

	ret = mmap_add_dynamic_region(base, base, PAGE_SIZE_4KB,
					MT_DEVICE | MT_RW | MT_SECURE);
	PUBLISH_ERROR_CODE_AND_ASSERT(ERROR_MMAP_MSS_GLOBAL_REG_FAIL, ret == 0);

	return ret;
}

/*******************************************************************************
 * Unmapping mss registers after dram digest generated.
 ******************************************************************************/
static uint32_t unmap_mss_registers(void)
{
	uint64_t base = TEGRA_MMCRAB_SCC_SLICE_SECURE;
	uint64_t mmap_addr_align;
	int32_t ret;

	/* Unmapping SLC flush status register regions for each slice. */
	for (uint32_t i = 0U; i < TEGRA_MC_MAX_CHANNELS_PER_SOCKET; i++) {
		/* Get page aligned address and map for one page size */
		mmap_addr_align = page_align((base + SCC_CREG_FLUSH1_STAT +
				SCC_CREG_SLICE_STRIDE * (uint64_t)(i)), DOWN);
		ret = mmap_remove_dynamic_region(mmap_addr_align, PAGE_SIZE_4KB);
		PUBLISH_ERROR_CODE_AND_ASSERT(ERROR_UNMAP_MSS_SLICE_REG_FAIL, ret == 0);
	}

	/* Unmapping SLC flush global register region */
	base = TEGRA_MMCRAB_SCC_SLICE_SECURE_GLOBAL;
	ret = mmap_remove_dynamic_region(base, PAGE_SIZE_4KB);
	PUBLISH_ERROR_CODE_AND_ASSERT(ERROR_UNMAP_MSS_GLOBAL_REG_FAIL, ret == 0);

	return ret;
}

/*******************************************************************************
 * Flush SLC caches before calculate DRAM digest for integrity checks
 ******************************************************************************/
void tegra264_flush_slc(void)
{
	uint64_t base = TEGRA_MMCRAB_SCC_SLICE_SECURE_GLOBAL;
	uint64_t val;
	uint32_t ret;

	/* Memory map mss registers for hw status registers */
	ret = mmap_mss_registers();

	/* flush all ways*/
	val = CTAG_WAY_EN_ALL << CTAG_WAY_EN_SHIFT;
	/* flush all addresses, ignore BOM/TOM settings */
	val |= (FLUSH_ALL_ADDR << FLUSH_ALL_ADDR_SHIFT);
	/* flush both N/NS */
	val |= (FLUSH_NS << FLUSH_NS_SHIFT);
	/* flush and invalidate */
	val |= CMO_CMD_CLEANINV;

	/* Control flush with clean and invalidate */
	mmio_write_64(base + SCC_CREG_FLUSH1_CTRL, val);
	/* Trigger flush */
	mmio_write_64(base + SCC_CREG_FLUSH1_CMD, 1UL);

	/* Wait for flush finished */
	ret = wait_for_scf_cache_flush();
	PUBLISH_ERROR_CODE_AND_ASSERT(ERROR_WAIT_FOR_CACHE_FLUSH_FAIL, ret == 0);

	/* Unmap mss registers */
	ret = unmap_mss_registers();
	(void) ret;
}
