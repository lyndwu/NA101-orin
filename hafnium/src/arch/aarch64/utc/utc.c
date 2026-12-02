/*
 * Copyright (c) 2024, NVIDIA Corporation. All rights reserved.
 *
 * Use of this source code is governed by a BSD-style
 * license that can be found in the LICENSE file or at
 * https://opensource.org/licenses/BSD-3-Clause.
 */

#include "hf/io.h"
#include "hf/mm.h"
#include "hf/mpool.h"
#include "hf/plat/console.h"

#define TEGRA_UTC_TX_REGS		(TEGRA_UTC_BASE + (0x30000))
#define TEGRA_UTC_COMMON_REGS		(TEGRA_UTC_BASE + (0x100000))

#define TEGRA_UTC_TX_CLIENT_ENABLE	IO32_C(TEGRA_UTC_TX_REGS)
#define TEGRA_UTC_TX_CLIENT_COMMAND	IO32_C(TEGRA_UTC_BASE + (0x3000c))
#define TEGRA_UTC_TX_CLIENT_DATA	IO32_C(TEGRA_UTC_BASE + (0x30020))
#define TEGRA_UTC_TX_CLIENT_FIFO_STATUS	IO32_C(TEGRA_UTC_BASE + (0x30100))
#define TEGRA_UTC_TX_CLIENT_INTR_MASK	IO32_C(TEGRA_UTC_BASE + (0x30110))
#define TEGRA_UTC_COMMON_ENABLE		IO32_C(TEGRA_UTC_COMMON_REGS)

#define TEGRA_TX_STATUS_FULL		(0x2)
#define TIMEOUT_COUNT			(1000)

static bool utc_init_done = false;

void plat_console_init(void)
{
	/* Check if UTC is already enabled */
	uint32_t val = io_read32(TEGRA_UTC_COMMON_ENABLE);
	if (val != 0) {
		val = io_read32(TEGRA_UTC_TX_CLIENT_ENABLE);
		if (val != 0) {
			utc_init_done = true;
		}
	}
}

void plat_console_mm_init(struct mm_stage1_locked stage1_locked,
			  struct mpool *ppool)
{
	/* Map page for UART. */
	mm_identity_map(stage1_locked, pa_init(TEGRA_UTC_TX_REGS),
			pa_add(pa_init(TEGRA_UTC_TX_REGS), PAGE_SIZE),
			MM_MODE_R | MM_MODE_W | MM_MODE_D, ppool);
	mm_identity_map(stage1_locked, pa_init(TEGRA_UTC_COMMON_REGS),
			pa_add(pa_init(TEGRA_UTC_COMMON_REGS), PAGE_SIZE),
			MM_MODE_R | MM_MODE_W | MM_MODE_D, ppool);
}

static int32_t plat_console_wait_for_ready(void)
{
	uint32_t cnt = 0;
	int32_t err = -1;

	do {
		uint32_t val = io_read32(TEGRA_UTC_TX_CLIENT_FIFO_STATUS);
		if ((val & TEGRA_TX_STATUS_FULL) == 0) {
			err = 0;
			break;
		}
		cnt++;
	} while(cnt <= TIMEOUT_COUNT);

	return err;
}

void plat_console_putchar(char c)
{
	if (utc_init_done) {
		int32_t err;

		if (c == '\n') {
			err = plat_console_wait_for_ready();
			if (err == 0) {
				/* Print a carriage-return as well. */
				memory_ordering_barrier();
				io_write32(TEGRA_UTC_TX_CLIENT_DATA, '\r');
				memory_ordering_barrier();
			}
		}

		err = plat_console_wait_for_ready();
		if (err == 0) {
			memory_ordering_barrier();
			io_write32(TEGRA_UTC_TX_CLIENT_DATA, c);
			memory_ordering_barrier();
		}
	}
}

char plat_console_getchar(void)
{
	/* not supported */
	return 0;
}
