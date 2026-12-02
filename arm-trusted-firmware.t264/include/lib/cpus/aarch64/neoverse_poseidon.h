/*
 * Copyright (c) 2022, ARM Limited. All rights reserved.
 * Copyright (c) 2024-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef NEOVERSE_POSEIDON_H
#define NEOVERSE_POSEIDON_H


#define NEOVERSE_POSEIDON_MIDR                      		U(0x410FD830)

/* Neoverse Poseidon loop count for CVE-2022-23960 mitigation */
#define NEOVERSE_POSEIDON_BHB_LOOP_COUNT			U(132)

/*******************************************************************************
 * CPU Extended Control register specific definitions.
 ******************************************************************************/
#define NEOVERSE_POSEIDON_CPUECTLR_EL1				S3_0_C15_C1_4
#define NEOVERSE_POSEIDON_CPUECTLR_EL1_BIT_0			ULL(1)
#define NEOVERSE_POSEIDON_CPUECTLR_EL1_BIT_31			(ULL(1) << 31)
#define NEOVERSE_POSEIDON_CPUECTLR_EL1_BIT_46			(ULL(1) << 46)
#define NEOVERSE_POSEIDON_CPUECTLR_EL1_DCC_ENB_ALL		(ULL(0x3) << ULL(44))

/*******************************************************************************
 * CPU Power Control register specific definitions
 ******************************************************************************/
#define NEOVERSE_POSEIDON_CPUPWRCTLR_EL1			S3_0_C15_C2_7
#define NEOVERSE_POSEIDON_CPUPWRCTLR_EL1_CORE_PWRDN_BIT		U(1)

/*******************************************************************************
 * CPU Auxiliary Control register specific definitions.
 ******************************************************************************/
#define NEOVERSE_POSEIDON_CPUACTLR_EL1				S3_0_C15_C1_0
#define NEOVERSE_POSEIDON_CPUACTLR_EL1_BIT_52			(ULL(1) << 52)

/*******************************************************************************
 * CPU Auxiliary Control register 2 specific definitions.
 ******************************************************************************/
#define NEOVERSE_POSEIDON_CPUACTLR2_EL1				S3_0_C15_C1_1
#define NEOVERSE_POSEIDON_CPUACTLR2_EL1_BIT_22			(ULL(1) << 22)

/*******************************************************************************
 * CPU Auxiliary Control register 3 specific definitions.
 ******************************************************************************/
#define NEOVERSE_POSEIDON_CPUACTLR3_EL1				S3_0_C15_C1_2
#define NEOVERSE_POSEIDON_CPUACTLR3_EL1_BIT_13			(ULL(1) << 13)
#define NEOVERSE_POSEIDON_CPUACTLR3_EL1_BIT_14			(ULL(1) << 14)
#define NEOVERSE_POSEIDON_CPUACTLR3_EL1_BIT_58			(ULL(1) << 58)

/*******************************************************************************
 * CPU Auxiliary Control register 4 specific definitions.
 ******************************************************************************/
#define NEOVERSE_POSEIDON_CPUACTLR4_EL1				S3_0_C15_C1_3
#define NEOVERSE_POSEIDON_CPUACTLR4_EL1_BIT_10			(ULL(1) << 10)
#define NEOVERSE_POSEIDON_CPUACTLR4_EL1_BIT_11			(ULL(1) << 11)

/*******************************************************************************
 * CPU Auxiliary Control register 6 specific definitions.
 ******************************************************************************/
#define NEOVERSE_POSEIDON_CPUACTLR6_EL1				S3_0_C15_C8_1
#define NEOVERSE_POSEIDON_CPUACTLR6_EL1_BIT_41			(ULL(1) << 41)

/*******************************************************************************
 * CPU  register 3 specific definitions.
 ******************************************************************************/
#define NEOVERSE_POSEIDON_CPUPSELR_EL3				S3_6_c15_c8_0
#define NEOVERSE_POSEIDON_CPUPSELR_EL3_PATCH			U(0x2)
#define NEOVERSE_POSEIDON_CPUPOR_EL3				S3_6_c15_c8_2
#define NEOVERSE_POSEIDON_CPUPOR_EL3_PATCH			U(0xD503225F)
#define NEOVERSE_POSEIDON_CPUPMR_EL3				S3_6_c15_c8_3
#define NEOVERSE_POSEIDON_CPUPMR_EL3_PATCH			U(0xFFFFFFFF)
#define NEOVERSE_POSEIDON_CPUPCR_EL3				S3_6_c15_c8_1
#define NEOVERSE_POSEIDON_CPUPCR_EL3_PATCH			U(0x00000000404003FD)


#endif /* NEOVERSE_POSEIDON_H */
