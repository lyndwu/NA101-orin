/*
 * Copyright (c) 2024-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdint.h>
#include <lib/utils_def.h>
#include <lib/mmio.h>
#include <common/debug.h>
#include <drivers/delay_timer.h>
#if (GICV4_SUPPORT_GIC700_FMU && GICV3_SUPPORT_GIC600AE_FMU)
#error "can't support GIC700 FMU and GIC600 FMU at the same time"
#endif
#if GICV4_SUPPORT_GIC700_FMU
#include <drivers/arm/gic700_fainlight_fmu.h>
#endif
#if GICV3_SUPPORT_GIC600AE_FMU
#include <drivers/arm/gic600ae_fmu.h>
#endif

#define GICFMU_IDLE_TIMEOUT_US		U(2000000)

/* Helper function to wait until FMU is ready to accept the next command */
void gic_wait_until_fmu_is_idle(uintptr_t base)
{
	uint32_t timeout_count = GICFMU_IDLE_TIMEOUT_US;
	uint64_t status;

	/* wait until status is 'busy' */
	do {
		status = (gic_fmu_read_status(base) & BIT(0));

		if (timeout_count-- == 0U) {
			ERROR("GIC700 FainLight FMU is not responding\n");
			panic();
		}

		udelay(1U);

	} while (status == FMU_STATUS_BUSY);
}

/* Check if FMU status indicates an error */
void gic_fmu_check_status(uintptr_t base)
{
	uint32_t status = gic_fmu_read_status(base);

	if ((status & FMU_STATUS_ERROR_MASK) != 0U) {
		WARN("GIC FMU previous command failed with status 0x%x\n",
			status);
	}
}

/*******************************************************************************
 * GIC FMU functions for accessing the Fault Management Unit registers
 ******************************************************************************/

/*
 * Accessors to read the Error Record Feature Register bits corresponding
 * to an error record 'n'
 */
uint64_t gic_fmu_read_errfr(uintptr_t base, unsigned int n)
{
	return GIC_FMU_READ_64(base, GICFMU_ERRFR, n);
}

/*
 * Accessors to read the Error Record Control Register bits corresponding
 * to an error record 'n'
 */
uint64_t gic_fmu_read_errctlr(uintptr_t base, unsigned int n)
{
	return GIC_FMU_READ_64(base, GICFMU_ERRCTLR, n);
}

/*
 * Accessors to read the Error Record Primary Status Register bits
 * corresponding to an error record 'n'
 */
uint64_t gic_fmu_read_errstatus(uintptr_t base, unsigned int n)
{
	return GIC_FMU_READ_64(base, GICFMU_ERRSTATUS, n);
}

/*
 * Accessors to read the Error Group Status Register
 */
uint64_t gic_fmu_read_errgsr(uintptr_t base)
{
	return GIC_FMU_READ_64(base, GICFMU_ERRGSR, 0U);
}

/*
 * Accessors to read the FMU Status Register
 */
uint32_t gic_fmu_read_status(uintptr_t base)
{
	assert(!check_uptr_overflow(base, GICFMU_STATUS));
	return mmio_read_32(base + GICFMU_STATUS);
}

/*
 * Accessors to read the Error Record ID Register
 */
uint32_t gic_fmu_read_erridr(uintptr_t base)
{
	assert(!check_uptr_overflow(base, GICFMU_ERRIDR));
	return mmio_read_32(base + GICFMU_ERRIDR);
}

/*
 * Accessors to write a 64 bit value to the Error Record Control Register
 */
void gic_fmu_write_errctlr(uintptr_t base, unsigned int n, uint64_t val)
{
	GIC_FMU_WRITE_64(base, GICFMU_ERRCTLR, n, val);
}

/*
 * Accessors to write a 64 bit value to the Error Record Primary Status
 * Register
 */
void gic_fmu_write_errstatus(uintptr_t base, unsigned int n, uint64_t val)
{
	/* Wait until FMU is ready before writing */
	GIC_FMU_WRITE_ON_IDLE_64(base, GICFMU_ERRSTATUS, n, val);
}

/*
 * Accessors to write a 32 bit value to the Safety Mechanism Enable Register
 */
void gic_fmu_write_smen(uintptr_t base, uint32_t val)
{
	/* Wait until FMU is ready before writing */
	GIC_FMU_WRITE_ON_IDLE_32(base, GICFMU_SMEN, val);
}

/*
 * Accessors to write a 32 bit value to the Safety Mechanism Inject Error
 * Register
 */
void gic_fmu_write_sminjerr(uintptr_t base, uint32_t val)
{
	/* Wait until FMU is ready before writing */
	GIC_FMU_WRITE_ON_IDLE_32(base, GICFMU_SMINJERR, val);
}
