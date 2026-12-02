/*
 * Copyright (c) 2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <common/debug.h>
#include <drivers/delay_timer.h>
#include <lib/mmio.h>
#include <psc_mailbox.h>
#include <tegra_def.h>

/*
 * This funciton read back the scratch register to check if OESP firmware exist
 * or not. When OESP started, one of OESP SA will set the bit during the init
 * flow. This function return true if oespfw is ready, else return false.
 */
#if ENABLE_OESP_NOTIFICATION_SUPPORT
static bool oespfw_is_available(void)
{
	uint32_t val, mask;

	val = mmio_read_32(TEGRA_SCRATCH_BASE + SCRATCH_OESP_FW_STATUS);
	mask = TEGRA_OESP_BOOT_STARTED_BIT;
	return ((val & mask) == mask) ? true : false;
}
#endif

static void tegra_psc_send_opcode(const uint32_t base, const uint32_t opcode)
{
	assert(opcode == PSC_MBOX_TZ_OPCODE_ENTER_SC7 ||
		opcode == PSC_MBOX_TZ_OPCODE_SHUTDOWN);

	assert(base < (UINT32_MAX - PSC_MBOX_TZ_IN));
	mmio_write_32((uint32_t)(base + PSC_MBOX_TZ_IN), opcode);

	assert(base < (UINT32_MAX - PSC_MBOX_TZ_EXT_CTRL));
	mmio_write_32((uint32_t)(base + PSC_MBOX_TZ_EXT_CTRL),
		(PSC_MBOX_OUT_DONE | PSC_MBOX_IN_VALID));
}

static void tegra_psc_wait_for_opcode_ack(const uint32_t base, const uint32_t opcode)
{
	uint32_t timeout_count = PSC_MBOX_ACK_TIMEOUT_MAX_USEC;
	uint32_t val, out_valid;

	assert(opcode == PSC_MBOX_TZ_OPCODE_ENTER_SC7 ||
		opcode == PSC_MBOX_TZ_OPCODE_SHUTDOWN);

	assert(base < (UINT32_MAX - PSC_MBOX_TZ_IN));

	do {
		if (timeout_count-- == 0U) {
			ERROR("!! %s: (0x%x) handshake fail !!",
				__func__, base);
			panic();
		}

		udelay(1U);

		assert(base < (UINT32_MAX - PSC_MBOX_TZ_PSC_CTRL));
		out_valid = mmio_read_32((uint32_t)(base + PSC_MBOX_TZ_PSC_CTRL));

	} while (PSC_MBOX_OUT_VALID != (out_valid & PSC_MBOX_OUT_VALID));

	VERBOSE("%s: (0x%x) handshake done\n", __func__, base);

	/* Get first ACK from PSC_MBOX_TZ_OUT_0 */
	assert(base < (UINT32_MAX - PSC_MBOX_TZ_OUT_0));
	val = mmio_read_32((uint32_t)(base + PSC_MBOX_TZ_OUT_0));
	assert(val == opcode);

	/* Get second ACK from PSC_MBOX_TZ_OUT_1 */
	assert(base < (UINT32_MAX - PSC_MBOX_TZ_OUT_1));
	val = mmio_read_32((uint32_t)(base + PSC_MBOX_TZ_OUT_1));
	assert(val == PSC_MBOX_OPCODE_STATUS_PASS);

	/* Trigger MBOX_OUT_DONE, notify PSC handshake finish */
	assert(base < (UINT32_MAX - PSC_MBOX_TZ_EXT_CTRL));
	mmio_write_32((uint32_t)(base + PSC_MBOX_TZ_EXT_CTRL), PSC_MBOX_OUT_DONE);
}

/*
 * This function writes SC7 entry opcode to notify PSC from CCPLEX.
 * The protocol is to write the command to the MBOX and then trigger
 * a doorbell.
 */
void tegra_psc_notify_sc7_entry(void)
{
	VERBOSE("%s: send SC7 opcode to PSC\n", __func__);

#if ENABLE_OESP_NOTIFICATION_SUPPORT
	if (oespfw_is_available()) {
		tegra_psc_send_opcode(TEGRA_HPSE_MBOX_TZ_BASE,
						PSC_MBOX_TZ_OPCODE_ENTER_SC7);
		tegra_psc_send_opcode(TEGRA_SB_MBOX_TZ_BASE,
						PSC_MBOX_TZ_OPCODE_ENTER_SC7);
	}
#endif
	tegra_psc_send_opcode(TEGRA_PSC_MBOX_TZ_BASE,
						PSC_MBOX_TZ_OPCODE_ENTER_SC7);
}

/*
 * This funciton read back the ACKs from PSC mailbox and verify their values.
 * The PSC mailbox should return the OPCODE in out0 and return 0 in out1 for
 * PSC operation done.
 */
void tegra_psc_wait_for_ack(void)
{
#if ENABLE_OESP_NOTIFICATION_SUPPORT
	if (oespfw_is_available()) {
		tegra_psc_wait_for_opcode_ack(TEGRA_HPSE_MBOX_TZ_BASE,
						PSC_MBOX_TZ_OPCODE_ENTER_SC7);
		tegra_psc_wait_for_opcode_ack(TEGRA_SB_MBOX_TZ_BASE,
						PSC_MBOX_TZ_OPCODE_ENTER_SC7);
	}
#endif
	tegra_psc_wait_for_opcode_ack(TEGRA_PSC_MBOX_TZ_BASE,
						PSC_MBOX_TZ_OPCODE_ENTER_SC7);
}

/*
 * This function writes SC7 entry opcode to notify PSC from CCPLEX.
 * The protocol is to write the command to the MBOX and then trigger
 * a doorbell.
 */
void tegra_psc_notify_shutdown_entry(void)
{
	VERBOSE("%s: send shutdown opcode to PSC\n", __func__);

#if ENABLE_OESP_NOTIFICATION_SUPPORT
	if (oespfw_is_available()) {
		tegra_psc_send_opcode(TEGRA_HPSE_MBOX_TZ_BASE,
						PSC_MBOX_TZ_OPCODE_SHUTDOWN);
		tegra_psc_send_opcode(TEGRA_SB_MBOX_TZ_BASE,
						PSC_MBOX_TZ_OPCODE_SHUTDOWN);
	}
#endif
}

/*
 * This funciton read back the ACKs from PSC mailbox and verify their values.
 * The PSC mailbox should return the OPCODE in out0 and return 0 in out1 for
 * PSC operation done.
 */
void tegra_psc_wait_for_shutdown_ack(void)
{
#if ENABLE_OESP_NOTIFICATION_SUPPORT
	if (oespfw_is_available()) {
		tegra_psc_wait_for_opcode_ack(TEGRA_HPSE_MBOX_TZ_BASE,
						PSC_MBOX_TZ_OPCODE_SHUTDOWN);
		tegra_psc_wait_for_opcode_ack(TEGRA_SB_MBOX_TZ_BASE,
						PSC_MBOX_TZ_OPCODE_SHUTDOWN);
	}
#endif
}