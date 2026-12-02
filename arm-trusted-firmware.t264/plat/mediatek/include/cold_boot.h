/*
 * Copyright (c) 2024, Mediatek Inc. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef COLD_BOOT_H
#define COLD_BOOT_H

#include <stdint.h>

/*******************************************************************************
 * Function and variable prototypes
 ******************************************************************************/
struct mtk_bl31_fw_config {
	void *from_bl2; /* MTK boot tag */
	void *soc_fw_config;
	void *hw_config;
	void *reserved;
};

enum {
	BOOT_ARG_FROM_BL2,
	BOOT_ARG_SOC_FW_CONFIG,
	BOOT_ARG_HW_CONFIG,
	BOOT_ARG_RESERVED
};

struct mtk_bl_param_t {
	uint64_t bootarg_loc;
	uint64_t bootarg_size;
	uint64_t bl33_start_addr;
	uint64_t atf_arg_addr;
	uint64_t bl33_mode_is_el2;
};

void *get_mtk_bl31_fw_config(int index);
#endif
