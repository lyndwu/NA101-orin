/*
 * SPDX-FileCopyrightText: Copyright (c) 2019-2024 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef SOC_COMMON__HSP_TEGRA_TOP_HW_H
#define SOC_COMMON__HSP_TEGRA_TOP_HW_H
#define FSP__SOC_COMMON__HSP_TEGRA_TOP_HW_H             1

/* FIXME: There should be a header to define this: */
/* define doorbell master ID as per tegra manuals file
 * cbb_master_id_defines.html
 */
#define TEGRA_HSP_DB_MASTER_TZ                  0x0
#define TEGRA_HSP_DB_MASTER_CCPLEX              0x1
#define TEGRA_HSP_DB_MASTER_CCPMU               0x2
#define TEGRA_HSP_DB_MASTER_BPMP_FW             0x3
#define TEGRA_HSP_DB_MASTER_SPE                 0x4
#define TEGRA_HSP_DB_MASTER_AON                 0x4
#define TEGRA_HSP_DB_MASTER_SCE                 0x5
#define TEGRA_HSP_DB_MASTER_GPCDMA_P            0x6
#define TEGRA_HSP_DB_MASTER_TSECA_NONSECURE     0x7
#define TEGRA_HSP_DB_MASTER_TSECA_LIGHTSECURE   0x8
#define TEGRA_HSP_DB_MASTER_TSECA_HEAVYSECURE   0x9
#define TEGRA_HSP_DB_MASTER_CORESIGHT           0xA
#define TEGRA_HSP_DB_MASTER_APE                 0xB
#define TEGRA_HSP_DB_MASTER_PEATRANS            0xC
#define TEGRA_HSP_DB_MASTER_JTAGM_DFT           0xD
#define TEGRA_HSP_DB_MASTER_RCE                 0xE
#define TEGRA_HSP_DB_MASTER_DCE                 0xF
#define TEGRA_HSP_DB_MASTER_PSC_FW_USER         0x10
#define TEGRA_HSP_DB_MASTER_PSC_FW_SUPERVISOR   0x11
#define TEGRA_HSP_DB_MASTER_PSC_FW_MACHINE      0x12
#define TEGRA_HSP_DB_MASTER_PSC_BOOT            0x13
#define TEGRA_HSP_DB_MASTER_BPMP_BOOT           0x14
#define TEGRA_HSP_DB_MASTER_NVDEC_NONSECURE     0x15
#define TEGRA_HSP_DB_MASTER_NVDEC_LIGHTSECURE   0x16
#define TEGRA_HSP_DB_MASTER_NVDEC_HEAVYSECURE   0x17
#define TEGRA_HSP_DB_MASTER_FSI_SAFETY_0        0x18
#define TEGRA_HSP_DB_MASTER_FSI_SAFETY_1        0x19
#define TEGRA_HSP_DB_MASTER_FSI_SAFETY_2        0x1A
#define TEGRA_HSP_DB_MASTER_FSI_SAFETY_3        0x1B
#define TEGRA_HSP_DB_MASTER_FSI_CHSM            0x1C
#define TEGRA_HSP_DB_MASTER_CBB_INTERNAL        0x1D
#define TEGRA_HSP_DB_MASTER_RSVD                0x3F
#define TEGRA_HSP_DB_MASTER_MAXNUM              0x3F
#define TEGRA_HSP_DB_MASTER_DMA                 TEGRA_HSP_DB_MASTER_GPCDMA_P

/* FIXME: There should be a header to define this: */
/* define doorbell number and usage*/
#define TEGRA_HSP_DB_DPMU       0
#define TEGRA_HSP_DB_CCPLEX     1
#define TEGRA_HSP_DB_CCPLEX_TZ  2
#define TEGRA_HSP_DB_BPMP       3
#define TEGRA_HSP_DB_AON        4
#define TEGRA_HSP_DB_SCE        5
#define TEGRA_HSP_DB_APE        6
#define TEGRA_HSP_DB_RCE        7
#define TEGRA_HSP_DB_DCE        8
#define TEGRA_HSP_DB_PSC        9
#define TEGRA_HSP_DB_MAXNUM     10
#define TEGRA_HSP_DB_SPE        TEGRA_HSP_DB_AON

#endif /* SOC_COMMON__HSP_TEGRA_TOP_HW_H */
