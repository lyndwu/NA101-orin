/*
 * Copyright (c) 2021-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef GICX00_FMU_H
#define GICX00_FMU_H

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

/* Macro to write 32-bit FMU registers */
#define GIC_FMU_WRITE_32(base, reg, val) \
	do { \
		assert(!check_uptr_overflow((base), (reg))); \
		/* \
		 * This register receives the unlock key that is required for \
		 * writes to FMU registers to be successful. \
		 */ \
		mmio_write_32(((base) + GICFMU_KEY), 0xBE); \
		/* Perform the actual write */ \
		mmio_write_32((base) + (reg), (val)); \
	} while (false)

/* Macro to read 64-bit FMU registers */
#define GIC_FMU_READ_64(base, reg, n) \
	({ \
		assert(!check_uptr_overflow((reg##_HI), ((n) * 64UL))); \
		assert(!check_uptr_overflow((base), (reg##_HI) + ((n) * 64UL))); \
		/* \
		 * APB bus is 32-bit wide; so split the 64-bit write into \
		 * two 32-bit reads \
		 */ \
		uint64_t x = (uint64_t)mmio_read_32((base) + (reg##_LO) + ((n) * 64UL)); \
		x |= ((uint64_t)mmio_read_32((base) + (reg##_HI) + ((n) * 64UL)) << 32); \
		x; \
	})

/* Macro to write 64-bit FMU registers */
#define GIC_FMU_WRITE_64(base, reg, n, val) \
	do { \
		assert(!check_uptr_overflow((reg##_HI), ((n) * 64UL))); \
		assert(!check_uptr_overflow((base), (reg##_HI) + ((n) * 64UL))); \
		/* \
		 * This register receives the unlock key that is required for \
		 * writes to FMU registers to be successful. \
		 */ \
		mmio_write_32(((base) + GICFMU_KEY), 0xBE); \
		/* \
		 * APB bus is 32-bit wide; so split the 64-bit write into \
		 * two 32-bit writes \
		 */ \
		mmio_write_32((base) + (reg##_LO) + ((n) * 64), (val)); \
		mmio_write_32((base) + (reg##_HI) + ((n) * 64), (val)); \
	} while (false)

#define GIC_FMU_WRITE_ON_IDLE_32(base, reg, val) \
	do { \
		/* Wait until FMU is ready */ \
		gic_wait_until_fmu_is_idle(base); \
		/* Actual register write */ \
		GIC_FMU_WRITE_32((base), (reg), (val)); \
		/* Wait until FMU is ready */ \
		gic_wait_until_fmu_is_idle(base); \
		/* check FMU status */ \
		gic_fmu_check_status(base); \
	} while (false)

#define GIC_FMU_WRITE_ON_IDLE_64(base, reg, n, val) \
	do { \
		/* Wait until FMU is ready */ \
		gic_wait_until_fmu_is_idle(base); \
		/* Actual register write */ \
		GIC_FMU_WRITE_64((base), reg, (n), (val)); \
		/* Wait until FMU is ready */ \
		gic_wait_until_fmu_is_idle(base); \
		/* check FMU status */ \
		gic_fmu_check_status(base); \
	} while (false)

/*******************************************************************************
 * Common FMU EL3 driver API for GIC600 and GIC700
 ******************************************************************************/

void gic_wait_until_fmu_is_idle(uintptr_t base);
void gic_fmu_check_status(uintptr_t base);
uint64_t gic_fmu_read_errfr(uintptr_t base, unsigned int n);
uint64_t gic_fmu_read_errctlr(uintptr_t base, unsigned int n);
uint64_t gic_fmu_read_errstatus(uintptr_t base, unsigned int n);
uint64_t gic_fmu_read_errgsr(uintptr_t base);
uint32_t gic_fmu_read_status(uintptr_t base);
uint32_t gic_fmu_read_erridr(uintptr_t base);
void gic_fmu_write_errctlr(uintptr_t base, unsigned int n, uint64_t val);
void gic_fmu_write_errstatus(uintptr_t base, unsigned int n, uint64_t val);
void gic_fmu_write_smen(uintptr_t base, uint32_t val);
void gic_fmu_write_sminjerr(uintptr_t base, uint32_t val);
void gic_fmu_disable_all_sm_blkid(uintptr_t base, unsigned int blkid);

#endif  /* GICX00_FMU_H */
