/*
 * Copyright (c) 2024, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef GIC700_FAINLIGHT_FMU_H
#define GIC700_FAINLIGHT_FMU_H

/*******************************************************************************
 * GIC700-FAINLIGHT FMU register offsets and constants
 ******************************************************************************/
#define GICFMU_ERRFR_LO			U(0x000)
#define GICFMU_ERRFR_HI			U(0x004)
#define GICFMU_ERRCTLR_LO		U(0x008)
#define GICFMU_ERRCTLR_HI		U(0x00C)
#define GICFMU_ERRSTATUS_LO		U(0x010)
#define GICFMU_ERRSTATUS_HI		U(0x014)
#define GICFMU_ERRGSR_LO		U(0xE00)
#define GICFMU_ERRGSR_HI		U(0xE04)
#define GICFMU_SMEN			U(0xF00)
#define GICFMU_SMINJERR			U(0xF04)
#define GICFMU_SMWR			U(0xF0C)
#define GICFMU_SMWDATA			U(0xF10)
#define GICFMU_SMRD			U(0xF14)
#define GICFMU_SMRDATA			U(0xF18)
#define GICFMU_STATUS			U(0xF1C)
#define GICFMU_KEY			U(0xF20)
#define GICFMU_ERRUPDATE		U(0xF28)
#define GICFMU_ERRIDR			U(0xFC8)

/* ERRCTLR bits */
#define FMU_ERRCTLR_ED_BIT		BIT(0)
#define FMU_ERRCTLR_CE_EN_BIT		BIT(1)
#define FMU_ERRCTLR_UI_BIT		BIT(2)
#define FMU_ERRCTLR_CI_BIT		BIT(13)

/* Safety mechanism common fields */
#define FMU_SM_BLK_TYPE_SHIFT		U(28)
#define FMU_SM_BLK_TYPE_MASK		U(0x7)
#define FMU_SM_BLK_ID_SHIFT		U(16)
#define FMU_SM_BLK_ID_MASK		U(0xFFF)
#define FMU_SM_SMID_SHIFT		U(8)
#define FMU_SM_SMID_MASK		U(0xFF)

/* SMEN constants */
#define FMU_SMEN_BLK_ID_SHIFT		U(16)
#define FMU_SMEN_BLK_TYPE_SHIFT		U(28)
#define FMU_SMEN_SMID_SHIFT		U(8)
#define FMU_SMEN_EN_BIT			BIT(0)
#define FMU_SMEN_BOTH_SIGNALS		U(255)

/* Error record IDs */
#define FMU_BLK_GICD_CRITICAL		U(0)
#define FMU_BLK_GICD_NON_CRITICAL	U(1)
#define FMU_BLK_WAKEREQ_CRITICAL	U(2)
#define FMU_BLK_WAKEREQ_NON_CRITICAL	U(3)
#define FMU_BLK_SPICOL_CRITICAL		U(4)
#define FMU_BLK_SPICOL_NON_CRITICAL	U(5)
#define FMU_BLK_GCI_CRITICAL		U(6)
#define FMU_BLK_GCI_NON_CRITICAL	U(7)
#define FMU_BLK_ITS_CRITICAL		U(8)
#define FMU_BLK_ITS_NON_CRITICAL	U(9)
#define FMU_BLK_FMU_CRITICAL		U(10)
#define FMU_BLK_FMU_NON_CRITICAL	U(11)
#define FMU_BLK_PRESENT_MASK		U(0xFFF)

#define FMU_BLK_TYPE_GICD		U(0)
#define FMU_BLK_TYPE_WAKEREQ		U(1)
#define FMU_BLK_TYPE_SPICOL		U(2)
#define FMU_BLK_TYPE_GCI		U(3)
#define FMU_BLK_TYPE_ITS		U(4)
#define FMU_BLK_TYPE_FMU		U(5)

/* Safety Mechanism IDs */
#define FMU_SMID_INT_PROT		U(9)
#define FMU_SMID_CPUIF_PROT_MIN		U(22)
#define FMU_SMID_CPUIF_PROT_MAX		U(37)

/* Interface to CPU AXI5-Stream parity error */
#define FMU_SMID_AXI_STREAM_CRC_ERR	U(5)

/* Safety Mechamism limit */
#define FMU_SMID_GCI_MAX		U(25)
#define FMU_SMID_FMU_MAX		U(14)
#define FMU_SMID_ITS_MAX		U(24)
#define FMU_SMID_GICD_MAX		U(76)
#define FMU_SMID_SPICOL_MAX		U(12)
#define FMU_SMID_WAKEREQ_MAX		U(10)

/* MBIST Safety Mechanism ID */
#define GICD_MBIST_REQ_ERROR		U(23)
#define GICD_FMU_CLKGATE_ERROR		U(33)
#define PPI_MBIST_REQ_ERROR		U(10)
#define PPI_FMU_CLKGATE_ERROR		U(12)
#define ITS_MBIST_REQ_ERROR		U(13)
#define ITS_FMU_CLKGATE_ERROR		U(14)

/* ERRSTATUS bits */
#define FMU_ERRSTATUS_BLKID_SHIFT	U(32)
#define FMU_ERRSTATUS_BLKID_MASK	U(0xFF)
#define FMU_ERRSTATUS_V_BIT		BIT(30)
#define FMU_ERRSTATUS_UE_BIT		BIT(29)
#define FMU_ERRSTATUS_OV_BIT		BIT(27)
#define FMU_ERRSTATUS_CE_BITS		(BIT(25) | BIT(24))
#define FMU_ERRSTATUS_CLEAR		(FMU_ERRSTATUS_V_BIT | FMU_ERRSTATUS_UE_BIT | \
					 FMU_ERRSTATUS_OV_BIT | FMU_ERRSTATUS_CE_BITS)
#define FMU_ERRSTATUS_IERR_MASK		U(0xFF)
#define FMU_ERRSTATUS_IERR_SHIFT	U(8)
#define FMU_ERRSTATUS_SERR_MASK		U(0xFF)

/* PINGCTLR constants */
#define FMU_PINGCTLR_INTDIFF_SHIFT	U(16)
#define FMU_PINGCTLR_TIMEOUTVAL_SHIFT	U(4)
#define FMU_PINGCTLR_EN_BIT		BIT(0)

/* STATUS bits */
#define FMU_STATUS_BUSY			BIT_32(0)
#define FMU_STATUS_TIMEOUT		BIT_32(1)
#define FMU_STATUS_BLKID_PWROFF		BIT_32(2)
#define FMU_STATUS_BLKID_ERR		BIT_32(3)
#define FMU_STATUS_PROTID_ERR		BIT_32(4)
#define FMU_STATUS_UNEXP_RESP		BIT_32(5)
#define FMU_STATUS_ERROR_MASK		(FMU_STATUS_TIMEOUT | \
					 FMU_STATUS_BLKID_PWROFF | \
					 FMU_STATUS_BLKID_ERR | \
					 FMU_STATUS_PROTID_ERR | \
					 FMU_STATUS_UNEXP_RESP)

/* ID of the page to read from */
#define FMU_PAGE_ID_NO_PROTECTION	U(0)
#define FMU_PAGE_ID_AXI5_PROTECTION	U(1)
#define FMU_PAGE_ID_INT_PROTECTION	U(2)

/* Fields of SMRDATA/SMWDATA page 1 of interrupt protection */
#define FMU_INT_PROT_ENABLEMENT_PAGE			U(1)
#define FMU_INT_PROT_PG1_ENABLE_BIT			BIT_32(15)
#define FMU_INT_PROT_PG1_ENABLE_TRANSIENT_BIT		BIT_32(14)
#define FMU_INT_PROT_PG1_INTID_MASK			U(0xFFF)

/* Error for AXI5-Stream protection and CPUIF protection */
#define CLR_CRC_CHECKSUM_ERROR		U(1)
#define CLR_CRC_TIMEOUT_ERROR		U(2)

/* fields for FMU_SMRD */
#define FMU_SMID_SHIFT			U(8)
#define FMU_BLKID_SHIFT			U(16)
#define FMU_BLKTYPE_SHIFT		U(28)

/* fields for FMU_ERRUPDATE */
#define FMU_ERRUPDATE_CLR_NC_OFX	BIT(1)
#define FMU_ERRUPDATE_CLR_C_OFX		BIT(2)
#define FMU_ERRUPDATE_BLK_ID_SHIFT	U(16)
#define FMU_ERRUPDATE_REC_PAIR_SHIFT	U(28)

#define FMU_NUM_OF_SPI_COLLATORS	U(4)

#ifndef __ASSEMBLER__

#include <stdint.h>

#include <arch_helpers.h>

#include <drivers/arm/gicx00_fmu.h>

/*******************************************************************************
 * GIC700 FMU EL3 driver API
 ******************************************************************************/
uint32_t gic700_fmu_read_smrdata(uintptr_t base);
void gic700_fmu_write_smrd(uintptr_t base, uint32_t val);

void gic700_fainlight_fmu_clear_spi_collator_errors(uintptr_t base);
void gic700_fainlight_fmu_init(uint64_t base, uint64_t blk_present_mask,
			       uint64_t blkid_mask, bool errctlr_ce_en,
			       bool errctlr_ue_en);
void gic700_fmu_enable_ping(uint64_t base, uint64_t blk_present_mask,
		unsigned int timeout_val, unsigned int interval_diff);
void gic700_fmu_print_sm_info(uint64_t base, unsigned int blk, unsigned int smid);
int gic700_fmu_probe(uint64_t base, int *probe_data);
uint64_t gic700_fmu_ras_handler(uint64_t base, int probe_data);
void gic700_fmu_disable_ppi_protection(uintptr_t base, uint32_t gci_block,
				       uint32_t intid);

#endif /* __ASSEMBLER__ */

#endif /* GIC700_FAINLIGHT_FMU_H */
