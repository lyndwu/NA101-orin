/*
 * Copyright (c) 2024-2025, NVIDIA CORPORATION. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch_helpers.h>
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
#include <tegra_memauth.h>
#include <tegra264_private.h>
#include <tegra_sivc.h>

/*****************************************************************************
 * Following are offsets/masks of HSS registers
 *****************************************************************************/
#define HSS_CHANNEL_INTMASK_SCRUB_THRESHOLD_DONE_BIT		BIT(0)
#define HSS_CHANNEL_INTMASK_FIFO_OVERFLOW_BIT			BIT(1)
#define HSS_CHANNEL_INTMASK_CHANNEL_IDLE_BIT			BIT(2)

#define HSS_CHANNEL_INTMASK_ALL_MASKED				U(0)

#define HSS_CHANNEL_STATUS_SCRUB_FIFO_FREE_COUNT_SHIFT		U(5)
#define HSS_CHANNEL_STATUS_SCRUB_FIFO_FREE_COUNT_MASK		U(0x1FF)

#define HSS_CHANNEL_TRAFFIC_CTRL_READ_BIT			BIT(0)
#define HSS_CHANNEL_TRAFFIC_CTRL_WRITE_BIT			BIT(1)
#define HSS_CHANNEL_TRAFFIC_CTRL_OUTSTANDING_REQ_LIMIT_BIT	BIT(4)
#define HSS_CHANNEL_TRAFFIC_CTRL_INTEGRITY_CHECK_BIT		BIT(19)

#define HSS_CHANNEL_PATTERN_ADDRESS_SHIFT			U(12)
#define HSS_CHANNEL_PATTERN_NO_REPEAT_SHIFT			U(4)
#define HSS_CHANNEL_PATTERN_FULL_SHIFT				U(16)

/*****************************************************************************
 * Following are bit defines of HSS registers
 *****************************************************************************/
#define HSS_CHANNEL_CTRL_SCRUB_FIFO_FLUSH_ENABLE_BIT		BIT(5)
#define HSS_CHANNEL_CTRL_MIU_PAUSE_FLUSH_ENABLE_BIT		BIT(4)
#define HSS_CHANNEL_CTRL_RESET_CHANNEL_STATUS_BIT		BIT(3)
#define HSS_CHANNEL_CTRL_RESET_CHANNEL_LOGIC_BIT		BIT(2)
#define HSS_CHANNEL_CTRL_RESET_MIU_STATUS_BIT			BIT(1)
#define HSS_CHANNEL_CTRL_RESET_MIU_LOGIC_BIT			BIT(0)

#define HSS_CHANNEL_CTRL_MIU_PAUSE_FLUSH_DISABLE		U(0x0)
#define HSS_CHANNEL_CTRL_SCRUB_FIFO_FLUSH_DISABLE		U(0x0)

#define MIU_PAUSE_FLUSH_ENABLE		HSS_CHANNEL_CTRL_MIU_PAUSE_FLUSH_ENABLE_BIT
#define SCRUB_FIFO_FLUSH_ENABLE		HSS_CHANNEL_CTRL_SCRUB_FIFO_FLUSH_ENABLE_BIT

#define MIU_PAUSE_FLUSH_DONE_MASK				U(0x8)
#define SCRUB_FIFO_FLUSH_DONE_MASK				U(0x10)

#define HSS_CHANNEL_PATTERN_SIMPLE				U(0)
#define HSS_CHANNEL_PATTERN_NO_REPEAT				U(0)
#define HSS_CHANNEL_PATTERN_FIX_PATTERN				U(3)
#define HSS_CHANNEL_PATTERN_FULL_FIXED_PATTERN			U(5)
#define HSS_CHANNEL_PATTERN_FULL				U(1)

#define HSS_CHANNEL_ADDR_CFG_ADDR_MODE_INCR			U(0x0)
#define HSS_CHANNEL_SCRUB_FIFO_CTRL_START			U(1)

/* Addr bit for [15:6], end addr should set to 0x3FF0000 for whole 64KB page */
#define HSS_CHANNEL_ADDR_PAGE_START_64KB_ALIGN			U(0)
#define HSS_CHANNEL_ADDR_PAGE_END_64KB_ALIGN			U(0x03FF0000)

#define HSS_CHANNEL_SCRUB_CTRL_RESET_SCRUB_COUNTS		U(0x10000)
#define TIMEOUT_CHECK_STAT_US					U(0x3FFFFFF)
#define TIMEOUT_CHECK_FLUSH_US					U(0x3FFFFFF)
#define TIMEOUT_CHECK_FIFO_AVAIL_US				U(2000000)

/* Max number of DRAM range passed from MB2 */
#define PLAT_DRAM_RANGE_MAX					U(1280)
/* Set MIU count for FPGA/SI platform */
#define TEGRA264_FPGA_MIU_COUNT					U(1)
#define TEGRA264_SI_MIU_COUNT					U(8)
/* HASH register numbers in MSS for each MIU */
#define HASH_REG_PER_MIU					U(16)
/* Min FIFO free count before starting the next operation */
#define MIN_FIFO_FREE_COUNT					U(3)
/* Max DRAM Auth Digest entries */
#define MAX_DRAM_AUTH_DIGEST_ENTRIES				(TEGRA264_SI_MIU_COUNT * HASH_REG_PER_MIU)

static struct dram_regions_descriptor *dram_integrity_input_data =
	(struct dram_regions_descriptor *) DRAM_AUTH_PARAM_ADDR;

/*******************************************************************************
 * Reads a 32-bit value from a memory-mapped register.
 * With the offset of the register which is located in the MSS HSS
 * channel 0 base address.
******************************************************************************/
static inline uint32_t tegra264_hss_read_32(uint32_t offset)
{
	return mmio_read_32(TEGRA_MSS_HSS_CHANNEL0_BASE + offset);
}

/*******************************************************************************
 * Writes a 32-bit value to a memory-mapped register.
 * With the offset of the register which is located in the MSS HSS
 * channel 0 base address.
 ******************************************************************************/
static inline void tegra264_hss_write_32(uint32_t offset, uint32_t val)
{
	mmio_write_32(TEGRA_MSS_HSS_CHANNEL0_BASE + offset, val);
}

/*******************************************************************************
 * Get the number of MIU used for DRAM integrity checks
 *
 * This function returns the number of MIU used for DRAM integrity checks. If the
 * system is in FPGA mode, only one MIU is used.
 ******************************************************************************/
static inline uint32_t tegra264_get_miu_count(void)
{
	return ((tegra264_hss_read_32(HSS_CHANNEL_FPGA_MODE) == 1U) ?
			TEGRA264_FPGA_MIU_COUNT : TEGRA264_SI_MIU_COUNT);
}

/*******************************************************************************
 * Get the free count of HSS FIFO.
 ******************************************************************************/
static inline uint32_t get_hss_fifo_free_count(void)
{
	uint32_t val;

	val = tegra264_hss_read_32(HSS_CHANNEL_STATUS);
	val >>= HSS_CHANNEL_STATUS_SCRUB_FIFO_FREE_COUNT_SHIFT;
	val &= HSS_CHANNEL_STATUS_SCRUB_FIFO_FREE_COUNT_MASK;

	return val;
}

/*******************************************************************************
 * Wait for HSS engine FIFO to be free before adding new command entries
 *
 * This function waits for the HSS engine FIFO to be free before adding new
 * command entries. It returns zero on success or a negative error code on
 * failure.
 ******************************************************************************/
static int32_t tegra264_hss_wait_for_fifo_availability(void)
{
	uint32_t timeout = TIMEOUT_CHECK_FIFO_AVAIL_US;
	uint32_t fifo_count;

	/*
	 * Waiting for the HSS engine FIFO to be free with at least HSS_MIN_FIFO_FREE_COUNT entries
	 */
	while (timeout != 0U) {
		fifo_count = get_hss_fifo_free_count();
		if (fifo_count >= HSS_MIN_FIFO_FREE_COUNT) {
			break;
		}
		udelay(1);
		timeout--;
	};

	return ((timeout == 0U) ? -ETIMEDOUT : 0);
}

/*******************************************************************************
 * Wait for HSS status ready
 *
 * This function waits for the HSS status bit to go back to ready. It returns
 * zero on success or a negative error code on failure.
 ******************************************************************************/
int32_t tegra264_hss_wait_until_is_ready(void)
{
	uint32_t timeout = TIMEOUT_CHECK_STAT_US;

	/* Waiting for the status bit back to ready */
	while ((timeout != 0U) && !(tegra264_hss_read_32(HSS_CHANNEL_STATUS) & 1U)) {
		udelay(1);
		timeout--;
	};

	return ((timeout == 0U) ? -ETIMEDOUT : 0);
}

/*******************************************************************************
 * Wait for HSS miu flush ready
 *
 * This function waits for the HSS flush bit to go back to ready. It returns
 * zero on success or a negative error code on failure.
 ******************************************************************************/
static inline uint32_t wait_for_hss_flush_ready(uint32_t flush_type)
{
	uint32_t timeout = TIMEOUT_CHECK_FLUSH_US;

	assert(flush_type == MIU_PAUSE_FLUSH_ENABLE ||
		flush_type == SCRUB_FIFO_FLUSH_ENABLE);

	uint32_t mask = (flush_type == MIU_PAUSE_FLUSH_ENABLE) ?
		MIU_PAUSE_FLUSH_DONE_MASK : SCRUB_FIFO_FLUSH_DONE_MASK;

	/* Waiting for the status bit back to ready */
	while ((timeout != 0U) && !(tegra264_hss_read_32(HSS_CHANNEL_STATUS) & mask)) {
		udelay(1);
		timeout--;
	};

	return ((timeout == 0U) ? -ETIMEDOUT : 0);
}

/*******************************************************************************
 * Pause and flush HSS engine
 *
 * This function pauses and flushes the HSS engine by:
 * 1. Configuring interrupt masks
 * 2. Triggering MIU pause flush
 * 3. Triggering FIFO flush
 *
 * Parameters:
 *   None
 *
 * Return:
 *   0 on success
 *   -ETIMEDOUT if timeout waiting for flush ready
 ******************************************************************************/
static int32_t tegra264_hss_pause_and_flush(void)
{
	uint32_t val = HSS_CHANNEL_INTMASK_ALL_MASKED;
	int32_t ret = 0;

	tegra264_hss_write_32(HSS_CHANNEL_INTMASK, val);

	tegra264_hss_write_32(HSS_CHANNEL_CTRL,
		HSS_CHANNEL_CTRL_MIU_PAUSE_FLUSH_ENABLE_BIT);

	ret = wait_for_hss_flush_ready(MIU_PAUSE_FLUSH_ENABLE);
	if (ret != 0){
		return ret;
	}

	/* Still need to retain CTRL.MIU_PAUSE_FLUSH_ENABLE=ENABLE */
	tegra264_hss_write_32(HSS_CHANNEL_CTRL,
		HSS_CHANNEL_CTRL_MIU_PAUSE_FLUSH_ENABLE_BIT |
		HSS_CHANNEL_CTRL_SCRUB_FIFO_FLUSH_ENABLE_BIT);

	/* Wait for HSS FIFO flush to complete */
	ret = wait_for_hss_flush_ready(SCRUB_FIFO_FLUSH_ENABLE);
	if (ret != 0){
		return ret;
	}

	tegra264_hss_write_32(HSS_CHANNEL_CTRL,
		HSS_CHANNEL_CTRL_RESET_CHANNEL_LOGIC_BIT |
		HSS_CHANNEL_CTRL_RESET_CHANNEL_STATUS_BIT |
		HSS_CHANNEL_CTRL_RESET_MIU_LOGIC_BIT |
		HSS_CHANNEL_CTRL_RESET_MIU_STATUS_BIT);

	tegra264_hss_write_32(HSS_CHANNEL_CTRL,
		HSS_CHANNEL_CTRL_MIU_PAUSE_FLUSH_DISABLE |
		HSS_CHANNEL_CTRL_SCRUB_FIFO_FLUSH_DISABLE);

	return 0;
}

/*******************************************************************************
 * Initialize the HSS hardware for dram integrity checks.
 *
 * This function initializes the HSS hardware for dram integrity checks. It
 * configures the HSS channel, resets the HSS hardware, and sets the
 * addressing mode to increment.
 *
 * If the system is in FPGA mode, the FPGA mode is also configured.
 ******************************************************************************/
static int32_t tegra264_dram_auth_init(void)
{
	uint32_t val = 0U;

#if DRAM_PATROLLING_SUPPORT
	/* Pause and flush HSS engine before using it */
	if (tegra_fsi_fw_is_loaded()) {
		assert(tegra264_hss_pause_and_flush() == 0);
	}
#endif

	/* Set to FPGA mode for FPGA platform */
	if (tegra_platform_is_fpga()) {
		/* configure FPGA mode */
		tegra264_hss_write_32(HSS_CHANNEL_FPGA_MODE, 1U);
	}

	/* configure traffic channel with read-en, write-disable, integity check enabled */
	val = (HSS_CHANNEL_TRAFFIC_CTRL_READ_BIT) |
		(HSS_CHANNEL_TRAFFIC_CTRL_INTEGRITY_CHECK_BIT);
	tegra264_hss_write_32(HSS_CHANNEL_TRAFFIC_CTRL, val);

	/* configure addressing mode to increase mode */
	tegra264_hss_write_32(HSS_CHANNEL_ADDR_CFG, HSS_CHANNEL_ADDR_CFG_ADDR_MODE_INCR);

	/* configure USEC_TICK_COUNT to 0 */
	tegra264_hss_write_32(HSS_CHANNEL_USEC_TICK_COUNT, 0U);

	/* configure CHANNEL_PATTERN with simple, no-repeat, fix full pattern */
	val = HSS_CHANNEL_PATTERN_SIMPLE |
		(HSS_CHANNEL_PATTERN_NO_REPEAT <<
			HSS_CHANNEL_PATTERN_NO_REPEAT_SHIFT) |
		(HSS_CHANNEL_PATTERN_FIX_PATTERN <<
			HSS_CHANNEL_PATTERN_ADDRESS_SHIFT) |
		(HSS_CHANNEL_PATTERN_FULL <<
			HSS_CHANNEL_PATTERN_FULL_SHIFT);
	tegra264_hss_write_32(HSS_CHANNEL_PATTERN, val);

	tegra264_hss_write_32(HSS_CHANNEL_FIXED_DATA_PATTERN, 0U);

	/* configure HSS channel ctrl to reset miu & channel status */
	tegra264_hss_write_32(HSS_CHANNEL_CTRL,
				HSS_CHANNEL_CTRL_RESET_MIU_STATUS_BIT |
				HSS_CHANNEL_CTRL_RESET_CHANNEL_STATUS_BIT);

	/* configure HSS channel scrub ctrl */
	tegra264_hss_write_32(HSS_CHANNEL_SCRUB_CTRL, HSS_CHANNEL_SCRUB_CTRL_RESET_SCRUB_COUNTS);

	/*
	 * Following 2 writes to page start/end registers switch granularity
	 * to 64KB, these registers are configured for address of bit [15:6]
	 */
	tegra264_hss_write_32(HSS_CHANNEL_ADDR_PAGE_START, HSS_CHANNEL_ADDR_PAGE_START_64KB_ALIGN);
	tegra264_hss_write_32(HSS_CHANNEL_ADDR_PAGE_END, HSS_CHANNEL_ADDR_PAGE_END_64KB_ALIGN);

	return tegra264_hss_wait_until_is_ready();
}

/*******************************************************************************
 * Save the HSS hash value for MB2RF to verify them.
 *
 * This function saves the HSS hash value to memory. It reads the hash value from
 * the HSS engine and stores it.
 ******************************************************************************/
static int32_t tegra264_save_hash(void)
{
	uint32_t i, reg, addr;
	uint32_t miu_count = tegra264_get_miu_count();
	int32_t ret;

	ret = tegra264_hss_wait_until_is_ready();
	if (ret == -ETIMEDOUT) {
		return ret;
	}

	/* Read the hash results from registers */
	for (i = 0U; i < miu_count; i++) {
		for (reg = 0U; reg < NUM_HASH_REGS_PER_MIU; reg ++) {
			addr = HSS_CHANNEL_SHA3_HASH + (i * 0x40U) + (reg * 4U);
			assert(((i * NUM_HASH_REGS_PER_MIU) + reg) < MAX_NS_DRAM_AUTH_DIGEST_ENTRIES);
			dram_integrity_input_data->ns_dram_auth_hash[(i * NUM_HASH_REGS_PER_MIU) + reg]
				= tegra264_hss_read_32(addr);
			VERBOSE("hash 0x%08x miu %u, reg %u\n",
				dram_integrity_input_data->ns_dram_auth_hash[(i * NUM_HASH_REGS_PER_MIU) + reg]
				, i, reg);
		}
	}

	return 0;
}

/*******************************************************************************
 * Trigger the HSS hardware engine.
 * This function triggers the HSS hardware engine to start computing the hash.
 ******************************************************************************/
static inline void tegra264_hss_start_hw_engine(void)
{
	/* configure traffic channel with read-en, write-disable and integrity check enabled */
	const uint32_t val = HSS_CHANNEL_TRAFFIC_CTRL_READ_BIT |
			HSS_CHANNEL_TRAFFIC_CTRL_INTEGRITY_CHECK_BIT;
	tegra264_hss_write_32(HSS_CHANNEL_TRAFFIC_CTRL, val);

	/* Start the hardware engine */
	tegra264_hss_write_32(HSS_CHANNEL_SCRUB_FIFO_CTRL, HSS_CHANNEL_SCRUB_FIFO_CTRL_START);
}

/*******************************************************************************
 * Get DRAM authentication parameters from carveout memory
 *
 * 64-bit address of DRAM authentication parameters on success,
 *         0 on invalid parameters
 *
 * This function retrieves DRAM authentication parameters by:
 *         1. Validating dram_integrity_input_data and offset are initialized
 *         2. Reading carveout base address from MC registers
 *         3. Constructing final 64-bit address from base and offset
 *
 * Assumes dram_integrity_input_data global variable is properly initialized
 *        before calling this function
 ******************************************************************************/
static uint64_t tegra264_get_dram_auth_params(void)
{
	uint32_t param_offset;
	uint32_t bom, hi;
	uint64_t dram_integrity_data_addr;

	VERBOSE("dram_integrity_input_data: 0x%lx\n", (uintptr_t)dram_integrity_input_data);

	/* Get the offset from dram_integrity_input_data structure and validate */
	param_offset = dram_integrity_input_data->dram_integrity_data_offset;
	if (param_offset == 0U) {
		return 0;
	}

	VERBOSE("param_offset: 0x%x\n", param_offset);

	/* Read carveout base address registers */
	bom = mmio_read_32(TEGRA_MC_BASE + MC_SECURITY_CARVEOUT_LITE35_BOM_LO);
	hi = mmio_read_32(TEGRA_MC_BASE + MC_SECURITY_CARVEOUT_LITE35_BOM_HI);

	VERBOSE("CO OEM_SC7 bom = 0x%x, hi = 0x%x\n", bom, hi);

	/* Construct 64-bit address with proper type casting */
	dram_integrity_data_addr = (((uint64_t)hi << 32) | bom);

	/* Check for potential overflow before adding offset */
	if (check_uptr_overflow(dram_integrity_data_addr, param_offset)) {
		ERROR("Integer overflow detected when calculating address\n");
		return 0ULL;
	}

	dram_integrity_data_addr += param_offset;

	VERBOSE("dram_integrity_data_addr: 0x%lx\n", dram_integrity_data_addr);

	return dram_integrity_data_addr;
}

/*******************************************************************************
 * Compute the hash for the integrity checks for DRAM regions
 *
 * This function uses the HSS engine to compute the SHA3 hash for the
 * integrity checks  DRAM regions. The HSS engine is configured to compute the
 * hash for start , and the regions are processed in batches.
 ******************************************************************************/
static int32_t tegra264_compute_hash(void)
{
	uint32_t index = 0U;
	uint32_t start, end;
	int32_t ret = 0;
	uint64_t dram_auth_params_addr = 0;
	uint64_t mmap_addr_align = 0;
	struct dram_auth_params_descriptor *dram_auth_params = NULL;

	/* Get DRAM authentication parameters */
	dram_auth_params_addr = tegra264_get_dram_auth_params();
	assert(dram_auth_params_addr != 0ULL);

	VERBOSE("dram_auth_params: 0x%lx\n", (uintptr_t)dram_auth_params_addr);

	/* Align the params address to page boundary for memory mapping */
	mmap_addr_align = page_align((uintptr_t)dram_auth_params_addr, DOWN);
	VERBOSE("mmap_addr_align: 0x%lx\n", mmap_addr_align);

	/* Map for 12KB region and read-only */
	ret = mmap_add_dynamic_region(mmap_addr_align, mmap_addr_align,
			PAGE_SIZE_12KB, MT_DEVICE | MT_RO | MT_SECURE);
	if (ret != 0) {
		ERROR("Failed to map DRAM integrity parameters\n");
		return ret;
	}

	/* Convert to uintptr_t first then to pointer, check alignment for safety */
	uintptr_t params_ptr = (uintptr_t)dram_auth_params_addr;

	/* Ensure address is aligned at least to 8-byte boundary */
	assert((params_ptr & (sizeof(uint64_t) - 1)) == 0);

	dram_auth_params = (struct dram_auth_params_descriptor *)params_ptr;

	VERBOSE("%s dram_auth_params->num_ranges: 0x%x\n", __func__,
						dram_auth_params->num_ranges);

	if (dram_auth_params->num_ranges == 0U) {
		ERROR("No valid DRAM integrity ranges found\n");
		return -EINVAL;
	}

	for (uint32_t count = 0; count < dram_auth_params->num_ranges; count++) {
		VERBOSE("Range[%d] := [%d - %d]\n", count,
			dram_auth_params->range[count].start,
			dram_auth_params->range[count].end);
	}

	/* Configure for each range's start / end address */
	while (index < dram_auth_params->num_ranges - 1U) {
		start = dram_auth_params->range[index].start;
		end = dram_auth_params->range[index].end;

		assert(start <= end);

		/* Wait for the HSS engine FIFO to be free */
		ret = tegra264_hss_wait_for_fifo_availability();
		if (ret != 0) {
			ERROR("Timeout waiting for HSS engine FIFO to be free\n");
			return ret;
		}

		tegra264_hss_write_32(HSS_CHANNEL_ADDR_PAGE_START_64KB, start);
		tegra264_hss_write_32(HSS_CHANNEL_ADDR_PAGE_END_64KB, end);

		/*
		 * Start HSS hardware engine operations
		 */
		tegra264_hss_start_hw_engine();

		index++;
	}

	/* Configure for the last block */
	tegra264_hss_write_32(HSS_CHANNEL_SHA3_LAST_BLOCK, 1U);

	start = dram_auth_params->range[index].start;
	end = dram_auth_params->range[index].end;

	assert(start <= end);

	/* Set the region's start / end address */
	tegra264_hss_write_32(HSS_CHANNEL_ADDR_PAGE_START_64KB, start);
	tegra264_hss_write_32(HSS_CHANNEL_ADDR_PAGE_END_64KB, end);
	/* Trigger hw operations */
	tegra264_hss_start_hw_engine();

	/* Remove memory mapping and check the return status */
	ret = mmap_remove_dynamic_region(mmap_addr_align, PAGE_SIZE_12KB);
	if (ret != 0) {
		ERROR("Failed to remove DRAM integrity parameters memory mapping\n");
		return ret;
	}

	return 0;
}

/*******************************************************************************
 * Disabled SLC policy allocation
 ******************************************************************************/
static void tegra264_scc_policy_alloc_disable(void)
{
	/* Disable SLC policy allocation, This write can be broadcast */
	mmio_write_64(GLOBAL_MSN_SLICE0_SCC_CREG_PWR_CTRL, 1ULL);
}
/*******************************************************************************
 * Grant / Revoke FSI access to HSS channel
 ******************************************************************************/
#if DRAM_PATROLLING_SUPPORT
void tegra264_fsi_modify_hss_access(bool grant_access)
{
	uint64_t mmap_addr_align;
	int32_t ret;

	mmap_addr_align = page_align(CBB_FIREWALL_MSS_HSS_CHANNEL0_BASE, DOWN);
	ret = mmap_add_dynamic_region(mmap_addr_align,
				mmap_addr_align,
				PAGE_SIZE_4KB,
				MT_DEVICE | MT_RW | MT_SECURE);
	assert(ret==0);

	/* Read current control settings */
	const uint64_t base = CBB_FIREWALL_MSS_HSS_CHANNEL0_BASE;
	uint32_t read_ctl = mmio_read_32(base + CBB_FIREWALL_MSS_HSS_CHANNEL_READ_CTL_0);
	uint32_t write_ctl = mmio_read_32(base + CBB_FIREWALL_MSS_HSS_CHANNEL_WRITE_CTL_0);

	VERBOSE("origin read/write control: 0x%x/0x%x\n", read_ctl, write_ctl);

	/* Update FSI access bit */
	const uint32_t fsi_bit = BIT(CBB_FIREWALL_MSS_HSS_CHANNEL_FSI_ACCESS_SHIFT);
	if (grant_access) {
		read_ctl |= fsi_bit;
		write_ctl |= fsi_bit;
	} else {
		read_ctl &= ~fsi_bit;
		write_ctl &= ~fsi_bit;
	}

	VERBOSE("new read/write control: 0x%x/0x%x\n", read_ctl, write_ctl);

	/* Write updated control settings */
	mmio_write_32(base + CBB_FIREWALL_MSS_HSS_CHANNEL_READ_CTL_0, read_ctl);
	mmio_write_32(base + CBB_FIREWALL_MSS_HSS_CHANNEL_WRITE_CTL_0, write_ctl);

	ret = mmap_remove_dynamic_region(mmap_addr_align, PAGE_SIZE_4KB);
	assert(ret==0);
}

/*******************************************************************************
 * Initialize the HSS hardware for DRAM patrolling
 *
 * This function configures the HSS hardware for DRAM patrolling by:
 * - Setting up traffic control parameters (read/write/integrity check)
 * - Configuring addressing mode and timing parameters
 * - Setting up pattern generation for scrubbing
 ******************************************************************************/
void tegra264_hss_patrol_scrubbing_init(void)
{
	uint32_t val = 0U;

	/* configure traffic channel with read-disable, write-en, integity check disable */
	val = HSS_CHANNEL_TRAFFIC_CTRL_WRITE_BIT;
	tegra264_hss_write_32(HSS_CHANNEL_TRAFFIC_CTRL, val);

	/* configure addressing mode to increase mode */
	tegra264_hss_write_32(HSS_CHANNEL_ADDR_CFG, HSS_CHANNEL_ADDR_CFG_ADDR_MODE_INCR);

	/* configure USEC_TICK_COUNT to 'd80 */
	tegra264_hss_write_32(HSS_CHANNEL_USEC_TICK_COUNT, 80U);

	/* configure CHANNEL_PATTERN with simple, no-repeat, fix full pattern */
	val = HSS_CHANNEL_PATTERN_SIMPLE |
		(HSS_CHANNEL_PATTERN_NO_REPEAT <<
			HSS_CHANNEL_PATTERN_NO_REPEAT_SHIFT) |
		(HSS_CHANNEL_PATTERN_FIX_PATTERN <<
			HSS_CHANNEL_PATTERN_ADDRESS_SHIFT) |
		(HSS_CHANNEL_PATTERN_FULL_FIXED_PATTERN <<
			HSS_CHANNEL_PATTERN_FULL_SHIFT);
	tegra264_hss_write_32(HSS_CHANNEL_PATTERN, val);

	tegra264_hss_write_32(HSS_CHANNEL_FIXED_DATA_PATTERN, 0U);

	tegra264_hss_write_32(HSS_CHANNEL_FIXED_BE_PATTERN_LOWER, 0U);
	tegra264_hss_write_32(HSS_CHANNEL_FIXED_BE_PATTERN_UPPER, 0U);
}
#endif

/*******************************************************************************
 * Integrity check for DRAM regions using HSS engine
 *
 * This function uses the HSS engine to perform integrity checks for the DRAM
 * regions. The HSS engine is configured to compute the hash for these DRAM
 * regions. The integrity check DRAM digests are stored into integrity_data
 * structure.
 ******************************************************************************/
void tegra264_check_dram_integrity(void)
{
	int32_t ret;
#if DRAM_PATROLLING_SUPPORT
	/* Check if FSI-FW is loaded before notifications */
	if (tegra_fsi_fw_is_loaded()) {
		/* notify FSI-FW to stop DRAM patrolling */
		tegra264_fsi_notify_hss_ready(TEGRA_ATF_FSI_REQ_BASE, FSI_TZ_MSG_STOP_PATROLLING);
		/* wait for ack */
		tegra264_fsi_wait_for_ack(TEGRA_ATF_FSI_RSP_BASE, FSI_TZ_MSG_STOP_PATROLLING);
		/* Release the HSS permission from FSI */
		tegra264_fsi_modify_hss_access(REVOKE_FSI_ACCESS_TO_HSS);
	}
#endif

	/* data cache synchronization operation on all levels */
	dcsw_op_all(DCCSW);

	/* Disable scc policy allocate */
	tegra264_scc_policy_alloc_disable();
	/* Flush SLC before hash caculations */
	tegra264_flush_slc();

	/* Init HSS hardware */
	ret = tegra264_dram_auth_init();
	assert(ret == 0);

	/* Set the dram integrity check rage and trigger HSS HW */
	ret = tegra264_compute_hash();
	assert(ret == 0);

	/* Read and save hash value */
	ret = tegra264_save_hash();
	assert(ret == 0);

	/* flush dcache for MB2RF to read */
	flush_dcache_range(DRAM_AUTH_PARAM_ADDR, PAGE_SIZE_1KB);
}

#if DRAM_PATROLLING_SUPPORT
/*******************************************************************************
 * Notify FSI-FW that HSS is ready for DRAM patrolling
 *
 * This function writes the handshake pattern and TAG = 1 to the FSI mailbox.
 * It then writes the request to the FSI mailbox.
 ******************************************************************************/
void tegra264_fsi_notify_hss_ready(uint32_t base, uint32_t request)
{
	assert(base != 0ULL);
	assert(IS_PAGE_ALIGNED(base));
	assert(request == FSI_TZ_MSG_HSS_IS_IDLE ||
		request == FSI_TZ_MSG_STOP_PATROLLING);

	/* Write handshake pattern and TAG = 1 */
	assert(base + FSI_HSP_MBOX_TYPE1_TAG_OFFSET < (UINT32_MAX));
	mmio_write_32((uint32_t)base + FSI_HSP_MBOX_TYPE1_TAG_OFFSET, BIT(31));
	assert(base + FSI_HSP_MBOX_TYPE1_DATA_OFFSET < (UINT32_MAX));
	mmio_write_32((uint32_t)base + FSI_HSP_MBOX_TYPE1_DATA_OFFSET, request);
}

/*******************************************************************************
 * Wait for FSI-FW to acknowledge the request
 *
 * This function waits for the FSI-FW to acknowledge the request by reading the
 * handshake pattern and TAG = 1 from the FSI mailbox.
 ******************************************************************************/
void tegra264_fsi_wait_for_ack(uint32_t base, uint32_t request)
{
	uint32_t timeout_count = FSI_MBOX_ACK_TIMEOUT_MAX_USEC;
	uint32_t tag_value, data_value;

	assert(base != 0ULL);
	assert(IS_PAGE_ALIGNED(base));
	assert(request == FSI_TZ_MSG_HSS_IS_IDLE ||
		request == FSI_TZ_MSG_STOP_PATROLLING);

	assert(base + FSI_HSP_MBOX_TYPE1_TAG_OFFSET < (UINT32_MAX));

	do {
		if (timeout_count-- == 0U) {
			WARN("!! %s: (0x%x) handshake fail !!", __func__, base);
			break;
		}

		udelay(1U);
		tag_value = mmio_read_32((uint32_t)(base + FSI_HSP_MBOX_TYPE1_TAG_OFFSET));
		data_value = mmio_read_32((uint32_t)(base + FSI_HSP_MBOX_TYPE1_DATA_OFFSET));
		if ((tag_value & BIT(31)) != 0U) {
			if (data_value == request) {
				break;
			}
		}
	} while ((tag_value & BIT(31)) == 0U);

	VERBOSE("%s: (0x%x) handshake is %s\n", __func__, base,
			(timeout_count == 0U) ? "fail" : "success");
}
#endif
