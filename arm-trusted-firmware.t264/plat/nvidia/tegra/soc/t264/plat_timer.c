/*
 * Copyright (c) 2023-2024, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch_helpers.h>
#include <assert.h>
#include <lib/mmio.h>
#include <plat/common/platform.h>
#include <tegra_private.h>
#include <drivers/arm/gicv3.h>
#include <drivers/arm/gic_common.h>
#include <tegra264_private.h>

/* accessor for arch timer value and configuration storage */
#define TIMER_REG(c, field) timer_regs[ c ].field
#define SAVE_ARCH_TIMER_REG(c, x) \
	TIMER_REG(c, x) = read_ ## x();

/* accessor for writing the saved value back to arch timers */
#define RESTORE_ARCH_TIMER_REG(c, x) \
	write_ ## x( TIMER_REG(c, x) );

/*****************************************************************************
 * Following are offsets of per-core wake timers registers
 *****************************************************************************/
#define CNTP_CFG_BASE  0x0U
#define CNTP_STATUS_BASE 0x100U
#define CNTP_CVAL_BASE 0x200U
#define CNTP_CFG_EN    0x1U

/******************************************************************************
 * the struct arch_timer_regs contains value of all arch timer configuration
 * registers and CompareValue registers.
 *****************************************************************************/
typedef struct arch_timer_regs {
	uint64_t cntfrq_el0;
	uint64_t cnthctl_el2;

	uint64_t cnthp_ctl_el2;
	uint64_t cnthp_cval_el2;

	uint64_t cnthps_ctl_el2;
	uint64_t cnthps_cval_el2;

	uint64_t cnthv_ctl_el2;
	uint64_t cnthv_cval_el2;

	uint64_t cnthvs_ctl_el2;
	uint64_t cnthvs_cval_el2;

	uint64_t cntkctl_el1;

	uint64_t cntp_ctl_el0;
	uint64_t cntp_cval_el0;

	uint64_t cntpoff_el2;

	uint64_t cntps_ctl_el1;
	uint64_t cntps_cval_el1;

	uint64_t cntv_ctl_el0;
	uint64_t cntv_cval_el0;

	uint64_t cntvoff_el2;

} arch_timer_regs_t;

static arch_timer_regs_t timer_regs[PLATFORM_CORE_COUNT];

/*
 * Save the arch timer values in intenral data structure
 */
static void t264_save_arch_timers(void)
{
	uint32_t core = plat_my_core_pos();

	SAVE_ARCH_TIMER_REG(core, cntfrq_el0);
	SAVE_ARCH_TIMER_REG(core, cntp_ctl_el0);
	SAVE_ARCH_TIMER_REG(core, cntp_cval_el0);
	SAVE_ARCH_TIMER_REG(core, cntv_ctl_el0);
	SAVE_ARCH_TIMER_REG(core, cntv_cval_el0);

	SAVE_ARCH_TIMER_REG(core, cntkctl_el1);
	SAVE_ARCH_TIMER_REG(core, cntps_ctl_el1);
	SAVE_ARCH_TIMER_REG(core, cntps_cval_el1);

	SAVE_ARCH_TIMER_REG(core, cnthctl_el2);
	SAVE_ARCH_TIMER_REG(core, cnthp_ctl_el2);
	SAVE_ARCH_TIMER_REG(core, cnthp_cval_el2);

	SAVE_ARCH_TIMER_REG(core, cntpoff_el2);
	SAVE_ARCH_TIMER_REG(core, cntvoff_el2);
	SAVE_ARCH_TIMER_REG(core, cnthv_ctl_el2);
	SAVE_ARCH_TIMER_REG(core, cnthv_cval_el2);

	if (read_scr_el3() & SCR_EEL2_BIT) {
		SAVE_ARCH_TIMER_REG(core, cnthps_ctl_el2);
		SAVE_ARCH_TIMER_REG(core, cnthps_cval_el2);
		SAVE_ARCH_TIMER_REG(core, cnthvs_ctl_el2);
		SAVE_ARCH_TIMER_REG(core, cnthvs_cval_el2);
	}
}

/*
 * Restore the arch timers with saved value
 */
void t264_restore_arch_timers(void)
{
	uint32_t core = plat_my_core_pos();

	RESTORE_ARCH_TIMER_REG(core, cntfrq_el0);
	RESTORE_ARCH_TIMER_REG(core, cntp_cval_el0);
	RESTORE_ARCH_TIMER_REG(core, cntp_ctl_el0);
	RESTORE_ARCH_TIMER_REG(core, cntv_cval_el0);
	RESTORE_ARCH_TIMER_REG(core, cntv_ctl_el0);

	RESTORE_ARCH_TIMER_REG(core, cntkctl_el1);
	RESTORE_ARCH_TIMER_REG(core, cntps_cval_el1);
	RESTORE_ARCH_TIMER_REG(core, cntps_ctl_el1);

	RESTORE_ARCH_TIMER_REG(core, cnthctl_el2);
	RESTORE_ARCH_TIMER_REG(core, cnthp_cval_el2);
	RESTORE_ARCH_TIMER_REG(core, cnthp_ctl_el2);

	RESTORE_ARCH_TIMER_REG(core, cntpoff_el2);
	RESTORE_ARCH_TIMER_REG(core, cntvoff_el2);
	RESTORE_ARCH_TIMER_REG(core, cnthv_cval_el2);
	RESTORE_ARCH_TIMER_REG(core, cnthv_ctl_el2);

	if (read_scr_el3() & SCR_EEL2_BIT) {
		RESTORE_ARCH_TIMER_REG(core, cnthps_cval_el2);
		RESTORE_ARCH_TIMER_REG(core, cnthps_ctl_el2);
		RESTORE_ARCH_TIMER_REG(core, cnthvs_cval_el2);
		RESTORE_ARCH_TIMER_REG(core, cnthvs_ctl_el2);
	}

	memset((void *)&timer_regs[core], 0, sizeof(timer_regs[core]));
}

/*
 * Disable the per-core wake timer
 *
 * This is done by setting config register with 0 and
 * program the CompareValue register with the maximum
 * value which will never be reached.
 */
void t264_disable_wake_timer(void)
{
	uint64_t mpidr = read_mpidr_el1();
	uintptr_t base = TEGRA_MMCRAB_IH_TIMER_BASE;
	uint64_t cluster = MPIDR_AFFLVL2_VAL(mpidr);
	uint64_t die = MPIDR_AFFLVL3_VAL(mpidr);

	base += TEGRA_REMOTE_CHIP_MEM_OFFSET(die);
	base += (cluster * 8U);

	/*
	 * either writing 0 to CNTP_CFG, or writing a unlikely large value
	 * to CNTP_CVAL register, can disable per-core wake timer. do both
	 * here.
	 */
	mmio_write_64(base + CNTP_CFG_BASE, 0U);
	mmio_write_64(base + CNTP_CVAL_BASE, UINT64_MAX);

	/*
	 * it takes some processor cycles for the GIC state to be updated
	 * after per-core wake timer is programmed. wait until this is
	 * confirmed. otherwise, there is a small chance that the GIC might
	 * still signal the interrupt to CPU, which will raise an interrupt
	 * exception once it changes to lower exception levels where IRQ/FIQ
	 * is enabled.
	 */
	while (tegra_gicv3_is_interrupt_pending(TEGRA_TIMER_PPI_PRIVATE)) {
		; /* do nothing */
	}
}

#define ENABLE_BIT	BIT(0)
static uint64_t t264_get_nearest_expiring_timer_val(void)
{
	uint64_t val = ULONG_MAX;
	uint32_t core = plat_my_core_pos();

	/*
	 * the ENABLE_BIT (b[0]) of these config registers shows whether
	 * these timers are enabled or not. So, only save the value if
	 * timer is actually enabled
	 */
	if (timer_regs[core].cnthp_ctl_el2 & ENABLE_BIT) {
		if (val > timer_regs[core].cnthp_cval_el2) {
			val = timer_regs[core].cnthp_cval_el2;
		}
	}

	if (timer_regs[core].cnthps_ctl_el2 & ENABLE_BIT) {
		if (val > timer_regs[core].cnthps_cval_el2) {
			val = timer_regs[core].cnthps_cval_el2;
		}
	}

	if (timer_regs[core].cnthv_ctl_el2 & ENABLE_BIT) {
		if (val > timer_regs[core].cnthv_cval_el2) {
			val = timer_regs[core].cnthv_cval_el2;
		}
	}

	if (timer_regs[core].cnthvs_ctl_el2 & ENABLE_BIT) {
		if (val > timer_regs[core].cnthvs_cval_el2) {
			val = timer_regs[core].cnthvs_cval_el2;
		}
	}

	if (timer_regs[core].cntp_ctl_el0 & ENABLE_BIT) {
		if (val > timer_regs[core].cntp_cval_el0) {
			val = timer_regs[core].cntp_cval_el0;
		}
	}

	if (timer_regs[core].cntv_ctl_el0 & ENABLE_BIT) {
		if (val > timer_regs[core].cntv_cval_el0) {
			val = timer_regs[core].cntv_cval_el0;
		}
	}

	if (timer_regs[core].cntps_ctl_el1 & ENABLE_BIT) {
		if ((val > timer_regs[core].cntps_cval_el1) &&
				(timer_regs[core].cntps_cval_el1 > 0U)) {
			val = timer_regs[core].cntps_cval_el1;
		}
	}

	return val;
}

/*
 * Program per-core wake timer
 *
 * This function is called at suspend entry. It programs per-core
 * wake up with the earliest expiring arch timer value. The per-core
 * wake timer will generate an interrupt when expired. The interrupt
 * will wake up the CPU from suspend state.
 */
void t264_program_wake_timer(void)
{
	uint64_t val;
	uint64_t mpidr = read_mpidr_el1();
	uintptr_t base = TEGRA_MMCRAB_IH_TIMER_BASE;
	uint64_t cluster = MPIDR_AFFLVL2_VAL(mpidr);
	uint64_t die = MPIDR_AFFLVL3_VAL(mpidr);

	base += TEGRA_REMOTE_CHIP_MEM_OFFSET(die);
	base += (cluster * 8U);

	/*
	 * For CC7, arch timers will be lost due to power gating.
	 * Therefore, save all the arch timers
	 */
	t264_save_arch_timers();

	/*
	 * CPU, once enters C7/CC7, is woken up by the nearest expiring timer.
	 * For example, the kernel time keeping is using cnthp_cval_el2, while
	 * another piece of software is using cntps_cval_el1. The one that
	 * expires first shall be used to wake up the CPU.
	 */
	val = t264_get_nearest_expiring_timer_val();

	/*
	 * there is one wake timer for each core. this timer keeps running when
	 * CPU is in CC7 suspend, thus is used as wake source.
	 */
	mmio_write_64(base + CNTP_CVAL_BASE, val);
	mmio_write_64(base + CNTP_CFG_BASE, CNTP_CFG_EN);

	VERBOSE("to wake up at %lu, current = %lu\n", val, read_cntpct_el0());
}
