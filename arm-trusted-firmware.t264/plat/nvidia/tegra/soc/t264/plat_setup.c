/*
 * Copyright (c) 2022-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch_helpers.h>
#include <assert.h>
#include <bl31/bl31.h>
#include <bl31/ehf.h>
#include <bpmp_ipc.h>
#include <common/bl_common.h>
#include <drivers/arm/dsu.h>
#include <drivers/arm/pl011.h>
#include <drivers/console.h>
#include <drivers/wdt.h>
#include <context.h>
#include <lib/el3_runtime/context_mgmt.h>
#include <lib/libfdt/libfdt.h>
#include <lib/mmio.h>
#include <cortex_a57.h>
#include <common/debug.h>
#include <common/fdt_wrappers.h>
#include <denver.h>
#include <drivers/arm/gic600_multichip.h>
#include <drivers/arm/gic_common.h>
#include <drivers/arm/gicv3.h>
#include <bl31/interrupt_mgmt.h>
#include <memctrl.h>
#include <memctrl_v2.h>
#include <plat/common/platform.h>
#include <platform_def.h>
#include <tegra_def.h>
#include <tegra_platform.h>
#include <tegra_private.h>
#include <tegra264_private.h>
#include <tegra264_ras.h>
#include <tegra_sivc.h>
#include <tegra_utc.h>
#include <unified_logging.h>
#if defined(SPD_tzvaultd)
#include <tzvault.h>
#endif
#include <lib/xlat_tables/xlat_tables_v2.h>

/*******************************************************************************
 * Implementation defined for dynamic logging string in dts
 ******************************************************************************/
#define MAX_LOG_LEVEL_STR_LEN		U(8)
/*******************************************************************************
 * Maximum length of the dram-scrubbing-enabled string
 ******************************************************************************/
#define MAX_DRAM_SCRUBBING_ENABLED_STR_LEN	U(5)

#if defined(SPD_tzvaultd)
static uint64_t plat_mpidr_map[] = {
	0, 0x10000, 0x20000, 0x30000, 0x40000, 0x50000, 0x60000, 0x70000,
	0x80000, 0x90000, 0xa0000, 0xb0000, 0xc0000, 0xd0000, UINT64_MAX, UINT64_MAX,
	0x100000000, 0x100010000, 0x100020000, 0x100030000, 0x100040000,
	0x100050000, 0x100060000, 0x100070000, 0x100080000, 0x100090000,
	0x1000a0000, 0x1000b0000, 0x1000c0000, 0x1000d0000, UINT64_MAX,  UINT64_MAX
};
#endif

/*******************************************************************************
 * The Tegra power domain tree has a single system level power domain i.e. a
 * single root node. The first entry in the power domain descriptor specifies
 * the number of power domains at the highest power level.
 ******************************************************************************/
static uint8_t tegra_power_domain_tree_desc[PLAT_NUM_PWR_DOMAINS];

/*******************************************************************************
 * Helper function for checking if the platform is auto
 ******************************************************************************/
static bool tegra264_is_dram_scrubbing_enabled(void)
{
	bl31_plat_params_t *tegra264_plat_params = bl31_get_plat_params();
	return tegra264_plat_params->is_dram_scrubbing_enabled;
}

/*******************************************************************************
 * Helper function to return the socket bitmask, taking into account of
 * socket ID override and C2C link loopback mode.
 ******************************************************************************/
static uint32_t t264_get_socket_bitmask(void)
{
	static uint32_t mask = 0U;
	uint32_t c2c_loopback_mode = 0U;

	if (mask != 0U) {
		return mask;
	}

	mask = mmio_read_32(TEGRA_MC_BASE + MCF_SOCKET_STATUS);

	if (tegra_chipid_is_t264()) {
		c2c_loopback_mode = mmio_read_32(TEGRA_MSS_GPU_HUB_BASE +
						 MSS_C2C_LOOPBACK_MODE);
	}

	/*
	 * On single socket systems the socket fuse counts the GPU Hub as a
	 * secondary socket. Read the C2C loopback register to see if this
	 * is the case and adjust the socket bitmask for single thor usecases.
	 */
	if ((c2c_loopback_mode & BIT_32(0)) == 1U) {
		mask = 1U;
	}

	mask &= GENMASK_32(PLATFORM_SOCKET_COUNT - 1, 0);
	return mask;
}

/*******************************************************************************
 * Helper function to calculate the number of sockets
 ******************************************************************************/
unsigned int t264_get_socket_count(void)
{
	return __builtin_popcount(t264_get_socket_bitmask());
}

/*******************************************************************************
 * This function returns the Tegra default topology tree information.
 ******************************************************************************/
const uint8_t *plat_get_power_domain_tree_desc(void)
{
	unsigned int i = 0;

	/* Root node */
	tegra_power_domain_tree_desc[i++] = U(1);

	/* No. of sockets */
	tegra_power_domain_tree_desc[i++] = PLATFORM_SOCKET_COUNT;

	/* Total no. of clusters */
	for (; i < (PLATFORM_SOCKET_COUNT + 2U); i++) {
		tegra_power_domain_tree_desc[i] = PLATFORM_CLUSTER_COUNT;
	}

	/* No. of CPUs per cluster */
	for (; i < PLAT_NUM_PWR_DOMAINS; i++) {
		tegra_power_domain_tree_desc[i] = PLATFORM_MAX_CPUS_PER_CLUSTER;
	}

	return (const uint8_t *)tegra_power_domain_tree_desc;
}

/*
 * Table of regions to map using the MMU.
 */
static const mmap_region_t tegra_mmap[] = {
	MAP_REGION_FLAT(TEGRA_MISC_BASE, 0x4000U, /* 16KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_FUSE_BASE, 0x20000U, /* 128KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_CAR_RESET_BASE, 0x10000U, /* 64KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_HSP_DBELL_BASE, 0x4000U, /* 16KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_TMRUS_BASE, TEGRA_TMRUS_SIZE, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_UTC_COMMON_ENABLE, 0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_UTC_TX_CLIENT_ENABLE, 0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_UARTA_BASE, 0x10000U, /* 64KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_UARTB_BASE, 0x10000U, /* 64KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_AON_FABRIC_FIREWALL_BASE,  0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_SCRATCH_BASE, 0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_PSC_MBOX_TZ_BASE, 0x2000U, /* 8KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
#if ENABLE_OESP_NOTIFICATION_SUPPORT
	MAP_REGION_FLAT(TEGRA_HPSE_MBOX_TZ_BASE, 0x2000U, /* 8KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_SB_MBOX_TZ_BASE, 0x2000U, /* 8KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
#endif
	/* sections */
	MAP_REGION_FLAT(TEGRA_MC_BASE, 0xD000U, /* 52KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),

#if ENABLE_DRAM_AUTH
	MAP_REGION_FLAT(TEGRA_MMCRAB_MCF_CHANNEL_ENABLE_BASE, 0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_MSS_HSS_CHANNEL0_BASE, 0x10000, /* 64KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
#endif
	MAP_REGION_FLAT(TEGRA_MSS_GPU_HUB_BASE, 0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(UCF_UCH_IH_RAS_MUX, 0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_MMCRAB_IH_TIMER_BASE, 0x10000U, /* 64KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),

#if ENABLE_DRAM_AUTH
	MAP_REGION_FLAT(GLOBAL_MSN_SLICE0_SCC_CREG_PWR_CTRL_BASE, 0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
#endif
#if ENABLE_SC7_MEM_DIGEST
	MAP_REGION_FLAT(TEGRA_SEU1_SE0_BASE, 0x5000U, /* 20KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
#endif

	MAP_REGION_FLAT(TEGRA_GICD_BASE, 0x10000U, /* 64KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	/* Map four 64KB GICR frames (RD_base, SGI_base, VLPI_base and Reserved) */
	MAP_REGION_FLAT(TEGRA_GICR_BASE, (PLATFORM_CORE_COUNT * 0x40000U),
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_GICFMU_BASE, 0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),

#if ENABLE_WDT
	MAP_REGION_FLAT(TEGRA_TOP_TKE_WDT0_BASE, 0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
#endif

#if ENABLE_FSI_ERROR_REPORTING
	MAP_REGION_FLAT(TEGRA_ATF_FSI_MBOX_BASE, 0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
#endif

#if DRAM_PATROLLING_SUPPORT
	/* FSI RSP region, skip FSI REQ region as it's the same as FSI_MBOX_BASE */
	MAP_REGION_FLAT(TEGRA_ATF_FSI_RSP_BASE, 0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
#endif

#if PLATFORM_SOCKET_COUNT > 1
	MAP_REGION_FLAT(TEGRA_FUSE_BASE + TEGRA_REMOTE_CHIP_MEM_OFFSET(1),
			0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_HSP_DBELL_BASE + TEGRA_REMOTE_CHIP_MEM_OFFSET(1),
			0x4000U, /* 16KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_PSC_MBOX_TZ_BASE + TEGRA_REMOTE_CHIP_MEM_OFFSET(1),
			0x2000U, /* 8KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_MC_BASE + TEGRA_REMOTE_CHIP_MEM_OFFSET(1), 0xD000U, /* 52KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(UCF_UCH_IH_RAS_MUX + TEGRA_REMOTE_CHIP_MEM_OFFSET(1),
			0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_MMCRAB_IH_TIMER_BASE + TEGRA_REMOTE_CHIP_MEM_OFFSET(1),
			0x10000U, /* 64KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_GICD_BASE + TEGRA_REMOTE_CHIP_MEM_OFFSET(1),
			 0x10000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	/* Map four 64KB GICR frames (RD_base, SGI_base, VLPI_base and Reserved) */
	MAP_REGION_FLAT(TEGRA_GICR_BASE + TEGRA_REMOTE_CHIP_MEM_OFFSET(1),
			(PLATFORM_CORE_COUNT * 0x40000U),
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
	MAP_REGION_FLAT(TEGRA_GICFMU_BASE + TEGRA_REMOTE_CHIP_MEM_OFFSET(1),
			0x1000U, /* 4KB */
			(uint8_t)MT_DEVICE | (uint8_t)MT_RW | (uint8_t)MT_SECURE),
#endif
	{0}
};

/*******************************************************************************
 * Set up the pagetables as per the platform memory map & initialize the MMU
 ******************************************************************************/
const mmap_region_t *plat_get_mmio_map(void)
{
	/* MMIO space */
	return tegra_mmap;
}

/*******************************************************************************
 * Handler to get the System Counter Frequency
 ******************************************************************************/
uint32_t plat_get_syscnt_freq2(void)
{
	/*
	 * The TSC is implemented as a 32ns timer, but the SW expects the
	 * system time to be a nanosecond timer. To achieve this 5 LSB zeros
	 * are appended to the TSC value in the Cluster logic to make it
	 * as a 1ns timer.
	 */
	return U(31250000) << 5U;
}

/*******************************************************************************
 * Maximum supported UART controllers
 ******************************************************************************/
#define T264_MAX_UART_PORTS		2
#define T264_UART_UTC			0xff

/*******************************************************************************
 * This variable holds the UART port base addresses
 ******************************************************************************/
static uint32_t t264_uart_addresses[T264_MAX_UART_PORTS + 1] = {
	0,	/* undefined - treated as an error case */
	TEGRA_UARTA_BASE,
	TEGRA_UARTB_BASE
};

#if defined(SPD_tzvaultd)
uint64_t plat_get_tzvault_shmem_base_nonsecure(void)
{
	uint64_t base = 0U, size;

	/* Read the shmem aperture size */
	size = mmio_read_32(TEGRA_MC_BASE + MC_INTERWORLD_IVC_BASE_SIZE);
	size = (uint64_t)(size << 17) | (size >> (32 - 17));
	PUBLISH_ERROR_CODE_AND_ASSERT(ERROR_TZVAULT_BELOW_SIZE, size >= TZVAULT_NS_MAX_GLOBAL_CTX_SIZE);

	/* Read the shmem aperture base */
	base = (uint64_t)mmio_read_32(TEGRA_MC_BASE + MC_INTERWORLD_IVC_BASE_LO);
	base |= ((uint64_t)mmio_read_32(TEGRA_MC_BASE + MC_INTERWORLD_IVC_BASE_HI) << 32);
	PUBLISH_ERROR_CODE_AND_ASSERT(ERROR_TZVAULT_NULL_BASE_ADDR, base != 0U);

	/*
	 * shmem base is located at the end of the aperture, set the shmem base
	 * start 4MB from the end
	 */
	base += (size - TZVAULT_NS_MAX_GLOBAL_CTX_SIZE);

	return base;
}

uint64_t plat_get_tzvault_shmem_base_secure(void)
{
	const bl31_plat_params_t *params_from_bl2 = bl31_get_plat_params();

	assert(!check_uptr_overflow(params_from_bl2->tzdram_base,
				    params_from_bl2->tzdram_size));

        uint64_t tzdram_base = params_from_bl2->tzdram_base;
        uint64_t tzdram_end = tzdram_base + params_from_bl2->tzdram_size;

	assert(tzdram_end >= TZVAULT_S_MAX_GLOBAL_CTX_SIZE);

	/* return last 1MB of tzdram for the global secure context */
	return (tzdram_end - TZVAULT_S_MAX_GLOBAL_CTX_SIZE);
}
#endif

static void plat_enable_pl011_console(int32_t id)
{
	if ((id <= 0) || (id > T264_MAX_UART_PORTS)) {
		return;
	}

	static console_t uart_console;
	uint32_t console_clock = 0U;
	/*
	 * Reference clock used by the FPGAs is a lot slower.
	 */
	if (tegra_platform_is_fpga()) {
		console_clock = TEGRA_BOOT_UART_CLK_13_MHZ;
	} else {
		console_clock = TEGRA_BOOT_UART_CLK_408_MHZ;
	}

	(void)console_pl011_register(t264_uart_addresses[id],
				     console_clock,
				     TEGRA_CONSOLE_BAUDRATE,
				     &uart_console);
	console_set_scope(&uart_console, CONSOLE_FLAG_BOOT |
		CONSOLE_FLAG_RUNTIME | CONSOLE_FLAG_CRASH);
}

void plat_enable_utc_console(void)
{
	static console_t uart_console;
	int32_t ret = console_utc_register(&uart_console);
	if (ret == 1) {
		console_set_scope(&uart_console, CONSOLE_FLAG_BOOT |
			CONSOLE_FLAG_RUNTIME | CONSOLE_FLAG_CRASH);
	}
}

/*******************************************************************************
 * Enable console corresponding to the console ID
 ******************************************************************************/
void plat_enable_console(int32_t id)
{
	if (id == T264_UART_UTC) {
		plat_enable_utc_console();
	} else {
		plat_enable_pl011_console(id);
	}
}

/*******************************************************************************
 * Return pointer to the bpmp_ipc_data
 ******************************************************************************/
static struct bpmp_ipc_platform_data bpmp_ipc[PLATFORM_SOCKET_COUNT];

static void plat_bpmp_ipc_carveout_init(void)
{
	uint32_t socket;
	uint32_t platform_socket_count = t264_get_socket_count();

	/* read scratch 18 for BPMP IPC carveout address */
	for (socket = 0U; socket < platform_socket_count; socket++) {
		uint64_t lo_base = (uint64_t)mmio_read_32(TEGRA_MC_BASE +
					MC_GSC18_BOM_LO +
					TEGRA_REMOTE_CHIP_MEM_OFFSET(socket));
		uint64_t hi_base = (uint64_t)mmio_read_32(TEGRA_MC_BASE +
					MC_GSC18_BOM_HI +
					TEGRA_REMOTE_CHIP_MEM_OFFSET(socket));
		uint64_t tx_base = ((hi_base << 32U) | lo_base);
		if (tx_base > TEGRA_DRAM_BASE) {
			bpmp_ipc[socket].bpmp_ipc_tx_base = tx_base +
					TEGRA_REMOTE_CHIP_MEM_OFFSET(socket);
			bpmp_ipc[socket].bpmp_ipc_rx_base = tx_base +
					TEGRA_BPMP_IPC_CH_MAP_SIZE +
					TEGRA_REMOTE_CHIP_MEM_OFFSET(socket);
			bpmp_ipc[socket].bpmp_ipc_map_size =
					TEGRA_BPMP_IPC_CH_MAP_SIZE;
			int32_t ret = mmap_add_dynamic_region(
					bpmp_ipc[socket].bpmp_ipc_tx_base,
					bpmp_ipc[socket].bpmp_ipc_tx_base,
					(TEGRA_BPMP_IPC_CH_MAP_SIZE * 2), /* 8KB size */
					MT_DEVICE | MT_RW | MT_SECURE);
			PUBLISH_ERROR_CODE_AND_ASSERT(ERROR_MMAP_BPMP_IPC, ret == 0);
		} else {
			ERROR("Invalid BPMP IVC base address: 0x%lx\n", tx_base);

			/* this shall never happen on silicon */
			PUBLISH_ERROR_CODE_AND_ASSERT(ERROR_IVALID_IVC_ADDR, !tegra_platform_is_silicon());
		}
	}
}

struct bpmp_ipc_platform_data *plat_get_bpmp_ipc_data(void)
{
	static bool initialized = false;

	if (!initialized) {
		plat_bpmp_ipc_carveout_init();
		initialized = true;
	}

	return bpmp_ipc;
}

#if defined(SPD_tzvaultd)
/*******************************************************************************
 * Initializes interworld shared memory with enabled cores and corresponding
 * MPIDRs.
 ******************************************************************************/
static void tegra_iw_shared_mpidr_map_init(void)
{
	uint64_t shmem_base_nonsecure = plat_get_tzvault_shmem_base_nonsecure();
	uint64_t *mpidr_map = ((struct global_context_nonsecure *)(uintptr_t)shmem_base_nonsecure)->mpidr_map;

	CASSERT(PLATFORM_CORE_COUNT <= TZVAULT_IW_MAX_CPUS,
			assert_valid_tzvault_max_cpus_mismatch);

	/*
	 * TZVAULT_IW_MAX_CPUS may not match PLATFORM_CORE_COUNT, so initialize
	 * the array first before updating the MPIDRs for valid cores
	 */

	for (uint32_t i = 0U; i < TZVAULT_IW_MAX_CPUS; i++) {
		mpidr_map[i] = UINT64_MAX;
	}

	for (uint32_t i = 0U; i < PLATFORM_CORE_COUNT; i++) {
		if (plat_is_secondary_present(plat_mpidr_map[i])) {
			mpidr_map[i] = plat_mpidr_map[i];
		}
	}
	flush_dcache_range((uintptr_t)mpidr_map, sizeof(mpidr_map[0U]) * TZVAULT_IW_MAX_CPUS);
}
#endif

/*******************************************************************************
 * Handler for early platform setup
 ******************************************************************************/
void plat_early_platform_setup(void)
{
	int32_t ret;
	uint32_t num_cpus_per_socket = PLATFORM_CLUSTER_COUNT *
			PLATFORM_MAX_CPUS_PER_CLUSTER;

#if ENABLE_WDT
	/* Enable watchdog timer */
	tegra_enable_wdt(WDT_TSC_BIT, WDT_NUM_TIMER_PERIODS);
#endif

	/* Init ERROR code for logging */
	PUBLISH_ERROR_CODE(ERROR_INITIAL_VALUE);

	/* Setup PPU */
	ret = dsu_ppu_setup(TEGRA_SOCKET0_PPU_BASE, TEGRA_PER_SOCKET_PPU_SIZE,
			    num_cpus_per_socket, t264_get_socket_count());
	PUBLISH_ERROR_CODE_AND_ASSERT(ERROR_DSU_PPU_SETUP_FAIL, ret == 0);

#if defined(SPD_tzvaultd)
	uint64_t __unused shmem_base_nonsecure;
	uint64_t __unused shmem_base_secure;

	/* retrieve the secure shared memory region used by TzVault and HV */
	shmem_base_secure = plat_get_tzvault_shmem_base_secure();

	/* map the last 1MB of tzdram for using it as secure shmem region */
	mmap_add_region(shmem_base_secure, shmem_base_secure,
			TZVAULT_S_MAX_GLOBAL_CTX_SIZE,
			(uint8_t)MT_MEMORY | (uint8_t)MT_RW | (uint8_t)MT_SECURE);

	/* retrieve the non secure shared memory region used by TzVault */
	shmem_base_nonsecure = plat_get_tzvault_shmem_base_nonsecure();

	/* map the GSC for using it as non secure shmem region */
	mmap_add_region(shmem_base_nonsecure, shmem_base_nonsecure,
		TZVAULT_NS_MAX_GLOBAL_CTX_SIZE, /* 4MB */
		MT_MEMORY | MT_RW | MT_NS);

#endif

#if ENABLE_DRAM_AUTH
	/* map the 4KB region for SC7 parameters and hash value storage */
	mmap_add_region(DRAM_AUTH_PARAM_MAP_ADDR, DRAM_AUTH_PARAM_MAP_ADDR,
		PAGE_SIZE_4KB,
		MT_MEMORY | MT_RW | MT_SECURE);
#endif

#if ENABLE_TEGRA_TRNG_POOL
	/*
	* Initialize TRNG pool with the values passed by the previous
	* bootloader
	*/
	if (tegra264_initialize_trng_pool() < 0) {
		WARN("TRNG pool initialization failed\n");
	}
#else
	ERROR("TRNG pool is not implemented\n");
#endif

	/* Release GSC's used by MB2, set before MMU enabled */
	plat_memctrl_program_gsc();

	PUBLISH_PROGRESS_CODE(PROGRESS_EARLY_PLAT_SETUP_DONE);
}

/*******************************************************************************
 * extended PPI priority for the NV wake timer
 ******************************************************************************/
#define PLAT_TEGRA_WAKE_TIMER_PRI	U(0x50)

/******************************************************************************
 * On a GICv3 system, use Group0 interrupts as secure interrupts
 *****************************************************************************/
static const __unused interrupt_prop_t t264_interrupt_props[] = {
	INTR_PROP_DESC(TEGRA264_RAS_PPI_ERI, PLAT_RAS_PRI,
			INTR_GROUP0, GIC_INTR_CFG_LEVEL),
	INTR_PROP_DESC(TEGRA264_RAS_PPI_FHI, PLAT_RAS_PRI,
			INTR_GROUP0, GIC_INTR_CFG_LEVEL),
	INTR_PROP_DESC(TEGRA264_SGI_15_IRQ, PLAT_TEGRA_WDT_PRIO,
                        INTR_GROUP0, GIC_INTR_CFG_EDGE),
	INTR_PROP_DESC(TEGRA264_RAS_SPI_SMMU0, PLAT_RAS_PRI,
			INTR_GROUP0, GIC_INTR_CFG_LEVEL),
	INTR_PROP_DESC(TEGRA264_RAS_SPI_SMMU1, PLAT_RAS_PRI,
			INTR_GROUP0, GIC_INTR_CFG_LEVEL),
	INTR_PROP_DESC(TEGRA264_RAS_SPI_SMMU2, PLAT_RAS_PRI,
			INTR_GROUP0, GIC_INTR_CFG_LEVEL),
	INTR_PROP_DESC(TEGRA264_RAS_SPI_SMMU3, PLAT_RAS_PRI,
			INTR_GROUP0, GIC_INTR_CFG_LEVEL),
	INTR_PROP_DESC(TEGRA264_RAS_SPI_SMMU4, PLAT_RAS_PRI,
			INTR_GROUP0, GIC_INTR_CFG_LEVEL),
	INTR_PROP_DESC(TEGRA_SDEI_SGI_PRIVATE, PLAT_SDEI_CRITICAL_PRI,
			INTR_GROUP0, GIC_INTR_CFG_EDGE),
	INTR_PROP_DESC(TEGRA_TIMER_PPI_PRIVATE, PLAT_TEGRA_WAKE_TIMER_PRI,
			INTR_GROUP0, GIC_INTR_CFG_LEVEL),
#if ENABLE_TEGRA_RIST
	INTR_PROP_DESC(TEGRA264_RIST_TRIGGER_IRQ_0, PLAT_TEGRA_RIST_PRI,
			INTR_GROUP0, GIC_INTR_CFG_LEVEL),
	INTR_PROP_DESC(TEGRA264_RIST_TRIGGER_IRQ_1, PLAT_TEGRA_RIST_PRI,
			INTR_GROUP0, GIC_INTR_CFG_LEVEL),
	INTR_PROP_DESC(TEGRA264_RIST_COMPLETE_IRQ_0, PLAT_TEGRA_RIST_PRI,
			INTR_GROUP0, GIC_INTR_CFG_LEVEL),
	INTR_PROP_DESC(TEGRA264_RIST_COMPLETE_IRQ_1, PLAT_TEGRA_RIST_PRI,
			INTR_GROUP0, GIC_INTR_CFG_LEVEL)
#endif
};

/******************************************************************************
 * GIC700 multi-chip configuration settings for GICD and GICR
 *****************************************************************************/
static uintptr_t t264_multichip_gicr_frames[PLATFORM_SOCKET_COUNT + 1];
static struct gic600_multichip_data __unused t264_gic_multichip_data = {
	.rt_owner_base = TEGRA_GICD_BASE,
	.rt_owner = 0,
};

/*******************************************************************************
 * Initialize the GIC and SGIs
 ******************************************************************************/
void plat_gic_setup(void)
{
	uint32_t __unused platform_socket_count = t264_get_socket_count();
	uint32_t platform_socket_mask = mmio_read_32(TEGRA_MC_BASE + MCF_SOCKET_STATUS);
	multichip_spi_ids_desc_t platform_spi_ids[PLATFORM_SOCKET_COUNT] = {
		{TEGRA_GICD_BASE, 32, 4127}, /* Socket 0 */
#if PLATFORM_SOCKET_COUNT > 1
		{TEGRA_GICD_BASE + TEGRA_REMOTE_CHIP_MEM_OFFSET(1), 4128, 5119} /* Socket 1 */
#endif
	};
	tegra_gic_setup(t264_interrupt_props, ARRAY_SIZE(t264_interrupt_props));

	/*
	 * Update GICR frame addresses and chip addresses for multi-socket
	 * boards.
	 */
	uint32_t j = 0U;
	for (uint32_t i = 0U; i < (uint32_t)PLATFORM_SOCKET_COUNT; i++) {
		if ((platform_socket_mask & BIT(i)) != 0U) {
			t264_multichip_gicr_frames[j] = TEGRA_GICR_BASE +
				TEGRA_REMOTE_CHIP_MEM_OFFSET(i);
			t264_gic_multichip_data.chip_addrs[j] = i;
			t264_gic_multichip_data.spi_ids[j].gicd_base =
				platform_spi_ids[i].gicd_base;
			t264_gic_multichip_data.spi_ids[j].spi_id_min =
				platform_spi_ids[i].spi_id_min;
			t264_gic_multichip_data.spi_ids[j].spi_id_max =
				platform_spi_ids[i].spi_id_max;

			assert(j < (uint32_t)PLATFORM_SOCKET_COUNT);
			j++;
		}
	}

#if PLATFORM_SOCKET_COUNT > 1
	if (platform_socket_count > 1U) {
		/* Register GICR frames for all sockets */
		t264_multichip_gicr_frames[platform_socket_count] = UL(0);
		tegra_gicv3_override_gicr_frames(t264_multichip_gicr_frames);

		/* Enable GIC multi-chip support */
		t264_gic_multichip_data.chip_count = platform_socket_count;
		gic600_multichip_init(&t264_gic_multichip_data);
	}
#endif

	/* initialize the GICD and GICR */
	tegra_gic_init();

	/*
	 * Initialize the FIQ handler only if the platform supports any
	 * FIQ interrupt sources.
	 */
	tegra_fiq_handler_setup();

	PUBLISH_PROGRESS_CODE(PROGRESS_PLAT_GIC_SETUP_DONE);
}

/*******************************************************************************
 * Return pointer to the BL31 params from previous bootloader
 ******************************************************************************/
struct tegra_bl31_params *plat_get_bl31_params(void)
{
	uint64_t val;

	val = mmio_read_32(TEGRA_SCRATCH_BASE + SCRATCH_BL31_PARAMS_HI_ADDR);
	val <<= 32;
	val |= (uint64_t)mmio_read_32(TEGRA_SCRATCH_BASE + SCRATCH_BL31_PARAMS_LO_ADDR);

	return (struct tegra_bl31_params *)(uintptr_t)val;
}

/*******************************************************************************
 * Return pointer to the BL31 platform params from previous bootloader
 ******************************************************************************/
bl31_plat_params_t *plat_get_bl31_plat_params(void)
{
	uint64_t val;

	val = mmio_read_32(TEGRA_SCRATCH_BASE + SCRATCH_BL31_PLAT_PARAMS_HI_ADDR);
	val <<= 32;
	val |= (uint64_t)mmio_read_32(TEGRA_SCRATCH_BASE + SCRATCH_BL31_PLAT_PARAMS_LO_ADDR);

	return (bl31_plat_params_t *)(uintptr_t)val;
}

/*******************************************************************************
 * Handler for late platform setup
 ******************************************************************************/
void plat_late_platform_setup(void)
{
#if RAS_EXTENSION
	/* Enable RAS handling for all the common nodes */
	tegra264_ras_init_common();
	tegra264_core_ras_enable();
#endif

#if defined(SPD_tzvaultd)
	/*
	 * initialize the mpidr_map as lower ELs rely on it to retrieve the
	 * MPIDR of the core
	 */
	tegra_iw_shared_mpidr_map_init();
#endif

	PUBLISH_PROGRESS_CODE(PROGRESS_PLAT_LATE_SETUP_DONE);
}

/*******************************************************************************
 * Handler to indicate support for System Suspend
 ******************************************************************************/
bool plat_supports_system_suspend(void)
{
	return true;
}

/*******************************************************************************
 * Platform specific runtime setup.
 ******************************************************************************/
void plat_runtime_setup(void)
{
	int32_t ret = tegra_bpmp_ipc_init(t264_get_socket_count());

	/*
	 * assert on IPC init only if running on silicon. On other platforms,
	 * there are valid configuration which don't have BPMP-FW, so the
	 * IPC init will fail.
	 */
	if (tegra_platform_is_silicon()) {
		PUBLISH_ERROR_CODE_AND_ASSERT(ERROR_BPMP_IPC_INIT_FAIL, ret == 0);
	}

	if (ret != 0) {
		ERROR("BPMP-FW/ATF IPC init failure\n");
	}

#if ENABLE_WDT
	/*
         * Disable WDT before starting the non-secure world
	 * since system can idle in runtime
         */
	tegra_disable_wdt();
#endif

	/*
	 * Wait for DRAM ECC scrubbing to finish. MB2 has initialized the
	 * scrubbing, waiting for Channel idle to ensure scrubbing finishes.
	 * No need to worry about case scrubbing is not enabled, as channel will
	 * be idle in that case.
	 */
	if (tegra264_is_dram_scrubbing_enabled()) {
		ret = tegra264_hss_wait_until_is_ready();
		assert(ret == 0);
	}

#if DRAM_PATROLLING_SUPPORT
	/* Notify and get ack from FSI-FW */
	if (tegra_fsi_fw_is_loaded()) {
		/* Init hss engine registers that are scr protected */
		tegra264_hss_patrol_scrubbing_init();
		/* Grant the HSS permission to FSI */
		tegra264_fsi_modify_hss_access(GRANT_FSI_ACCESS_TO_HSS);
		/* Notify FSI-FW that HSS is ready for DRAM patrolling */
		tegra264_fsi_notify_hss_ready(TEGRA_ATF_FSI_REQ_BASE, FSI_TZ_MSG_HSS_IS_IDLE);
	}
#endif

	NOTICE("BL31 Boot Complete\n");

	PUBLISH_PROGRESS_CODE(PROGRESS_PLAT_RUNTIME_SETUP_DONE);
}

/*******************************************************************************
 * Platform handler called to check the validity of the non secure entrypoint.
 ******************************************************************************/
int32_t tegra_soc_validate_ns_entrypoint(uintptr_t entrypoint)
{
	int32_t ret = PSCI_E_INVALID_ADDRESS;
	const bl31_plat_params_t *params_from_bl2 = bl31_get_plat_params();

	assert(!check_uptr_overflow(params_from_bl2->tzdram_base,
				    params_from_bl2->tzdram_size));

	uint64_t tzdram_base = params_from_bl2->tzdram_base;
	uint64_t tzdram_end = tzdram_base + params_from_bl2->tzdram_size;

	/*
	 * Check if the non secure entrypoint lies within the non
	 * secure DRAM.
	 */
	if (((entrypoint >= TEGRA_DRAM_BASE) && (entrypoint < tzdram_base))
			|| ((entrypoint > tzdram_end)
			&& (entrypoint <= TEGRA_DRAM_END))) {
		ret = PSCI_E_SUCCESS;
	}

#if PLATFORM_SOCKET_COUNT > 1
        if ((entrypoint >= (TEGRA_DRAM_BASE + TEGRA_REMOTE_CHIP_MEM_OFFSET(1)))
                && (entrypoint <= TEGRA_DRAM_END + TEGRA_REMOTE_CHIP_MEM_OFFSET(1)))
        {
                ret = PSCI_E_SUCCESS;
        }
#endif

	return ret;
}

/*******************************************************************************
 * Helper function for parsing dts dynamic log level string to LOG_LEVEL.
 ******************************************************************************/
static uint32_t str_to_log_level(const char *input)
{
	static const char * const log_levels[] = {
		"none",
		"critical",
		"error",
		"warnings",
		"info",
		"verbose"
	};

	/* Find input string in the log_levels[] */
	for (uint32_t i = 0; i < (uint32_t)ARRAY_SIZE(log_levels); i++) {
		if (strncmp(input, log_levels[i], strlen(log_levels[i])) == 0) {
			/* Convert index to the LOG_LEVEL macro */
			return (i * 10U);
		}
	}

	/* No matching string */
	return 0U;
}

/*******************************************************************************
 * Helper function for parsing dts wait-for-scrubbing string to wait-for-scrubbing.
 ******************************************************************************/
static bool str_to_scrubbing_enabled(const char *input)
{
	static const char * const scrubbing_enabled_str[] = {
		"true",
		"false"
	};

	/* Find input string in the scrubbing_enabled_str[] */
	for (uint32_t i = 0; i < (uint32_t)ARRAY_SIZE(scrubbing_enabled_str); i++) {
		if (strncmp(input, scrubbing_enabled_str[i],
			strlen(scrubbing_enabled_str[i])) == 0) {
			/* Return true for "true" and false for "false" */
			return (i == 0) ? true : false;
		}
	}

	/* No matching string */
	return false;
}

/*******************************************************************************
 * Parse the BL31 manifest dts and update the internal database
 ******************************************************************************/
int plat_bl31_manifest_parse(const void *fdt, bl31_plat_params_t *params)
{
	char log_level_str[MAX_LOG_LEVEL_STR_LEN + 1U];
	char dram_scrubbing_enabled_str[MAX_DRAM_SCRUBBING_ENABLED_STR_LEN + 1U];
	int32_t ret, node, child;
	uint32_t config_32;
	uint64_t config_64;

	/* Initialize boot parameters with invalid values */
	params->tzdram_base = ULL(0xBAADBAAD);
	params->tzdram_size = ULL(0xBAADBAAD);
	params->uart_id = U(0xBAADBAAD);
	params->trng_pool_base = ULL(0xBAADBAAD);
	params->trng_pool_entries = U(0xBAADBAAD);
	params->boot_profiler_shmem_base = ULL(0xBAADBAAD);
	/* Initialize log-level to default values */
	params->log_level = (uint32_t)LOG_LEVEL;
	params->is_dram_scrubbing_enabled = false;

	if (fdt_check_header(fdt) != 0) {
		return -EINVAL;
	}

	node = fdt_path_offset(fdt, "/boot-params");
	if (node >= 0) {

		ret = fdt_read_uint64(fdt, node, "tzdram-base", &config_64);
		if (ret == 0) {
			params->tzdram_base = config_64;
		}

		ret = fdt_read_uint64(fdt, node, "tzdram-size", &config_64);
		if (ret == 0) {
			params->tzdram_size = config_64;
		}

		ret = fdt_read_uint32(fdt, node, "uart-id", &config_32);
		if (ret == 0) {
			params->uart_id = config_32;
		}

		fdt_for_each_subnode(child, fdt, node) {
			int len = 0;
			const char* name = fdt_get_name(fdt, child, &len);
			if (name != NULL && len > 0) {
				if (strncmp(name, "mem-ctrl", len) == 0) {
					ret = plat_memctrl_manifest_parse(fdt, child);
					if (ret != 0) {
						ERROR("Failed to parse mem-ctrl\n");
					}
				} else {
#if ENABLE_TEGRA_RIST
					plat_rist_manifest_parse(fdt, child,
								 name);
#endif
				}
			}
                }

		ret = fdt_read_uint64(fdt, node, "trng-pool-base", &config_64);
		if (ret == 0) {
			params->trng_pool_base = config_64;
		}

		ret = fdt_read_uint32(fdt, node, "trng-pool-entries",
				&config_32);
		if (ret == 0) {
			params->trng_pool_entries = config_32;
		}

		ret = fdt_read_uint64(fdt, node, "boot-profiler-shmem-base",
				&config_64);
		if (ret == 0) {
			params->boot_profiler_shmem_base = config_64;
		}

		ret = fdtw_read_string(fdt, node, "logging-level",
				log_level_str, MAX_LOG_LEVEL_STR_LEN + 1U);
		if (ret == 0) {
			params->log_level = str_to_log_level(log_level_str);
		}

		ret = fdtw_read_string(fdt, node, "dram-ecc-staged-srubbing-enabled",
				dram_scrubbing_enabled_str,
				MAX_DRAM_SCRUBBING_ENABLED_STR_LEN + 1U);
		if (ret == 0) {
			params->is_dram_scrubbing_enabled =
				str_to_scrubbing_enabled(dram_scrubbing_enabled_str);
		}
	}

	PUBLISH_PROGRESS_CODE(PROGRESS_BOOT_PARAMS_PARSED);

	return 0;
}
