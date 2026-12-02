/*
 * Copyright (c) 2024, Mediatek Inc. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <arch_helpers.h>
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <string.h>
#include <common/debug.h>
#include <common/runtime_svc.h>
#include <lib/el3_runtime/context_mgmt.h>

#include <cold_boot.h>
#include <lib/mtk_init/mtk_init.h>
#include <mtk_sip_svc.h>

#if MTK_SIP_KERNEL_BOOT_ENABLE
static entry_point_info_t bl32_image_ep_info;
static entry_point_info_t bl33_image_ep_info;

uint32_t plat_get_spsr_for_bl33_entry(void)
{
	unsigned int mode = 0;
	uint32_t spsr = 0;
	unsigned int ee = 0;
	unsigned long daif = 0;

	INFO("Secondary bootloader is AArch32\n");
	mode = MODE32_svc;
	ee = 0;
	/*
	 * TODO: Choose async. exception bits if HYP mode is not
	 * implemented according to the values of SCR.{AW, FW} bits
	 */
	daif = DAIF_ABT_BIT | DAIF_IRQ_BIT | DAIF_FIQ_BIT;

	spsr = SPSR_MODE32(mode, 0, ee, daif);
	return spsr;
}

uint32_t plat_get_spsr_for_bl33_64_entry(uint64_t bl33_mode_is_el2)
{
	uint32_t spsr = 0;
	uint32_t mode = 0;

	if (!bl33_mode_is_el2) {
		mode = MODE_EL1;
	} else {
		INFO("Booting from EL2!\n");
		mode = MODE_EL2;
	}

	spsr = SPSR_64(mode, MODE_SP_ELX, DISABLE_ALL_EXCEPTIONS);
	return spsr;
}

void populate_bl33_image_ep(entry_point_info_t *bl33_ep_instance,
		struct mtk_bl_param_t *p_mtk_bl_param)
{
	entry_point_info_t *populated_ep_bl33 = bl33_ep_instance;

	if (p_mtk_bl_param == NULL) {
		ERROR("p_mtk_bl_param is NULL!\n");
		panic();
	}

	SET_SECURITY_STATE(bl33_ep_instance->h.attr, NON_SECURE);
	SET_PARAM_HEAD(populated_ep_bl33,
				PARAM_EP,
				VERSION_1,
				populated_ep_bl33->h.attr);
	populated_ep_bl33->pc = p_mtk_bl_param->bl33_start_addr;
	/* standardize 2nd bootloader input argument */
	populated_ep_bl33->args.arg0 = p_mtk_bl_param->bootarg_loc;

/* Drive Hyp is 64bit */
#if MTK_BL33_IS_64BIT
	populated_ep_bl33->spsr = plat_get_spsr_for_bl33_64_entry(p_mtk_bl_param->bl33_mode_is_el2);
#else
	populated_ep_bl33->spsr = plat_get_spsr_for_bl33_entry();
#endif
}

/*******************************************************************************
 * Return a pointer to the 'entry_point_info' structure of the next image for
 * the security state specified. BL33 corresponds to the non-secure image type
 * while BL32 corresponds to the secure image type. A NULL pointer is returned
 * if the image does not exist.
 ******************************************************************************/
entry_point_info_t *bl31_plat_get_next_image_ep_info(uint32_t type)
{
	entry_point_info_t *next_image_info = NULL;

	next_image_info = (type == NON_SECURE) ? &bl33_image_ep_info : &bl32_image_ep_info;
	/* None of the images on this platform can have 0x0 as the entrypoint */
	if (next_image_info->pc) {
		return next_image_info;
	} else {
		return NULL;
	}
}

void populate_bl_images_ep(struct mtk_bl_param_t *p_mtk_bl_param)
{
	/*
	 * Tell BL3-1 where the non-trusted software image
	 * is located and the entry state information
	 */
	populate_bl33_image_ep(&bl33_image_ep_info, p_mtk_bl_param);
}

int populate_bl_images_ep_init(void)
{
	populate_bl_images_ep(get_mtk_bl31_fw_config(BOOT_ARG_FROM_BL2));

	return 0;
}
MTK_PLAT_SETUP_0_INIT(populate_bl_images_ep_init);
#endif
