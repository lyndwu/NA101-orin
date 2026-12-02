/*
 * Copyright (c) 2024-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch.h>
#include <asm_macros.S>
#include <common/bl_common.h>
#include <olympus.h>
#include <cpu_macros.S>
#include <plat_macros.S>

/* Hardware handled coherency */
#if HW_ASSISTED_COHERENCY == 0
#error "Olympus must be compiled with HW_ASSISTED_COHERENCY enabled"
#endif

/* 64-bit only core */
#if CTX_INCLUDE_AARCH32_REGS == 1
#error "Olympus supports only AArch64. Compile with CTX_INCLUDE_AARCH32_REGS=0"
#endif

cpu_reset_prologue olympus

workaround_reset_start olympus, CVE(2024,7881), WORKAROUND_CVE_2024_7881
	sysreg_bit_set OLYMPUS_CPUACTLR6_EL1, OLYMPUS_CPUACTLR6_EL1_BIT_41
workaround_reset_end olympus, CVE(2024,7881)

check_erratum_chosen olympus, CVE(2024,7881), WORKAROUND_CVE_2024_7881

workaround_reset_start olympus, ERRATUM(5159927), ERRATA_OLYMPUS_5159927
	sysreg_bit_clear OLYMPUS_NV_CPUACTLR11_EL1, \
		OLYMPUS_NV_CPUACTLR11_EL1_BIT_35
	sysreg_bit_clear OLYMPUS_NV_CPUACTLR11_EL1, \
		OLYMPUS_NV_CPUACTLR11_EL1_BIT_36
	sysreg_bit_clear OLYMPUS_NV_CPUACTLR11_EL1, \
		OLYMPUS_NV_CPUACTLR11_EL1_BIT_37
	sysreg_bit_clear OLYMPUS_NV_CPUACTLR11_EL1, \
		OLYMPUS_NV_CPUACTLR11_EL1_BIT_38
	sysreg_bit_clear OLYMPUS_NV_CPUACTLR11_EL1, \
		OLYMPUS_NV_CPUACTLR11_EL1_BIT_39
workaround_reset_end olympus, ERRATUM(5159927)

check_erratum_chosen olympus, ERRATUM(5159927), ERRATA_OLYMPUS_5159927

workaround_reset_start olympus, ERRATUM(5167398), ERRATA_OLYMPUS_5167398
	sysreg_bit_clear OLYMPUS_NV_CPUACTLR18_EL1, \
		OLYMPUS_NV_CPUACTLR18_EL1_BIT_17_16_MASK
workaround_reset_end olympus, ERRATUM(5167398)

check_erratum_chosen olympus, ERRATUM(5167398), ERRATA_OLYMPUS_5167398

workaround_reset_start olympus, ERRATUM(5167426), ERRATA_OLYMPUS_5167426
	mrs	x1, OLYMPUS_NV_CPUACTLR2_EL1
	mov_imm	x0, (BIT(57) | BIT(56) | BIT(55) | BIT(18))
	orr	x1, x1, x0
	msr	OLYMPUS_NV_CPUACTLR2_EL1, x1

	sysreg_bit_set OLYMPUS_NV_CPUACTLR6_EL1, (BIT(63) | BIT(62) | BIT(61))

	sysreg_bit_set OLYMPUS_NV_CPUACTLR7_EL1, BIT(18)
workaround_reset_end olympus, ERRATUM(5167426)

check_erratum_chosen olympus, ERRATUM(5167426), ERRATA_OLYMPUS_5167426

workaround_reset_start olympus, ERRATUM(5178133), ERRATA_OLYMPUS_5178133
	mrs x0, OLYMPUS_NV_CPUACTLR17_EL1
	mov x1, #OLYMPUS_NV_CPUACTLR17_EL1_BIT_46
	and x1, x0, x1
	cbz x1, 1f
	mov x2, #0
	b 2f
1:	mov x2, #OLYMPUS_NV_CPUACTLR17_EL1_BIT_37
2:	orr x0, x0, x2
	msr OLYMPUS_NV_CPUACTLR17_EL1, x0
workaround_reset_end olympus, ERRATUM(5178133)

check_erratum_chosen olympus, ERRATUM(5178133), ERRATA_OLYMPUS_5178133

workaround_reset_start olympus, ERRATUM(5187725), ERRATA_OLYMPUS_5187725
	sysreg_bit_clear OLYMPUS_CPUECTLR2_EL1, OLYMPUS_CPUECTLR2_EL1_BIT_4_3_MASK
	sysreg_bit_set OLYMPUS_CPUECTLR2_EL1, OLYMPUS_CPUECTLR2_EL1_BIT_16_15_MASK
	sysreg_bitfield_insert OLYMPUS_NV_CPUACTLR11_EL1, OLYMPUS_NV_CPUACTLR11_EL1_BIT_3_0_PROD_VALUE, \
		OLYMPUS_NV_CPUACTLR11_EL1_BIT_3_0_SHIFT, OLYMPUS_NV_CPUACTLR11_EL1_BIT_3_0_WIDTH
	sysreg_bit_set OLYMPUS_NV_CPUACTLR11_EL1, OLYMPUS_NV_CPUACTLR11_EL1_BIT_6_4_MASK
workaround_reset_end olympus, ERRATUM(5187725)

check_erratum_chosen olympus, ERRATUM(5187725), ERRATA_OLYMPUS_5187725

workaround_reset_start olympus, ERRATUM(5200722), ERRATA_OLYMPUS_5200722
	mrs x0, actlr_el3
	ubfx x0, x0, #OLYMPUS_ACTLR_EL3_BIT_2_SHIFT, \
		#OLYMPUS_ACTLR_EL3_BIT_2_TO_3_WIDTH
	cmp x0, #0
	cset x0, ne
	mov x2, #3
	mov x3, #0
	csel x2, x2, x3, ne
	lsl x2, x2, #OLYMPUS_NV_CPUACTLR0_EL1_BIT_5_SHIFT
	mrs x1, OLYMPUS_NV_CPUACTLR0_EL1
	orr x1, x1, x2
	msr OLYMPUS_NV_CPUACTLR0_EL1, x1
workaround_reset_end olympus, ERRATUM(5200722)

check_erratum_chosen olympus, ERRATUM(5200722), ERRATA_OLYMPUS_5200722

workaround_reset_start olympus, ERRATUM(5207747), ERRATA_OLYMPUS_5207747
	sysreg_bit_set OLYMPUS_NV_CPUACTLR22_EL1, OLYMPUS_NV_CPUACTLR22_BIT_58
workaround_reset_end olympus, ERRATUM(5207747)

check_erratum_chosen olympus, ERRATUM(5207747), ERRATA_OLYMPUS_5207747

workaround_reset_start olympus, ERRATUM(5243607), ERRATA_OLYMPUS_5243607
	sysreg_bit_set OLYMPUS_NV_CPUACTLR14_EL1, OLYMPUS_NV_CPUACTLR14_EL1_BIT_27
workaround_reset_end olympus, ERRATUM(5243607)

check_erratum_chosen olympus, ERRATUM(5243607), ERRATA_OLYMPUS_5243607

workaround_reset_start olympus, ERRATUM(5245379), ERRATA_OLYMPUS_5245379
	sysreg_bit_set OLYMPUS_CPUACTLR3_EL1, OLYMPUS_CPUACTLR3_EL1_BIT_23
workaround_reset_end olympus, ERRATUM(5245379)

check_erratum_chosen olympus, ERRATUM(5245379), ERRATA_OLYMPUS_5245379

workaround_reset_start olympus, ERRATUM(5248476), ERRATA_OLYMPUS_5248476
	sysreg_bit_set OLYMPUS_NV_CPUACTLR16_EL1, OLYMPUS_NV_CPUACTLR16_EL1_BIT_29
workaround_reset_end olympus, ERRATUM(5248476)

check_erratum_chosen olympus, ERRATUM(5248476), ERRATA_OLYMPUS_5248476

workaround_reset_start olympus, ERRATUM(5258219), ERRATA_OLYMPUS_5258219
	mrs	x1, OLYMPUS_CPUECTLR_EL1
	mov_imm	x0, (BIT(41) | BIT(40) | BIT(38) | BIT(37) | BIT(36))
	orr	x1, x1, x0
	msr	OLYMPUS_CPUECTLR_EL1, x1
workaround_reset_end olympus, ERRATUM(5258219)

check_erratum_chosen olympus, ERRATUM(5258219), ERRATA_OLYMPUS_5258219

workaround_reset_start olympus, ERRATUM(5261940), ERRATA_OLYMPUS_5261940
	mrs x1, OLYMPUS_NV_CPUACTLR29_EL1
	orr x1, x1, (BIT(13) | BIT(14))
	bic x1, x1, (BIT(16) | BIT(17) | BIT(18) | BIT(19))
	msr OLYMPUS_NV_CPUACTLR29_EL1, x1

	/* OLYMPUS_NV_CPUACTLR7_EL1.B[61] also needs to be cleared before ED */
	sysreg_bit_clear OLYMPUS_NV_CPUACTLR7_EL1, BIT(61)

	dsb sy
workaround_reset_end olympus, ERRATUM(5261940)

check_erratum_chosen olympus, ERRATUM(5261940), ERRATA_OLYMPUS_5261940

workaround_reset_start olympus, ERRATUM(5293162), ERRATA_OLYMPUS_5293162
	sysreg_bit_set OLYMPUS_CPUECTLR_EL1, OLYMPUS_CPUECTLR_EL1_BIT_31
workaround_reset_end olympus, ERRATUM(5293162)

check_erratum_chosen olympus, ERRATUM(5293162), ERRATA_OLYMPUS_5293162

workaround_reset_start olympus, ERRATUM(5293338), ERRATA_OLYMPUS_5293338
	sysreg_bit_set OLYMPUS_NV_CPUACTLR17_EL1, OLYMPUS_NV_CPUACTLR17_EL1_BIT_13
workaround_reset_end olympus, ERRATUM(5293338)

check_erratum_chosen olympus, ERRATUM(5293338), ERRATA_OLYMPUS_5293338

workaround_reset_start olympus, ERRATUM(5301329), ERRATA_OLYMPUS_5301329
        msr OLYMPUS_CPUPSELR_EL3, xzr
        ldr x0, =0x0860fc00
        msr OLYMPUS_CPUPOR_EL3, x0
        ldr x0, =0x3f60fc00
        msr OLYMPUS_CPUPMR_EL3, x0
        ldr x0, =0x8860fc00
        msr OLYMPUS_CPUPOR2_EL3, x0
        ldr x0, =0xbfe0fc00
        msr OLYMPUS_CPUPMR2_EL3, x0
        ldr x0, =0x00000004004003fc
        msr OLYMPUS_CPUPCR_EL3, x0
        mov x0, #2
        msr OLYMPUS_CPUPFR_EL3, x0
        mov x0, #4
        msr OLYMPUS_CPUPSELR_EL3, x0
        ldr x0, =0x38e00000
        msr OLYMPUS_CPUPOR_EL3, x0
        ldr x0, =0x3fe00c00
        msr OLYMPUS_CPUPMR_EL3, x0
        ldr x0, =0x00000004004003fc
        msr OLYMPUS_CPUPCR_EL3, x0
        mov x0, #2
        msr OLYMPUS_CPUPFR_EL3, x0
        isb
workaround_reset_end olympus, ERRATUM(5301329)

check_erratum_chosen olympus, ERRATUM(5301329), ERRATA_OLYMPUS_5301329

workaround_reset_start olympus, ERRATUM(5306616), ERRATA_OLYMPUS_5306616
	sysreg_bit_set OLYMPUS_CPUACTLR2_EL1, OLYMPUS_CPUACTLR2_EL1_BIT_53
workaround_reset_end olympus, ERRATUM(5306616)

check_erratum_chosen olympus, ERRATUM(5306616), ERRATA_OLYMPUS_5306616

workaround_reset_start olympus, ERRATUM(5314433), ERRATA_OLYMPUS_5314433
	sysreg_bit_set OLYMPUS_CPUACTLR3_EL1, OLYMPUS_CPUACTLR3_EL1_BIT_30
workaround_reset_end olympus, ERRATUM(5314433)

check_erratum_chosen olympus, ERRATUM(5314433), ERRATA_OLYMPUS_5314433

workaround_reset_start olympus, ERRATUM(5320953), ERRATA_OLYMPUS_5320953
	sysreg_bit_set OLYMPUS_NV_CPUACTLR3_EL1, OLYMPUS_NV_CPUACTLR3_EL1_BIT_49
workaround_reset_end olympus, ERRATUM(5320953)

check_erratum_chosen olympus, ERRATUM(5320953), ERRATA_OLYMPUS_5320953

workaround_reset_start olympus, ERRATUM(5321031), ERRATA_OLYMPUS_5321031
	sysreg_bit_set OLYMPUS_NV_CPUACTLR16_EL1, OLYMPUS_NV_CPUACTLR16_EL1_BIT_30
workaround_reset_end olympus, ERRATUM(5321031)

check_erratum_chosen olympus, ERRATUM(5321031), ERRATA_OLYMPUS_5321031

workaround_reset_start olympus, ERRATUM(5332081), ERRATA_OLYMPUS_5332081
	sysreg_bit_set OLYMPUS_CPUACTLR6_EL1, OLYMPUS_CPUACTLR6_EL1_BIT_39
workaround_reset_end olympus, ERRATUM(5332081)

check_erratum_chosen olympus, ERRATUM(5332081), ERRATA_OLYMPUS_5332081

workaround_reset_start olympus, ERRATUM(5328947), ERRATA_OLYMPUS_5328947
	sysreg_bit_set OLYMPUS_NV_CPUACTLR2_EL1, BIT(59)
	sysreg_bit_set OLYMPUS_NV_CPUACTLR22_EL1, BIT(9)
workaround_reset_end olympus, ERRATUM(5328947)

check_erratum_chosen olympus, ERRATUM(5328947), ERRATA_OLYMPUS_5328947

workaround_reset_start olympus, ERRATUM(5369547), ERRATA_OLYMPUS_5369547
	sysreg_bit_set OLYMPUS_CPUECTLR_EL1, OLYMPUS_CPUECTLR_EL1_CC_RESET_VAL
workaround_reset_end olympus, ERRATUM(5369547)

check_erratum_chosen olympus, ERRATUM(5369547), ERRATA_OLYMPUS_5369547

workaround_reset_start olympus, ERRATUM(5401897), ERRATA_OLYMPUS_5401897
	sysreg_bit_clear OLYMPUS_NV_CPUACTLR12_EL1, OLYMPUS_NV_CPUACTLR12_EL1_BIT_27
workaround_reset_end olympus, ERRATUM(5401897)

check_erratum_chosen olympus, ERRATUM(5401897), ERRATA_OLYMPUS_5401897

workaround_reset_start olympus, ERRATUM(5455977), ERRATA_OLYMPUS_5455977
	sysreg_bit_clear OLYMPUS_NV_CPUACTLR10_EL1, OLYMPUS_NV_CPUACTLR10_EL1_BIT_0
workaround_reset_end olympus, ERRATUM(5455977)

check_erratum_chosen olympus, ERRATUM(5455977), ERRATA_OLYMPUS_5455977

workaround_reset_start olympus, ERRATUM(5494322), ERRATA_OLYMPUS_5494322
	sysreg_bit_clear OLYMPUS_NV_CPUACTLR27_EL1, OLYMPUS_NV_CPUACTLR27_EL1_BIT_0
workaround_reset_end olympus, ERRATUM(5494322)

check_erratum_chosen olympus, ERRATUM(5494322), ERRATA_OLYMPUS_5494322

cpu_reset_func_start olympus
	/* Disable speculative loads */
	msr	SSBS, xzr

	/* Enable ED in ERXCTLR_EL1 */
	sysreg_bit_set ERXCTLR_EL1, ERXCTLR_ED_BIT

	/* Clear CORE_PWRDN_EN bit from IMP_CPUPWRCTLR_EL1 */
	sysreg_bit_clear OLYMPUS_CPUPWRCTLR_EL1, \
		OLYMPUS_CPUPWRCTLR_EL1_CORE_PWRDN_BIT

	/* all SPR programming is complete unblock secondary PE */
	sysreg_bit_clear OLYMPUS_NV_CPUACTLR28_EL1, \
		OLYMPUS_NV_CPUACTLR28_EL1_BLOCK_SECONDARY_PE_BIT
cpu_reset_func_end olympus

	/* ---------------------------------------------
	 * HW will do the cache maintenance while powering down
	 * ---------------------------------------------
	 */
func olympus_core_pwr_dwn
	/* ---------------------------------------------
	 * Enable CPU power down bit in power control register
	 * ---------------------------------------------
	 */
	sysreg_bit_set OLYMPUS_CPUPWRCTLR_EL1, \
		OLYMPUS_CPUPWRCTLR_EL1_CORE_PWRDN_BIT

	isb
	ret
endfunc olympus_core_pwr_dwn

	/* ---------------------------------------------
	 * This function provides Olympus specific
	 * register information for crash reporting.
	 * It needs to return with x6 pointing to
	 * a list of register names in ascii and
	 * x8 - x15 having values of registers to be
	 * reported.
	 * ---------------------------------------------
	 */
.section .rodata.olympus_regs, "aS"
olympus_regs:  /* The ascii list of register names to be reported */
	.asciz	"cpuectlr_el1", ""

func olympus_cpu_reg_dump
	adr	x6, olympus_regs
	mrs	x8, OLYMPUS_CPUECTLR_EL1
	ret
endfunc olympus_cpu_reg_dump

declare_cpu_ops_wa olympus, OLYMPUS_MIDR, \
	olympus_reset_func, \
	CPU_NO_EXTRA1_FUNC, \
	CPU_NO_EXTRA2_FUNC, \
	CPU_NO_EXTRA3_FUNC, \
	olympus_core_pwr_dwn
