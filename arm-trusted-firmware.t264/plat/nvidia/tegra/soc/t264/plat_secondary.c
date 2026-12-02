/*
 * Copyright (c) 2022-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <stdbool.h>

#include <arch_helpers.h>
#include <common/debug.h>
#include <lib/mmio.h>
#include <lib/xlat_tables/xlat_tables_v2.h>
#include <plat/common/platform.h>
#include <tegra_def.h>
#include <tegra_platform.h>
#include <tegra_private.h>
#include <tegra264_private.h>
#include <unified_logging.h>

static uint32_t core_present_bitmap[PLATFORM_SOCKET_COUNT];

/*******************************************************************************
 * Check if a given MPID is present
 ******************************************************************************/
bool plat_is_secondary_present(u_register_t mpidr)
{
	int32_t core_pos = plat_core_pos_by_mpidr(mpidr);
	if (core_pos < 0) {
		/* invalid MPID */
		return false;
	}
	return plat_is_core_pos_present((uint32_t)core_pos);
}

/*******************************************************************************
 * Check if the specified CPU core exists.
 * core_pos counts linearly across all sockets.
 ******************************************************************************/
bool plat_is_core_pos_present(uint32_t core_pos)
{
	uint32_t val = core_present_bitmap[core_pos / PLATFORM_MAX_CPUS_PER_SOCKET];
	return (val & BIT_32(core_pos % PLATFORM_MAX_CPUS_PER_SOCKET)) != 0U;
}

/*******************************************************************************
 * Check if the specified CPU cluster is present.
 * Compatible with bool (*fs_check)(uint32_t entry) in plat_ras.c
 ******************************************************************************/
bool tegra264_is_cluster_present(uint32_t socket, uint32_t cluster_id)
{
	uint32_t val = core_present_bitmap[socket];
	return (val & BIT_32(cluster_id % 32U)) != 0U;
}

/*******************************************************************************
 * Helper function to calculate the number of cores of a socket
 ******************************************************************************/
uint32_t tegra264_get_core_count(uint32_t socket)
{
	int32_t count = __builtin_popcount(core_present_bitmap[socket]);
	assert(count >= 0);
	return (uint32_t)count;
}

/*******************************************************************************
 * Setup secondary CPU vectors
 ******************************************************************************/
void plat_secondary_setup(void)
{
	int32_t ret;
	uint32_t socket;
	uint32_t socket_count;

	INFO("Setting up secondary CPU boot\n");

	/*
	 * if core_present_bitmap is empty for the current socket,
	 * populate bitmap first
	 */
	socket = u64_to_u32(MPIDR_AFFLVL3_VAL(read_mpidr()));
	socket_count = t264_get_socket_count();
	if (core_present_bitmap[socket] == 0U) {
		for (socket = 0U; socket < socket_count; socket++) {
			/*
			 * Create the CPU present bit map
			 * Invert bits to mark cores as "present"
			 */
			core_present_bitmap[socket] = ~mmio_read_32(
				TEGRA_FUSE_BASE
				+ TEGRA_REMOTE_CHIP_MEM_OFFSET(socket)
				+ OPT_UCF_CLUSTER_DISABLE);
			core_present_bitmap[socket] &= tegra_chipid_is_t264() ?
				OPT_UCF_CLUSTER_BIG_CFG_MASK :
				OPT_UCF_CLUSTER_SMALL_CFG_MASK;

			INFO("Socket%u: enabled cores: %08x\n", socket,
				core_present_bitmap[socket]);
		}
	}

	for (socket = 0; socket < socket_count; socket++) {
		/*
		 * Write to the reset vector global broadcast register so that
		 * the writes get propagated to all valid cores, the MMCRAB
		 * takes care of skipping the floorswept cores. Note broadcast
		 * CREGs are WO registers.
		 */
		const uintptr_t reset_reg = TEGRA_MMCRAB_AA64_RESET_GLOBAL +
					TEGRA_REMOTE_CHIP_MEM_OFFSET(socket);
		ret = mmap_add_dynamic_region(reset_reg,
						reset_reg,
						PAGE_SIZE_4KB,
						MT_DEVICE | MT_RW | MT_SECURE);
		assert(ret == 0);
		/*
		 * Program reset vector to start of socket0 AOTZSRAM since
		 * both sockets use the same BL31 image and lock the register
		 * by setting BIT 63.
		 */
		mmio_write_64(reset_reg, (BIT(63) | (uint64_t)PLAT_BL31_BASE));
		ret = mmap_remove_dynamic_region(reset_reg, PAGE_SIZE_4KB);
		assert(ret == 0);
	}
	PUBLISH_PROGRESS_CODE(PROGRESS_PLAT_SECONDARY_SETUP_DONE);
}
