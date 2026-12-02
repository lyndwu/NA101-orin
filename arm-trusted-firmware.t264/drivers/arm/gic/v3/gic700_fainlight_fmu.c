/*
 * Copyright (c) 2024-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/*
 * Driver for GIC-700 Fainlight Fault Management Unit
 */

#include <assert.h>
#include <inttypes.h>

#include <lib/mmio.h>
#include <arch_helpers.h>
#include <common/debug.h>
#include <drivers/arm/gic700_fainlight_fmu.h>
#include <drivers/arm/gicv3.h>

/* GIC-700 Fainlight FMU specific register offsets */

/* GIC-700 Fainlight FMU specific macros */
#define FMU_ERRIDR_NUM			U(12)
#define FMU_ERRIDR_NUM_MASK		U(0xFFFF)

/* Safety mechanisms for GICD block */
static char *gicd_sm_info[] = {
	"Reserved",
	"GICD clock error",
	"GICD reset error",
	"GICD lockstep error",
	"GICD ACE5-Lite manager parity error",
	"GICD ACE5-Lite subordinate parity error",
	"GICD ACE5-Lite subordinate cross-chip parity error",
	"Wake request AXI5-Stream parity error",
	"SPI Collator AXI5-Stream parity error",
	"PPI AXI5-Stream parity error",
	"Cross-chip AXI5-Stream parity error",
	"ITS AXI5-Stream parity error",
	"Wake request AXI5-Stream CRC error",
	"SPI Collator AXI5-Stream CRC error",
	"PPI AXI5-Stream CRC error",
	"Cross-chip AXI5-Stream CRC error",
	"ITS AXI5-Stream CRC error",
	"GICD power P-Channel error",
	"GICD clock Q-Channel error",
	"ITS Q-Channel error",
	"Reserved",
	"Sample request input error",
	"DTF interface error",
	"MBIST interface error",
	"SPI0 RAM single error correction in data bit",
	"SPI0 RAM single error detection in address bit",
	"SPI0 RAM double error detection",
	"SPI1 RAM single error correction in data bit",
	"SPI1 RAM single error fetection in address bit",
	"SPI1 RAM double error detection",
	"LPI0 RAM single error correction in data bit",
	"LPI0 RAM single error detection in address bit",
	"LPI0 RAM double error detection",
	"LPI1 RAM single error correction in data bit",
	"LPI1 RAM single error detection in data bit",
	"LPI1 RAM single double error detection in data bit",
	"LPI2 RAM single error correction in data bit",
	"LPI2 RAM single error detection in address bit",
	"LPI2 RAM double error detection",
	"LPI3 RAM single error correction in data bit",
	"LPI3 RAM single error detection in address bit",
	"LPI3 RAM double error detection",
	"TGT_LPI RAM single error correction in data bit",
	"TGT_LPI RAM single error detection in address bit",
	"TGT_LPI RAM double error detection",
	"TGT_SPI RAM single error correction in data bit",
	"TGT_SPI RAM single error detection in address bit",
	"TGT_SPI RAM double error detection",
	"SGI RAM single error correction in data bit",
	"SGI RAM single error detection in address bit",
	"SGI RAM double error detection",
	"VTGT_VRES RAM single error correction in data bit",
	"VTGT_VRES RAM single error detection in address bit",
	"VTGT_VRES RAM double error detection",
	"VTGT_VSTR RAM single error correction in data bit",
	"VTGT_VSTR RAM single error detection in address bit",
	"VTGT_VSTR RAM double error detection",
	"VTGT_SRCH RAM single error correction in data bit",
	"VTGT_SRCH RAM single error detection in address bit",
	"VTGT_SRCH RAM double error detection",
	"PTS RAM single error correction in data bit",
	"PTS RAM single error detection in address bit",
	"PTS RAM double error detection",
	"VICM RAM single error correction in data bit",
	"VICM RAM single error detection in address bit",
	"VICM RAM double error detection",
	"VSPA RAM single error correction in data bit",
	"VSPA RAM single error detection in address bit",
	"VSPA RAM double error detection",
	"Cross-Chip RAM single error correction in data bit",
	"Cross-Chip RAM single error detection in address bit",
	"Cross-Chip RAM double error detection",
	"Reserved",
	"External error 0",
	"External error 1",
	"LPD error",
	"LPD error GIC internal interconnect",
};

/* Safety mechanisms for PPI block */
static char *gci_sm_info[] = {
	"Reserved",
	"Clock error",
	"Reset error",
	"Lock-step error",
	"Interface to GICD AXI5-Stream parity error",
	"Interface to CPU AXI5-Stream parity error",
	"Interface to GICD AXI5-Stream CRC error",
	"Interface to CPU AXI5-Stream CRC error",
	"GCI clock Q channel error",
	"Interrupt error",
	"Duplicatino error on asynchronous input",
	"DFT error",
	"MBIST error",
	"GCI RAM single error correction in data bit",
	"GCI RAM single error detection in address bit",
	"GCI RAM double error detection",
	"GIC Stream protocol validator AXI5-Stream error",
	"GIC Stream protocol validator protocol error",
	"Auxiliary external error 0",
	"Auxiliary external error 1",
	"LPD error",
	"LPD error GIC internal interconnect",
	"CPU interface protection block 0",
	/* TODO: detect the number of CPU interface protection blocks */
};

/* Safety mechanisms for ITS block */
static char *its_sm_info[] = {
	"Reserved",
	"ITS Clock error",
	"ITS Reset error",
	"ITS Lock-step error",
	"ITS ACE5-Lite manager parity error",
	"ITS ACE5-Lite subordinate TranslateR parity error",
	"ITS to GICD AXI5-Stream parity error",
	"ITS Direct port AXI5 Stream parity error",
	"ITS to GICD AXI5-Stream CRC error",
	"ITS Clock Q channel error",
	"ITS DFT interface error",
	"ITS MBIST interface error",
	"ITS DID RAM single error correction in data bit",
	"ITS DID RAM single error detection in address bit",
	"ITS DID RAM double error detection",
	"ITS VID RAM single error correction in data bit",
	"ITS VID RAM single error detection in address bit",
	"ITS VID RAM double error detection",
	"ITS COL RAM single error correction in data bit",
	"ITS COL RAM single error detection in address bit",
	"ITS COL RAM double error detection",
	"ITS Auxiliary external error 0",
	"ITS Auxiliary external error 1",
	"ITS LPD error",
	"ITS LPD error GIC internal interconnect",
};

/* Safety mechanisms for SPI Collator block */
static char *spicol_sm_info[] = {
	"Reserved",
	"SPI Collator Clock error",
	"SPI Collator Reset error",
	"SPI Collator Lock-step error",
	"SPI Collator interface to GICD AXI5-Stream parity error",
	"SPI Collator interface to GICD AXI5-Stream CRC error",
	"SPI Collator Clock Q-Channel error",
	"SPI Collator Power Q-Channel error",
	"SPI Collator interrupt error",
	"SPI Collator external error 0",
	"SPI Collator external error 1",
	"SPI Collator LPD error",
	"SPI Collator LPD error GIC internal interconnect",
};

/* Safety mechanisms for Wake Request block */
static char *wkrqst_sm_info[] = {
	"Reserved",
	"WakeRequest Clock error",
	"WakeRequest Reset error",
	"WakeRequest Lock-step error",
	"WakeRequest interface to GICD AXI5-Stream parity error",
	"WakeRequest interface to GICD AXI5-Stream CRC error",
	"WakeRequest Q-Channel error",
	"WakeRequest external error 0",
	"WakeRequest external error 1",
	"WakeRequest LPD error",
	"WakeRequest LPD error GIC internal interconnect",
};

static char *fmu_sm_info[] = {
	"Reserved",
	"FMU Clock error",
	"FMU Reset error",
	"FMU Lock-step error",
	"FMU Q-Channel error",
	"FMU AMBA parity error",
	"FMU DFT protection error",
	"FMU consistency error on the FMU side of GIC-FMU bridge",
	"FMU APB register write was prevented by FMU_KEY register",
	"FMU Non-Secure read or write access to a secure FMU register",
	"FMU APB write to an FMU register due to invalid or read-only address",
	"FMU APB field invalid",
	"FMU APB size invalid",
	"FMU APB access discarded due to FMU busy error",
	"FMU Consistency error on GIC side of the GIC FMU bridge",
};

/*
 * Create a 32 bit value for the safety mechanism-related registers
 * e.g. FMU_SMEN, FMU_SMWR... to select the safety mechanism to program
 *
 * blktype: Error record type. E.g. GICD, SPI_COLLATOR, GCI, FMU
 * blkid: Block ID of the record type.
 *        E.g. GCI has multiple blocks each of which manages PPIs for
 *        certain cores
 * smid: Safety mechanism ID
 */
static uint32_t gic700_fmu_safety_mechanism_selector_val(uint32_t blktype,
                                                         uint32_t blkid,
							 uint32_t smid)
{
	return ((blktype & FMU_SM_BLK_TYPE_MASK) << FMU_SM_BLK_TYPE_SHIFT) |
	       ((blkid & FMU_SM_BLK_ID_MASK) << FMU_SM_BLK_ID_SHIFT) |
	       ((smid & FMU_SM_SMID_MASK) << FMU_SM_SMID_SHIFT);
}

/*
 * Accessor to write to Safety Mechanism Page Read register
 *
 * Writing to this register will trigger a FMU_PAGE_ACCESS
 * message to the fault collator that the BLKTYPE and BLKID
 * fields select.
 */
void gic700_fmu_write_smrd(uintptr_t base, uint32_t val)
{
	/* Wait until FMU is ready before writing */
	GIC_FMU_WRITE_ON_IDLE_32(base, GICFMU_SMRD, val);
}

/*
 * Accessor to write to Safety Mechanism Page Write register
 *
 * When the FMU receives a write access to this register then
 * it sends an FMU_PAGE_ACCESS message to the fault collators
 * that reside in the other GIC components.
 */
static void gic700_fmu_write_smwr(uintptr_t base, uint32_t val)
{
	assert(!check_uptr_overflow(base, GICFMU_SMWR));

	/* Wait until FMU is ready before writing */
	GIC_FMU_WRITE_ON_IDLE_32(base, GICFMU_SMWR, val);
}

/*
 * Accessor to read to Safety Mechanism Read Data register
 *
 * This register contains the data that is read during a
 * page read access. The format of the register depends
 * on which page is being read.
 */
uint32_t gic700_fmu_read_smrdata(uintptr_t base)
{
	assert(!check_uptr_overflow(base, GICFMU_SMRDATA));

	/* Wait until FMU is ready before writing */
	return mmio_read_32(base + GICFMU_SMRDATA);
}

/*
 * Accessor to write to Safety Mechanism Write Data register
 *
 * This register contains the data that is written during a
 * page write access. Writes to this register does not set
 * FMU_STATUS.BUSY = 1 or the sending of AXI5-Stream messages.
 * The format of the register depends on which page is being
 * written.
 */
static void gic700_fmu_write_smwdata(uintptr_t base, uint32_t val)
{
	assert(!check_uptr_overflow(base, GICFMU_SMWDATA));

	/* Wait until FMU is ready before writing */
	GIC_FMU_WRITE_ON_IDLE_32(base, GICFMU_SMWDATA, val);
}

/*
 * Accessor to write to Error update register
 *
 * This register updates an error record pair FMU_ERR<n>STATUS
 * and FMU_ERR<n+1>STATUS, with all the reported error states.
 * If software clears the FMU_ERR<n>STATUS.OFX bit, then it
 * can use FMU_ERRUPDATE to discover the source of the error
 * that caused the OFX to resend its error.
 */
static void gic700_fmu_write_errupdate(uintptr_t base, uint32_t val)
{
	assert(!check_uptr_overflow(base, GICFMU_ERRUPDATE));

	/* Wait until FMU is ready before writing */
	GIC_FMU_WRITE_ON_IDLE_32(base, GICFMU_ERRUPDATE, val);
}

/* Helper function to find detailed information for a specific IERR */
static char __unused *ras_ierr_to_str(unsigned int blkid, unsigned int ierr)
{
	char *str = NULL;

	/* Find the correct record */
	switch (blkid) {
	case FMU_BLK_GICD_CRITICAL:
	case FMU_BLK_GICD_NON_CRITICAL:
		assert(ierr < ARRAY_SIZE(gicd_sm_info));
		str = gicd_sm_info[ierr];
		break;

	case FMU_BLK_SPICOL_CRITICAL:
	case FMU_BLK_SPICOL_NON_CRITICAL:
		assert(ierr < ARRAY_SIZE(spicol_sm_info));
		str = spicol_sm_info[ierr];
		break;

	case FMU_BLK_WAKEREQ_CRITICAL:
	case FMU_BLK_WAKEREQ_NON_CRITICAL:
		assert(ierr < ARRAY_SIZE(wkrqst_sm_info));
		str = wkrqst_sm_info[ierr];
		break;

	case FMU_BLK_GCI_CRITICAL:
	case FMU_BLK_GCI_NON_CRITICAL:
		assert(ierr < ARRAY_SIZE(gci_sm_info));
		str = gci_sm_info[ierr];
		break;

	case FMU_BLK_ITS_CRITICAL:
	case FMU_BLK_ITS_NON_CRITICAL:
		assert(ierr < ARRAY_SIZE(its_sm_info));
		str = its_sm_info[ierr];
		break;

	case FMU_BLK_FMU_CRITICAL:
	case FMU_BLK_FMU_NON_CRITICAL:
		assert(ierr < ARRAY_SIZE(fmu_sm_info));
		str = fmu_sm_info[ierr];
		break;

	default:
		assert(false);
		break;
	}

	return str;
}

/*
 * Probe for error in memory-mapped registers containing error records.
 * Upon detecting an error, set probe data to the index of the record
 * in error, and return 1; otherwise, return 0.
 */
int gic700_fmu_probe(uint64_t base, int *probe_data)
{
	uint64_t gsr;

	assert(base != 0UL);

	/*
	 * Read ERR_GSR to find the error record 'M'
	 */
	gsr = gic_fmu_read_errgsr(base);
	if (gsr == U(0)) {
		return 0;
	}

	/* Return the index of the record in error */
	if (probe_data != NULL) {
		*probe_data = (int)__builtin_ctzll(gsr);
	}

	return 1;
}

/*
 * The handler function to read RAS records and find the safety
 * mechanism with the error.
 */
uint64_t gic700_fmu_ras_handler(uint64_t base, int probe_data)
{
	uint64_t errstatus;
	unsigned int err_record_type = (unsigned int)probe_data, ierr, serr;
	unsigned int blkid;

	assert(base != 0UL);

	/*
	 * FMU_ERRGSR indicates the ID of the GIC
	 * block that faulted.
	 */
	assert(err_record_type <= FMU_BLK_FMU_NON_CRITICAL);

	/*
	 * Find more information by reading FMU_ERR<M>STATUS
	 * register
	 */
	errstatus = gic_fmu_read_errstatus(base, err_record_type);

	/*
	 * If FMU_ERR<M>STATUS.V is set to 0, no RAS records
	 * need to be scanned.
	 */
	if ((errstatus & FMU_ERRSTATUS_V_BIT) == U(0)) {
		return 0UL;
	}

	/*
	 * FMU_ERR<M>STATUS.IERR indicates which Safety Mechanism
	 * reported the error.
	 */
	ierr = (errstatus >> FMU_ERRSTATUS_IERR_SHIFT) &
			FMU_ERRSTATUS_IERR_MASK;

	blkid = (errstatus >> FMU_ERRSTATUS_BLKID_SHIFT) &
			FMU_ERRSTATUS_BLKID_MASK;

	/*
	 * FMU_ERR<M>STATUS.SERR indicates architecturally
	 * defined primary error code.
	 */
	serr = errstatus & FMU_ERRSTATUS_SERR_MASK;

	/*
	 * Trigger a page read access for the specified block type
	 * and block id
	 */
	gic700_fmu_write_smrd(base, FMU_PAGE_ID_INT_PROTECTION |
		((err_record_type >> 1) < FMU_SMEN_BLK_TYPE_SHIFT) |
		(ierr << FMU_SMID_SHIFT) | (blkid < FMU_BLKID_SHIFT));

	ERROR("**************************************\n");
	ERROR("RAS %s Error detected by GIC700 Fainlight FMU\n",
		((errstatus & FMU_ERRSTATUS_UE_BIT) != 0U) ?
			"Uncorrectable" : "Corrected");
	ERROR("\tStatus = 0x%lx \n", errstatus);
	ERROR("\tError Record Type = 0x%x\n", err_record_type);
	ERROR("\tSafety Mechanism ID = 0x%x (%s)\n", ierr,
		ras_ierr_to_str(err_record_type, ierr));
	ERROR("\tArchitecturally defined primary error code = 0x%x\n",
		serr);
	ERROR("\tSWRDATA=0x%x\n", gic700_fmu_read_smrdata(base));
	ERROR("**************************************\n");

	/* Clear FMU_ERR<M>STATUS */
	gic_fmu_write_errstatus(base, probe_data, errstatus);

	return errstatus;
}

char *blk_name[] = {
	"GICD",
	"Wake Request",
	"SPI Collator",
	"GCI",
	"ITS",
	"FMU",
};

/*
 * Helper function to configure all safety mechanisms for a given block
 * blkid_mask contains the blocks to configure
 * "enable": true to enable, false to disable
 */
static void gic700_fmu_config_all_sm_blkid(uintptr_t base,
					   unsigned int blk_type,
					   uint64_t blkid_mask,
					   bool enable)
{
	uint32_t smen, max_smid = U(0);
	uint64_t blk_id;

	/* Sanity check block ID */
	assert((blk_type >= FMU_BLK_TYPE_GICD) && (blk_type <= FMU_BLK_TYPE_FMU));

	assert(blkid_mask != 0U);

	/* Find the max safety mechanism ID for the block */
	switch (blk_type) {
	case FMU_BLK_TYPE_GICD:
		max_smid = FMU_SMID_GICD_MAX;
		blk_id = 0UL;
		break;

	case FMU_BLK_TYPE_WAKEREQ:
		max_smid = FMU_SMID_WAKEREQ_MAX;
		blk_id = 0UL;
		break;

	case FMU_BLK_TYPE_SPICOL:
		max_smid = FMU_SMID_SPICOL_MAX;
		blk_id = gic_fmu_read_errfr(base, FMU_BLK_SPICOL_CRITICAL);
		blk_id >>= 32U;
		blk_id &= FMU_BLK_PRESENT_MASK;
		break;

	case FMU_BLK_TYPE_GCI:
		max_smid = FMU_SMID_GCI_MAX;
		blk_id = gic_fmu_read_errfr(base, FMU_BLK_GCI_CRITICAL);
		blk_id >>= 32U;
		blk_id &= FMU_BLK_PRESENT_MASK;
		break;

	case FMU_BLK_TYPE_ITS:
		max_smid = FMU_SMID_ITS_MAX;
		blk_id = gic_fmu_read_errfr(base, FMU_BLK_ITS_CRITICAL);
		blk_id >>= 32U;
		blk_id &= FMU_BLK_PRESENT_MASK;
		break;

	case FMU_BLK_TYPE_FMU:
		max_smid = FMU_SMID_FMU_MAX;
		blk_id = 0UL;
		break;

	default:
		assert(false);
		break;
	}

	/* enable or disable all Safety Mechanisms for a given block id */
	for (unsigned int j = 0U; j < blk_id + 1U; j++) {
		/* Skip configuring the block if it is not in the mask */
		if ((blkid_mask & BIT(j)) == 0U) {
			continue;
		}

		smen = (blk_type << FMU_SMEN_BLK_TYPE_SHIFT);
		smen |= enable ? 1U : 0U;
		smen |= (j << FMU_SMEN_BLK_ID_SHIFT);
		for (unsigned int i = 1U; i <= max_smid; i++) {
			gic_fmu_write_smen(base,
					smen | (i << FMU_SMEN_SMID_SHIFT));
		}

		/* enable/disable both error signals on the specified block */
		gic_fmu_write_smen(base, smen |
				(FMU_SMEN_BOTH_SIGNALS << FMU_SMEN_SMID_SHIFT));
	}
}


static void gic700_fmu_disable_all_sm_blkid(uintptr_t base, unsigned int blk_type,
					    uint64_t blkid_mask)
{
	gic700_fmu_config_all_sm_blkid(base, blk_type, blkid_mask, false);
}

static void gic700_fmu_enable_all_sm_blkid(uintptr_t base, unsigned int blk_type,
					   uint64_t blkid_mask)
{
	gic700_fmu_config_all_sm_blkid(base, blk_type, blkid_mask, true);
}

void gic700_fainlight_fmu_clear_spi_collator_errors(uintptr_t base)
{
	uint32_t num_blk = gic_fmu_read_erridr(base) & FMU_ERRIDR_NUM_MASK;
	uint64_t errgsr_val = 0UL;
	uint64_t errstatus = 0UL;
	uint32_t index = 0U;
	uint32_t smen = 0U;

	assert(num_blk == FMU_ERRIDR_NUM);

	/* Check ERRGSR to get the status of the GIC-700 error records */
	errgsr_val = gic_fmu_read_errgsr(base);

	if (errgsr_val != 0U) {
		index = (uint32_t)__builtin_ctzll(errgsr_val);

		for (uint32_t i = 0U; i <= FMU_BLK_SPICOL_NON_CRITICAL; i++) {

			/* 1. Enable FMU error signal outputs */
			smen = ((uint32_t)FMU_BLK_TYPE_SPICOL << FMU_SMEN_BLK_TYPE_SHIFT);
			smen |= (uint32_t)(FMU_SMEN_EN_BIT);
			smen |= ((uint32_t)FMU_SMEN_BOTH_SIGNALS << FMU_SMEN_SMID_SHIFT);
			gic_fmu_write_smen(base,
				(smen |= ((uint32_t)i << FMU_SMEN_BLK_ID_SHIFT)));

			/* 2. Clear FMU Error logged in Error Type Page */
			gic700_fmu_write_smwdata(base, CLR_CRC_TIMEOUT_ERROR);
			gic700_fmu_write_smwr(base, FMU_PAGE_ID_INT_PROTECTION |
				((uint32_t)FMU_SMID_AXI_STREAM_CRC_ERR << FMU_SMID_SHIFT) |
				((uint32_t)i << FMU_BLKID_SHIFT) |
				((uint32_t)FMU_BLK_TYPE_SPICOL << FMU_BLKTYPE_SHIFT));
		}

		/* 3. Clear FMU Error logged in Error Records */
		for (uint32_t i = 0U; i < FMU_NUM_OF_SPI_COLLATORS; i++) {
			errstatus = gic_fmu_read_errstatus(base, index);

			/*
			 * Clear FMU error at source by writing to V,
			 * UE and OF bits of FMU_ERR_STATUS
			 */
			gic_fmu_write_errstatus(base, index,
				(errstatus & FMU_ERRSTATUS_CLEAR));
			VERBOSE(" Read back %u error status : 0x%lx\n", i,
				gic_fmu_read_errstatus(base, index));

			/* Write to FMU_ERRUPDATE register */
			gic700_fmu_write_errupdate(base, (uint32_t)(
				((uint32_t)(FMU_BLK_TYPE_SPICOL) << FMU_ERRUPDATE_REC_PAIR_SHIFT) |
				((uint32_t)0U << FMU_ERRUPDATE_BLK_ID_SHIFT) |
				FMU_ERRUPDATE_CLR_C_OFX |
				FMU_ERRUPDATE_CLR_NC_OFX));
			VERBOSE(" Read back %u error status : 0x%lx\n", i,
				gic_fmu_read_errstatus(base, index));
		}

		errgsr_val = gic_fmu_read_errgsr(base);
		if (errgsr_val != 0U) {
			WARN("GIC_FMU : Error 0x%lx is not cleared\n", errgsr_val);
		} else {
			INFO("GIC_FMU : All errors cleared\n");
		}
	}
}

/*
 * Initialization sequence for the FMU
 *
 * 1. enable error detection for the specified blocks in blkid_mask
 *    of error records that are present in blk_present_mask,
 * 2. enable MBIST REQ and FMU Clk Gate override safety mechanisms for error records
 *    that are present on the platform
 *
 * The platforms are expected to pass `errctlr_ce_en` and `errctlr_ue_en`.
 */
void gic700_fainlight_fmu_init(uint64_t base, uint64_t blk_present_mask,
			       uint64_t blkid_mask,
		     bool errctlr_ce_en, bool errctlr_ue_en)
{
	unsigned int num_blk = gic_fmu_read_erridr(base) & FMU_ERRIDR_NUM_MASK;
	uint64_t errctlr;

	assert(num_blk == FMU_ERRIDR_NUM);

	/* sanitize block present mask */
	blk_present_mask &= FMU_BLK_PRESENT_MASK;

	/* Enable error detection for all error records */
	for (unsigned int i = 0U; i < num_blk; i++) {

		/*
		 * Skip the FMU init flow for the blocks that are not present.
		 */
		if ((blk_present_mask & BIT(i)) == 0U) {
			continue;
		}

		/* Clear ERR<n>_STATUS */
		gic_fmu_write_errstatus(base, i, 0xFFFFFFFFU);

		/*
		 * Configure safety mechanisum only for even nubmered records.
		 * This is because each block type has two error records,
		 * but only need to be configured once. so we configure it for
		 * the first error record, which is even numbered.
		 */
		if ((i & BIT(0)) == 0U) {
			uint32_t blk_type = i >> 1U;

			/*
		 	 * Disable all safety mechanisms for blocks that are not
		 	 * present and skip the next steps.
		 	 */
			if ((blk_present_mask & BIT(i)) == 0U) {
				gic700_fmu_disable_all_sm_blkid(base, blk_type, blkid_mask);
				continue;
			}

			/* enable safety mechanism for all SMs that do exist */
			gic700_fmu_enable_all_sm_blkid(base, blk_type, blkid_mask);
		}

		/* Read the error record control register */
		errctlr = gic_fmu_read_errctlr(base, i);

		/* Enable error reporting and logging, if it is disabled */
		if ((errctlr & FMU_ERRCTLR_ED_BIT) == 0U) {
			errctlr |= FMU_ERRCTLR_ED_BIT;
		}

		/* Enable client provided ERRCTLR settings */
		errctlr |= (errctlr_ce_en ? (FMU_ERRCTLR_CI_BIT | FMU_ERRCTLR_CE_EN_BIT) : 0);
		errctlr |= (errctlr_ue_en ? FMU_ERRCTLR_UI_BIT : 0U);

		gic_fmu_write_errctlr(base, i, errctlr);
	}

	INFO("GIC-700 Fainlight FMU initialization successful, mpidr=0x%lx\n", read_mpidr());
}

/*
 * Disable protection for specific PPI (private peripheral interrupt)
 *
 * base: base address of the GIC-700 FMU
 * gci_block: GCI (GICR) block number
 * intid: PPI wire number (count linearly across all PEs in the GCI block)
 */
void gic700_fmu_disable_ppi_protection(uintptr_t base, uint32_t gci_block,
				       uint32_t intid)
{
	uint32_t smwr = gic700_fmu_safety_mechanism_selector_val(
			FMU_BLK_TYPE_GCI, gci_block, FMU_SMID_INT_PROT) |
			FMU_INT_PROT_ENABLEMENT_PAGE;

	/* SMWDATA to disable interrupt protection for intid */
	uint32_t smwdata = intid & FMU_INT_PROT_PG1_INTID_MASK;
	smwdata &= ~FMU_INT_PROT_PG1_ENABLE_BIT;
	smwdata &= ~FMU_INT_PROT_PG1_ENABLE_TRANSIENT_BIT;

	gic700_fmu_write_smwdata(base, smwdata);
	gic700_fmu_write_smwr(base, smwr);
}
