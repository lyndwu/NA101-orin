/*
 * Copyright (c) 2024, MediaTek Inc. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <arch_helpers.h>
#include <bl31/interrupt_mgmt.h>
#include <bl31/ehf.h>
#include <common/bl_common.h>
#include <common/debug.h>
#include <context.h>
#include <denver.h>
#include <lib/el3_runtime/context_mgmt.h>
#include <mt_gic_v4.h>
#include <plat/common/platform.h>

#define MAX_INTR_EL3		16
#define MT_INVALID_INT_NUM	0xFFFFFFFFU

typedef struct mt_intr_info_type_el3 {
	uint32_t id;
	interrupt_type_handler_t handler;
} mt_intr_info_type_el3_t;

static mt_intr_info_type_el3_t type_el3_intr_table[MAX_INTR_EL3];

int mt_request_fiq(uint32_t id, interrupt_type_handler_t handler)
{
	static uint32_t index;
	uint32_t i;

	/* Only register SPI and SGI, PPI  */
	if (!IS_SPI(id) && !IS_SGI_PPI(id)) {
		ERROR("Interrupt id is not valid:%u\n", id);
		return -EINVAL;
	}

	if (!handler || index >= MAX_INTR_EL3) {
		ERROR("Err fiq handler\n\n");
		return -EINVAL;
	}

	/* Check if a handler has already been registered */
	for (i = 0; i < index; i++) {
		if (id == type_el3_intr_table[i].id) {
			return -EALREADY;
		}
	}

	type_el3_intr_table[index].id = id;
	type_el3_intr_table[index].handler = handler;
	index++;

	return 0;
}

static void mt_invoke_isr(uint32_t id, uint32_t flags, void *handle, void *cookie)
{
	uint32_t i;
	interrupt_type_handler_t handler = NULL;

	for (i = 0; i < MAX_INTR_EL3; i++) {
		if (id == type_el3_intr_table[i].id) {
			handler = type_el3_intr_table[i].handler;
		}
	}

	if (NULL != handler) {
		handler(id, flags, handle, cookie);
	}
}

/*
 * Top-level EL3 interrupt handler.
 */
static uint64_t mt_fiq_handler(uint32_t id, uint32_t flags, void *handle, void *cookie)
{
	uint32_t irq = MT_INVALID_INT_NUM;

	/*
	 * EL3 non-interruptible. Interrupt shouldn't occur when we are at
	 * EL3 / Secure.
	 */
	assert(handle != cm_get_context(SECURE));
	irq = plat_ic_acknowledge_interrupt();
	mt_invoke_isr(irq, flags, handle, cookie);

	/* End of Interrupt. */
	if (irq < 1022U) {
		plat_ic_end_of_interrupt(irq);
	}

	return (uint64_t) handle;
}

/*******************************************************************************
 * Setup handler for FIQ interrupts
 ******************************************************************************/
void mt_fiq_handler_setup(void)
{
	int ret;
	uint64_t flags = 0U;

	set_interrupt_rm_flag(flags, NON_SECURE);
	ret = register_interrupt_type_handler(INTR_TYPE_EL3, mt_fiq_handler, flags);
	assert(ret == 0);
}
