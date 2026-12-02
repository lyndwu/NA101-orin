/*
 * Copyright (c) 2024-2025, NVIDIA CORPORATION. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <common/debug.h>
#include <drivers/arm/dsu.h>
#include <drivers/arm/gicv3.h>
#include <plat/common/platform.h>
#include <tegra_private.h>
#include <tegra_sivc.h>

/* assigned service ID for ATF error report to FSI. */
#define ATF_FATAL_ERR_SECURE		0x83A0U

void plat_panic_report_error(void)
{
#if ENABLE_FSI_ERROR_REPORTING
	uint64_t target_cpu = plat_my_core_pos();
	tegra_sivc_error_frame_t error_report_frame[] = { {0} };

	/* FSI-FW may not be loaded by MB2 depending on OPT_FSI_DISABLE fuse */
	if (!tegra_fsi_fw_is_loaded()) {
		WARN("%s: Skipping error reporting as FSI-FW is not loaded\n", __func__);
		return;
	}

	error_report_frame->errorcode = 0U;
	error_report_frame->error_attribute = 0U;
	error_report_frame->timestamp = 0U;
	error_report_frame->reporterid = (tegra_sivc_reporterid_t)ATF_FATAL_ERR_SECURE;

	CHECK_ERROR_STUB(tegra_sivc_write(error_report_frame, SIVC_FATAL_ERROR, target_cpu));
#endif
	/* Power off the system */
	plat_halt_system();
}
