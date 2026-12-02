/*
 * Copyright (c) 2022-2024, NVIDIA CORPORATION. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <common/debug.h>
#include <drivers/delay_timer.h>
#include <errno.h>
#include <memctrl_v2.h>
#include <mmio.h>
#include <spinlock.h>
#include <stdbool.h>
#include <string.h>
#include <tegra_def.h>
#include <tegra_private.h>
#include <tegra_sivc.h>
#include <utils_def.h>
#include <lib/xlat_tables/xlat_tables_v2.h>

#include "sivc.h"
#include "sivc-instance.h"

static uint64_t mc_fsi_ivc_base = 0U;

static uintptr_t hsp_mailbox_addr = 0U;
static uintptr_t tegra_sivc_base = 0U;
static struct sivc_queue tegra_sivc_fatal_errors[PLATFORM_CORE_COUNT];
static struct sivc_queue tegra_sivc_non_fatal_errors[PLATFORM_CORE_COUNT];

static struct spinlock tegra_sivc_init_lock;

#define MAKE_TX_BASE(cpu, queuename)		\
	tegra_sivc_base + (uintptr_t)(cpu) * SIVC_CORE_QUEUES_SIZE \
		+ SIVC_##queuename##_QUEUE_OFFSET
#define MAKE_RX_BASE(cpu, queuename)		\
	tegra_sivc_base + (uintptr_t)(cpu) * SIVC_CORE_QUEUES_SIZE \
		+ SIVC_##queuename##_QUEUE_OFFSET \
		+ SIVC_##queuename##_QUEUE_TX_SIZE

/*
 * Notification from the ivc layer
 */
static void tegra_sivc_notify(struct sivc_queue *sivc)
{

	VERBOSE("sivc read/write done. \n");

	/* ring the doorbell to FSI */
	assert(hsp_mailbox_addr != 0U);
	mmio_write_32(hsp_mailbox_addr + FSI_HSP_MBOX_TYPE1_DATA_OFFSET,
				FSI_TZ_MSG_ERROR_REPORT);
	mmio_write_32(hsp_mailbox_addr + FSI_HSP_MBOX_TYPE1_TAG_OFFSET,
				BIT_32(31));
}

/* wrapper function for cache flush */
static void tegra_sivc_flush_dcache_range(const volatile void *start_addr, size_t size)
{
	uintptr_t addr = (uintptr_t)(const volatile uintptr_t*)start_addr;
	flush_dcache_range(addr, size);
}

/* wrapper function to invalidate cache */
static void tegra_sivc_inv_dcache_range(const volatile void *start_addr, size_t size)
{
	uintptr_t addr = (uintptr_t)(const volatile uintptr_t*)start_addr;
	inv_dcache_range(addr, size);
}

static void tegra_sivc_init_per_core_queues(uint32_t cpu)
{
	int32_t error = 0;

	assert((uintptr_t)cpu < (UINTPTR_MAX - tegra_sivc_base) / SIVC_CORE_QUEUES_SIZE);

	uintptr_t fatal_tx_base = MAKE_TX_BASE(cpu, FATAL);
	uintptr_t fatal_rx_base = MAKE_RX_BASE(cpu, FATAL);
	uintptr_t non_fatal_tx_base = MAKE_TX_BASE(cpu, NON_FATAL);
	uintptr_t non_fatal_rx_base = MAKE_RX_BASE(cpu, NON_FATAL);

	/* init fatal error queue */
	error = sivc_init(&tegra_sivc_fatal_errors[cpu],
				fatal_rx_base,
				fatal_tx_base,
				FATAL_QUEUE_NFRAMES, SIVC_FRAME_SIZE,
				tegra_sivc_notify,
				tegra_sivc_inv_dcache_range, tegra_sivc_flush_dcache_range);

	assert(error == 0);
	VERBOSE("%s: SIVC fatal error queue initialized\n", __func__);

	/* init non-fatal error queue */
	error = sivc_init(&tegra_sivc_non_fatal_errors[cpu],
				non_fatal_rx_base,
				non_fatal_tx_base,
				NON_FATAL_QUEUE_NFRAMES, SIVC_FRAME_SIZE,
				tegra_sivc_notify,
				tegra_sivc_inv_dcache_range, tegra_sivc_flush_dcache_range);

	assert(error == 0);
	VERBOSE("%s: SIVC non-fatal error queue initialized\n", __func__);

	return;
}

static void tegra_sivc_check_queues_initialized(uint32_t cpu)
{
	bool ret = false;

	assert((uintptr_t)cpu < (UINTPTR_MAX - tegra_sivc_base) / SIVC_CORE_QUEUES_SIZE);

	/* check fatal error queue */
	ret = sivc_is_initialized(&tegra_sivc_fatal_errors[cpu]);
	assert(ret == true);

	/* check non-fatal error queue */
	ret = sivc_is_initialized(&tegra_sivc_non_fatal_errors[cpu]);
	assert(ret == true);
}

/*
 * Check the mc_fsi_ivc_base address is valid or not
 */
static bool tegra_is_sivc_base_valid(void)
{
	/* Check if ATF-FSI channel base CO address was provided by MB2 or not */
	return (mc_fsi_ivc_base != 0U ? true : false);
}

/*
 * Set the mc_fsi_ivc_base address from DTB structure.
 */
static void tegra_set_sivc_base(uint32_t lo, uint32_t hi)
{
	uint64_t lo_value = (uint64_t)lo;
	uint64_t hi_value = (uint64_t)hi;

	if (mc_fsi_ivc_base == 0U) {
		mc_fsi_ivc_base = (lo_value + (hi_value << 32U));
		VERBOSE("mc_fsi_ivc_base set to 0x%lx \n", mc_fsi_ivc_base);
	} else {
		ERROR("mc_fsi_ivc_base was set to 0x%lx\n", mc_fsi_ivc_base);
	}
}

/*
 * Initializes the FSI<--->CCPlex communication path.
 */
static int32_t tegra_sivc_init(uintptr_t mailbox_addr)
{
	uint32_t cpu, lo_addr, hi_addr;
	uintptr_t sivc_base = 0;
	int32_t ret;

	if (plat_memctrl_get_mc_base_regs(PLAT_FSI_ATF_GSC_ID,
		&lo_addr, &hi_addr) == 0U) {
		tegra_set_sivc_base(lo_addr, hi_addr);
	}

	if (!tegra_is_sivc_base_valid() || mailbox_addr == 0U) {
		return -EFAULT;
	}

	sivc_base = mc_fsi_ivc_base;

	/* clean-up SIVC ATF-FSI comm channel, and keep CO mapped. */
	ret = mmap_add_dynamic_region( sivc_base, sivc_base,
		SIVC_CARVEOUT_SIZE, MT_DEVICE | MT_RW | MT_SECURE);
	assert(ret == 0);
	(void)memset((void*)sivc_base, 0x00, SIVC_CARVEOUT_SIZE);

	/* save mailbox address to local variable */
	hsp_mailbox_addr = mailbox_addr;

	/* save sivc base to local variable */
	tegra_sivc_base = sivc_base;

	for (cpu = 0; cpu < PLATFORM_CORE_COUNT; cpu++) {
		tegra_sivc_init_per_core_queues(cpu);
	}

	return 0;
}

/*
 * Check if FSI firmware exists by checking if FSI carveout is configured
 */
bool tegra_fsi_fw_is_loaded(void)
{
	uint32_t lo_addr, hi_addr;

	/* Get FSI carveout base address */
	lo_addr = mmio_read_32(TEGRA_MC_BASE + MC_SECURITY_CARVEOUT29_BOM_LO);
	hi_addr = mmio_read_32(TEGRA_MC_BASE + MC_SECURITY_CARVEOUT29_BOM_HI);
	VERBOSE("tegra_fsi_fw_is_loaded: FSI carveout base: %x %x\n", hi_addr, lo_addr);
	if ((lo_addr == 0U) && (hi_addr == 0U)) {
		return false;
	}

	/* Get FSI-ATF IVC carveout base address */
	lo_addr = mmio_read_32(TEGRA_MC_BASE + MC_CCPLEX_FSI_IVC_BASE_LO);
	hi_addr = mmio_read_32(TEGRA_MC_BASE + MC_CCPLEX_FSI_IVC_BASE_HI);
	VERBOSE("tegra_fsi_fw_is_loaded: FSI-ATF IVC carveout base: %x %x\n", hi_addr, lo_addr);
	if ((lo_addr == 0U) && (hi_addr == 0U)) {
		return false;
	}

	return true;
}

bool tegra_sivc_is_initialized(void)
{
	return (tegra_sivc_base == 0U || hsp_mailbox_addr == 0U ) ? false : true;
}

/*
 * Helper function to check and initialize sivc and verify queues.
 */
static int32_t tegra_sivc_init_verify_queues(uint32_t cpu)
{
	int32_t err = 0;

	if (!tegra_sivc_is_initialized()) {
		spin_lock(&tegra_sivc_init_lock);

		if (!tegra_sivc_is_initialized()) {
			err = tegra_sivc_init(TEGRA_HSP_MBOX_ADDR);
			if (err != 0) {
				ERROR("SIVC init fail!\n");
				return -EINVAL;
			}
		}

		spin_unlock(&tegra_sivc_init_lock);
	}

	/* Verify queue for the cpu is initialized. */
	tegra_sivc_check_queues_initialized(cpu);
	VERBOSE("Queue initialized for the cpu! \n");

	return err;
}

/*
 * Helper function to read data from sivc queue.
 */
int32_t tegra_sivc_read(void* buf, uint32_t size, uint32_t flag, uint32_t cpu)
{
	int32_t err = 0;

	assert(cpu < PLATFORM_CORE_COUNT);

	err = tegra_sivc_init_verify_queues(cpu);
	if (err !=0) {
		ERROR("SIVC init fail!");
	}
	assert(err == 0);

	if (flag == SIVC_FATAL_ERROR) {
		err = sivc_read(&tegra_sivc_fatal_errors[cpu], buf, size);
	} else if (flag == SIVC_NON_FATAL_ERROR) {
		err = sivc_read(&tegra_sivc_non_fatal_errors[cpu], buf, size);
	} else {
		ERROR("%s: invalid parameters !! \n", __func__);
		err = -EINVAL;
	}

	CHECK_ERROR_STUB(err);

	return err;
}

/*
 * Helper function to write data to sivc queue.
 * if sivc write done without any error, ring the fsi doorbell.
 */
int32_t tegra_sivc_write(const void* buf, uint32_t flag, uint32_t cpu)
{
	int32_t err = 0;

	assert(cpu < PLATFORM_CORE_COUNT);

	err = tegra_sivc_init_verify_queues(cpu);
	if (err !=0) {
		ERROR("SIVC init fail!");
	}
	assert(err == 0);

	if (flag == SIVC_FATAL_ERROR) {
		err = sivc_write(&tegra_sivc_fatal_errors[cpu], buf, SIVC_DATA_SIZE);
	} else if (flag == SIVC_NON_FATAL_ERROR) {
		err = sivc_write(&tegra_sivc_non_fatal_errors[cpu], buf, SIVC_DATA_SIZE);
	} else {
		ERROR("%s: invalid parameters !! \n", __func__);
		err = -EINVAL;
	}

	CHECK_ERROR_STUB(err);

	return err;
}
