/*
 * Copyright (c) 2024-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef OLYMPUS_H
#define OLYMPUS_H

#define OLYMPUS_MIDR					U(0x4E0F0100)

/*******************************************************************************
 * Auxiliary Control EL1 register specific definitions
 ******************************************************************************/
 #define OLYMPUS_ACTLR_EL1				S3_0_C1_C0_1

 /*******************************************************************************
  * Auxiliary Control EL2 register specific definitions
  ******************************************************************************/
 #define OLYMPUS_ACTLR_EL2				S3_4_C1_C0_1

/*******************************************************************************
 * Auxiliary Control EL3 register specific definitions
 ******************************************************************************/
#define OLYMPUS_ACTLR_EL3				S3_6_C1_C0_1
#define OLYMPUS_ACTLR_EL3_BIT_2_SHIFT			U(2)
#define OLYMPUS_ACTLR_EL3_BIT_2_TO_3_WIDTH		U(2)

/*******************************************************************************
 * CPU Extended Control register specific definitions.
 ******************************************************************************/
#define OLYMPUS_CPUECTLR_EL1				S3_0_C15_C1_4
#define OLYMPUS_CPUECTLR_EL1_BIT_31			(ULL(1) << 31)
#define OLYMPUS_CPUECTLR_EL1_CC_RESET_VAL		(ULL(3) << 44)

/*******************************************************************************
 * CPU Extended Control register 2 specific definitions
 ******************************************************************************/
#define OLYMPUS_CPUECTLR2_EL1				S3_0_C15_C1_5
#define OLYMPUS_CPUECTLR2_EL1_BIT_16_15_MASK		GENMASK(16, 15)
#define OLYMPUS_CPUECTLR2_EL1_BIT_4_3_MASK		GENMASK(4, 3)

/*******************************************************************************
 * CPU Power Control register specific definitions
 ******************************************************************************/
#define OLYMPUS_CPUPWRCTLR_EL1				S3_0_C15_C2_7
#define OLYMPUS_CPUPWRCTLR_EL1_CORE_PWRDN_BIT		U(1)

/*******************************************************************************
 * CPU Auxiliary Control register 2 specific definitions
 ******************************************************************************/
#define OLYMPUS_CPUACTLR2_EL1				S3_0_C15_C1_1
#define OLYMPUS_CPUACTLR2_EL1_BIT_53			(ULL(1) << 53)

/*******************************************************************************
 * CPU Auxiliary Control register 3 specific definitions
 ******************************************************************************/
#define OLYMPUS_CPUACTLR3_EL1				S3_0_C15_C1_2
#define OLYMPUS_CPUACTLR3_EL1_BIT_30			(ULL(1) << 30)
#define OLYMPUS_CPUACTLR3_EL1_BIT_23			(ULL(1) << 23)

/*******************************************************************************
 * CPU Auxiliary Control register 6 specific definitions.
 ******************************************************************************/
#define OLYMPUS_CPUACTLR6_EL1				S3_0_C15_C8_1
#define OLYMPUS_CPUACTLR6_EL1_BIT_41			(ULL(1) << 41)
#define OLYMPUS_CPUACTLR6_EL1_BIT_39			(ULL(1) << 39)

/*******************************************************************************
 * FEAT_RNG - RND Base Address Register
 ******************************************************************************/
#define OLYMPUS_CPURNDBR_EL3				S3_6_C15_C3_0

/*******************************************************************************
 * FEAT_RNG - RND PE ID Register
 ******************************************************************************/
#define OLYMPUS_CPURNDPEID_EL3				S3_6_C15_C3_1

/*******************************************************************************
 * CPU Mutex Registers
 ******************************************************************************/
#define OLYMPUS_CPUPSELR_EL3				S3_6_C15_C8_0
#define OLYMPUS_CPUPOR_EL3				S3_6_C15_C8_2
#define OLYMPUS_CPUPMR_EL3				S3_6_C15_C8_3
#define OLYMPUS_CPUPOR2_EL3				S3_6_C15_C8_4
#define OLYMPUS_CPUPMR2_EL3				S3_6_C15_C8_5
#define OLYMPUS_CPUPCR_EL3				S3_6_C15_C8_1
#define OLYMPUS_CPUPFR_EL3				S3_6_C15_C8_6

/*******************************************************************************
 * NV specific CPU registers
 ******************************************************************************/
#define OLYMPUS_NV_CPUACTLR0_EL1				S3_1_C15_C0_0
#define OLYMPUS_NV_CPUACTLR0_EL1_BIT_5_SHIFT			U(5)
#define OLYMPUS_NV_CPUACTLR0_EL1_BIT_5_TO_6_WIDTH		U(2)

#define OLYMPUS_NV_CPUACTLR2_EL1				S3_1_C15_C0_2
#define OLYMPUS_NV_CPUACTLR3_EL1				S3_1_C15_C0_3
#define OLYMPUS_NV_CPUACTLR3_EL1_BIT_49				(ULL(1) << 49)

#define OLYMPUS_NV_CPUACTLR5_EL1				S3_1_C15_C0_5

#define OLYMPUS_NV_CPUACTLR6_EL1				S3_1_C15_C0_6
#define OLYMPUS_NV_CPUACTLR7_EL1				S3_1_C15_C0_7
#define OLYMPUS_NV_CPUACTLR7_BIT_18				(ULL(1) << 18)

#define OLYMPUS_NV_CPUACTLR10_EL1				S3_1_C15_C1_2
#define OLYMPUS_NV_CPUACTLR10_EL1_BIT_0				(ULL(1) << 0)

#define OLYMPUS_NV_CPUACTLR11_EL1			        S3_1_C15_C2_4
#define OLYMPUS_NV_CPUACTLR11_EL1_BIT_39			(ULL(1) << 39)
#define OLYMPUS_NV_CPUACTLR11_EL1_BIT_38			(ULL(1) << 38)
#define OLYMPUS_NV_CPUACTLR11_EL1_BIT_37			(ULL(1) << 37)
#define OLYMPUS_NV_CPUACTLR11_EL1_BIT_36			(ULL(1) << 36)
#define OLYMPUS_NV_CPUACTLR11_EL1_BIT_35			(ULL(1) << 35)
#define OLYMPUS_NV_CPUACTLR11_EL1_BIT_6_4_MASK			GENMASK(6, 4)
#define OLYMPUS_NV_CPUACTLR11_EL1_BIT_3_0_PROD_VALUE            U(0x3)
#define OLYMPUS_NV_CPUACTLR11_EL1_BIT_3_0_SHIFT			U(0)
#define OLYMPUS_NV_CPUACTLR11_EL1_BIT_3_0_WIDTH			U(4)

#define OLYMPUS_NV_CPUACTLR12_EL1				S3_1_C15_C2_5
#define OLYMPUS_NV_CPUACTLR12_EL1_BIT_27			(ULL(1) << 27)

#define OLYMPUS_NV_CPUACTLR14_EL1				S3_1_C15_C2_7
#define OLYMPUS_NV_CPUACTLR14_EL1_BIT_27			(ULL(1) << 27)

#define OLYMPUS_NV_CPUACTLR16_EL1				S3_1_C15_C3_1
#define OLYMPUS_NV_CPUACTLR16_EL1_BIT_30			(ULL(1) << 30)
#define OLYMPUS_NV_CPUACTLR16_EL1_BIT_29			(ULL(1) << 29)

#define OLYMPUS_NV_CPUACTLR17_EL1				S3_1_C15_C3_2
#define OLYMPUS_NV_CPUACTLR17_EL1_BIT_13			(ULL(1) << 13)

#define OLYMPUS_NV_CPUACTLR17_EL1				S3_1_C15_C3_2
#define OLYMPUS_NV_CPUACTLR17_EL1_BIT_46			(ULL(1) << 46)
#define OLYMPUS_NV_CPUACTLR17_EL1_BIT_37			(ULL(1) << 37)

#define OLYMPUS_NV_CPUACTLR18_EL1				S3_1_C15_C3_3
#define OLYMPUS_NV_CPUACTLR18_EL1_BIT_17_16_MASK		GENMASK(17, 16)

#define OLYMPUS_NV_CPUACTLR22_EL1				S3_1_C15_C6_3
#define OLYMPUS_NV_CPUACTLR22_BIT_45				(ULL(1) << 45)
#define OLYMPUS_NV_CPUACTLR22_BIT_46				(ULL(1) << 46)
#define OLYMPUS_NV_CPUACTLR22_BIT_47				(ULL(1) << 47)
#define OLYMPUS_NV_CPUACTLR22_BIT_58				(ULL(1) << 58)

#define OLYMPUS_NV_CPUACTLR27_EL1				S3_1_C15_C7_0
#define OLYMPUS_NV_CPUACTLR27_EL1_BIT_0				(ULL(1) << 0)

#define OLYMPUS_NV_CPUACTLR28_EL1				S3_1_C15_C7_1
#define OLYMPUS_NV_CPUACTLR28_EL1_BLOCK_SECONDARY_PE_BIT	U(1)

#define OLYMPUS_NV_CPUACTLR29_EL1				S3_1_C15_C7_4

/*******************************************************************************
 * CPU Power Performance Management Control Register definitions.
 ******************************************************************************/
#define OLYMPUS_CPUPDPTUNE_EL3					S3_6_C15_C2_4
#define OLYMPUS_CPUPDPTUNE2_EL3					S3_6_C15_C2_5
#define OLYMPUS_CPUMPMMTUNE_EL3					S3_6_C15_C2_6

#endif /* OLYMPUS_H */
