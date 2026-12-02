/*
 * Copyright (c) 2022-2023, Arm Limited. All rights reserved.
 * Copyright (c) 2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch.h>
#include <asm_macros.S>
#include <common/bl_common.h>
#include <neoverse_poseidon.h>
#include <cpu_macros.S>
#include <wa_cve_2025_0647_cpprctx.h>
#include <plat_macros.S>

/* Hardware handled coherency */
#if HW_ASSISTED_COHERENCY == 0
#error "Neoverse Poseidon must be compiled with HW_ASSISTED_COHERENCY enabled"
#endif

/* 64-bit only core */
#if CTX_INCLUDE_AARCH32_REGS == 1
#error "Neoverse Poseidon supports only AArch64. Compile with CTX_INCLUDE_AARCH32_REGS=0"
#endif

workaround_reset_start neoverse_poseidon, CVE(2022,23960), WORKAROUND_CVE_2022_23960
	sysreg_bit_set NEOVERSE_POSEIDON_CPUACTLR4_EL1, NEOVERSE_POSEIDON_CPUACTLR4_EL1_BIT_10
	sysreg_bit_set NEOVERSE_POSEIDON_CPUACTLR4_EL1, NEOVERSE_POSEIDON_CPUACTLR4_EL1_BIT_11
workaround_reset_end neoverse_poseidon, CVE(2022,23960)

check_erratum_chosen neoverse_poseidon, CVE(2022, 23960), WORKAROUND_CVE_2022_23960

workaround_reset_start neoverse_poseidon, ERRATUM(3312417), ERRATA_POSEIDON_3312417
	/* Disable speculative loads */
	msr	SSBS, xzr

	/*
	 * On affected cores "MSR SSBS, #0" instructions may not affect
	 * subsequent speculative instructions, which may permit unexepected
	 * speculative store bypassing.
	 *
	 * Work around this problem by placing a speculation barrier after
	 * ATF changes to SSBS.
	 */
	speculation_barrier
workaround_reset_end neoverse_poseidon, ERRATUM(3312417)

check_erratum_range neoverse_poseidon, ERRATUM(3312417), CPU_REV(0, 0), CPU_REV(0, 1)

workaround_reset_start neoverse_poseidon, ERRATUM(3864536), ERRATA_POSEIDON_3864536
	sysreg_bit_set NEOVERSE_POSEIDON_CPUACTLR2_EL1, NEOVERSE_POSEIDON_CPUACTLR2_EL1_BIT_22
workaround_reset_end neoverse_poseidon, ERRATUM(3864536)

check_erratum_range neoverse_poseidon, ERRATUM(3864536), CPU_REV(0, 0), CPU_REV(0, 2)

/* -------------------------------------------------------
 * Errata Workaround for Neoverse Poseidon Erratum 2970647
 *
 * This applies to revisions r0p0. It is still open.
 * Applied during CPU reset.
 *
 * "x0: variant[4:7] and revision[0:3] of current cpu."
 * "Shall clobber: x0-x17"
 * -------------------------------------------------------
 */
workaround_reset_start neoverse_poseidon, ERRATUM(2970647), ERRATA_POSEIDON_2970647
	/*
	 * implicitly add ISB when reading
	 * either MPIDR_EL1 or MIDR_EL1
	 */
	ldr	x0, =0x1
	msr	CPUPSELR_EL3, x0
	ldr	x0, =0xd5380000
	msr	CPUPOR_EL3, x0
	ldr	x0, =0xFFFFFF40
	msr	CPUPMR_EL3, x0
	ldr	x0, =0x000080010033f
	msr	CPUPCR_EL3, x0
	isb
workaround_reset_end neoverse_poseidon, ERRATUM(2970647)

check_erratum_ls neoverse_poseidon, ERRATUM(2970647), CPU_REV(0, 0)

/* -------------------------------------------------------
 * Errata Workaround for Neoverse Poseidon Erratum 3734562
 *
 * This applies to revisions r0p0 and r0p1. It is fixed in r0p2.
 * Applied during CPU reset.
 *
 * "x0: variant[4:7] and revision[0:3] of current cpu."
 * "Shall clobber: x0-x17"
 * -------------------------------------------------------
 */
workaround_reset_start neoverse_poseidon, ERRATUM(3734562), ERRATA_POSEIDON_3734562
	/*
	 * This erratum can be avoided through the following
	 * write sequence to several IMPLEMENTATION DEFINED
	 * registers, which will execute a PSB following the
	 * TSB CSYNC. The code sequence should be applied
	 * early in the boot sequence prior to executing a
	 * TSB CSYNC.
	 */
	ldr	x0, =NEOVERSE_POSEIDON_CPUPSELR_EL3_PATCH
	msr	NEOVERSE_POSEIDON_CPUPSELR_EL3, x0
	ldr	x0, =NEOVERSE_POSEIDON_CPUPOR_EL3_PATCH
	msr	NEOVERSE_POSEIDON_CPUPOR_EL3, x0
	ldr	x0, =NEOVERSE_POSEIDON_CPUPMR_EL3_PATCH
	msr	NEOVERSE_POSEIDON_CPUPMR_EL3, x0
	ldr	x0, =NEOVERSE_POSEIDON_CPUPCR_EL3_PATCH
	msr	NEOVERSE_POSEIDON_CPUPCR_EL3, x0
	isb
workaround_reset_end neoverse_poseidon, ERRATUM(3734562)

check_erratum_range neoverse_poseidon, ERRATUM(3734562), CPU_REV(0, 0), CPU_REV(0, 1)

workaround_reset_start neoverse_poseidon, CVE(2024,7881), WORKAROUND_CVE_2024_7881
        sysreg_bit_set NEOVERSE_POSEIDON_CPUACTLR6_EL1, NEOVERSE_POSEIDON_CPUACTLR6_EL1_BIT_41
workaround_reset_end neoverse_poseidon, CVE(2024,7881)

check_erratum_chosen neoverse_poseidon, CVE(2024,7881), WORKAROUND_CVE_2024_7881

workaround_reset_start neoverse_poseidon, ERRATUM(3604867), ERRATA_POSEIDON_3604867
	sysreg_bit_set NEOVERSE_POSEIDON_CPUACTLR3_EL1, NEOVERSE_POSEIDON_CPUACTLR3_EL1_BIT_58
workaround_reset_end neoverse_poseidon, ERRATUM(3604867)

check_erratum_chosen neoverse_poseidon, ERRATUM(3604867), ERRATA_POSEIDON_3604867

workaround_reset_start neoverse_poseidon, CVE(2024, 5660), WORKAROUND_CVE_2024_5660
	/* --------------------------------------------------------
	 * Disable the hardware page aggregation
	 * by setting the CPUECTLR_EL1[46] to 1.
	 * --------------------------------------------------------
	 */
	sysreg_bit_set	NEOVERSE_POSEIDON_CPUECTLR_EL1, NEOVERSE_POSEIDON_CPUECTLR_EL1_BIT_46
workaround_reset_end neoverse_poseidon, CVE(2024, 5660)

check_erratum_chosen neoverse_poseidon, CVE(2024, 5660), WORKAROUND_CVE_2024_5660

workaround_reset_start neoverse_poseidon, ERRATUM(3090385), ERRATA_POSEIDON_3090385
	sysreg_bit_set NEOVERSE_POSEIDON_CPUACTLR3_EL1, NEOVERSE_POSEIDON_CPUACTLR3_EL1_BIT_13
	sysreg_bit_set NEOVERSE_POSEIDON_CPUACTLR3_EL1, NEOVERSE_POSEIDON_CPUACTLR3_EL1_BIT_14
	sysreg_bit_set NEOVERSE_POSEIDON_CPUACTLR_EL1, NEOVERSE_POSEIDON_CPUACTLR_EL1_BIT_52
workaround_reset_end neoverse_poseidon, ERRATUM(3090385)

check_erratum_chosen neoverse_poseidon, ERRATUM(3090385),  CPU_REV(0, 0)

/*
 * Instruction patch sequence to trap 'cpp rctx' instructions to EL3. Enables
 * mitigation for CVE-2025-0647.
 */
workaround_reset_start neoverse_poseidon, CVE(2025, 647), WORKAROUND_CVE_2025_0647
	mov	x0, #WA_PATCH_SLOT(3)
	bl	wa_cve_2025_0647_instruction_patch
workaround_reset_end neoverse_poseidon, CVE(2025, 647)

check_erratum_chosen neoverse_poseidon, CVE(2025, 647), WORKAROUND_CVE_2025_0647

func neoverse_poseidon_impl_defined_el3_handler
	mov	x0, #0

	/* See if this call came from trap handler. */
	cmp	x1, #EC_IMP_DEF_EL3
	bne	wa_cve_2025_0647_do_cpp_wa
	orr	x0, x0, #WA_IS_TRAP_HANDLER
	b	wa_cve_2025_0647_do_cpp_wa
endfunc neoverse_poseidon_impl_defined_el3_handler

	/* ---------------------------------------------
	 * HW will do the cache maintenance while powering down
	 * ---------------------------------------------
	 */
func neoverse_poseidon_core_pwr_dwn
	/* ---------------------------------------------
	 * Enable CPU power down bit in power control register
	 * ---------------------------------------------
	 */
	sysreg_bit_set NEOVERSE_POSEIDON_CPUPWRCTLR_EL1, \
		NEOVERSE_POSEIDON_CPUPWRCTLR_EL1_CORE_PWRDN_BIT

	isb
	ret
endfunc neoverse_poseidon_core_pwr_dwn

cpu_reset_func_start neoverse_poseidon
cpu_reset_func_end neoverse_poseidon

errata_report_shim neoverse_poseidon

	/* ---------------------------------------------
	 * This function provides Neoverse-Poseidon specific
	 * register information for crash reporting.
	 * It needs to return with x6 pointing to
	 * a list of register names in ascii and
	 * x8 - x15 having values of registers to be
	 * reported.
	 * ---------------------------------------------
	 */
.section .rodata.neoverse_poseidon_regs, "aS"
neoverse_poseidon_regs:  /* The ascii list of register names to be reported */
	.asciz	"cpuectlr_el1", ""

func neoverse_poseidon_cpu_reg_dump
	adr	x6, neoverse_poseidon_regs
	mrs	x8, NEOVERSE_POSEIDON_CPUECTLR_EL1
	ret
endfunc neoverse_poseidon_cpu_reg_dump

declare_cpu_ops_eh neoverse_poseidon, NEOVERSE_POSEIDON_MIDR, \
	neoverse_poseidon_reset_func, \
	neoverse_poseidon_impl_defined_el3_handler, \
	neoverse_poseidon_core_pwr_dwn
