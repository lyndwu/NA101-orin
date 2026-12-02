/*
 * Copyright (c) 2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef __WDT_H__
#define __WDT_H__

#include <stdint.h>
#include <utils_def.h>

/* WDT register offsets in TOP_TKE */
#define TKE_TOP_WDT0_WDTCR		ULL(0x110000)
#define TKE_TOP_WDT0_WDTSR		ULL(0x110004)
#define TKE_TOP_WDT0_WDTCMDR		ULL(0x110008)
#define TKE_TOP_WDT0_WDTUR		ULL(0x11000C)

/* WDT configuration register fields */
#define TKE_WDT0_TIMERSRC_MASK		GENMASK_32(3, 0)
#define TKE_WDT0_TIMERSRC_SHIFT		0
#define TKE_WDT0_PERIOD_MASK		GENMASK_32(11, 4)
#define TKE_WDT0_PERIOD_SHIFT		4
#define TKE_WDT0_LOCALIRQEN_BIT		BIT_32(12)
#define TKE_WDT0_LOCALFIQEN_BIT		BIT_32(13)
#define TKE_WDT0_REMOTEIRQEN_BIT	BIT_32(14)
#define TKE_WDT0_SYSDBGRSTEN_BIT	BIT_32(15)
#define TKE_WDT0_SYSPORRSTEN_BIT	BIT_32(16)
#define TKE_WDT0_WINOPEN_BIT		BIT_32(17)
#define TKE_WDT0_CHLNGRSPEN_BIT		BIT_32(18)
#define TKE_WDT0_TSCREFEN_BIT		BIT_32(19)
#define TKE_WDT0_ERRTHRES_MASK		GENMASK_32(22, 20)
#define TKE_WDT0_ERRTHRES_SHIFT		20
#define TKE_WDT0_ERRTHRES_MAX		((uint32_t)7U)
#define TKE_WDT0_RSTERRACT_MASK	        GENMASK_32(24, 23)
#define TKE_WDT0_RSTERRACT_SHIFT	23
#define TKE_WDT0_DISWDTFREEZE_BIT	BIT_32(25)
#define TKE_WDT0_WINDOWRESTARTDIS_MASK	GENMASK_32(31, 28)
#define TKE_WDT0_WINDOWRESTARTDIS_SHIFT	28

/* WDT command register fields */
#define TKE_WDT0_FORCEERR_BIT		BIT_32(3)
#define TKE_WDT0_STICKYSTART_BIT	BIT_32(2)
#define TKE_WDT0_DISABLECOUNTER_BIT	BIT_32(1)
#define TKE_WDT0_STARTCOUNTER_BIT	BIT_32(0)

#define WDT_UNLOCK_PATTERN		U(50266)

/* Public functions */
void tegra_enable_wdt(uint32_t tsc_bit, uint32_t num_timer_periods);
void tegra_disable_wdt(void);

#endif /* __WDT_H__ */
