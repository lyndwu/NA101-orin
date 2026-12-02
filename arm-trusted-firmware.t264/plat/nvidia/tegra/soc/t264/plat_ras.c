/*
 * Copyright (c) 2024-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <bl31/ehf.h>
#include <errno.h>
#include <drivers/arm/gicv3.h>
#include <drivers/arm/gic700_fainlight_fmu.h>
#include <inttypes.h>
#include <lib/utils_def.h>
#include <plat/common/platform.h>
#include <services/sdei.h>
#include <stdint.h>
#include <stdbool.h>

#include <slc_ctrl.h>
#include <tegra_platform.h>
#include <tegra_private.h>
#include <tegra_sivc.h>
#include <tegra264_ras.h>
#include <tegra264_private.h>

#if RAS_EXTENSION

DEFINE_BAKERY_LOCK(tegra264_ras_lock);
static bool system_is_not_recoverable = false;

/* Define the constants for PCIe poison SERR handling */
#define IERR_DATA_FROM_INTERNAL_MEM 			0x2
#define RAS_MISC2_SRC_ID_SHIFT 				0
#define RAS_MISC2_TGT_ID_SHIFT 				12
#define RAS_MISC2_SRC_ID_MASK 				0x7FF
#define RAS_MISC2_TGT_ID_MASK 				0x7FF
#define RAS_TGT_ID_IS_CPU 				0x1

/*
 * Structure to store RAS error information for FSI SIVC reporting
 */
#if ENABLE_FSI_ERROR_REPORTING
struct fsi_sivc_ras_error_info error_info;

/*
 * Macro to initialize the FSI SIVC RAS error info structure and report to FSI
 */
#define REPORT_RAS_ERROR_TO_FSI(_base, _status, _addr, _misc0, \
					_misc1, _misc2, _misc3) \
	do { \
		error_info = (struct fsi_sivc_ras_error_info){ \
			.base = (_base), \
			.status = (_status), \
			.addr = (_addr), \
			.misc0 = (_misc0), \
			.misc1 = (_misc1), \
			.misc2 = (_misc2), \
			.misc3 = (_misc3) \
		}; \
		tegra264_report_ras_errors_to_fsi(&error_info); \
	} while (0)

#endif

/*
 * SMMU
 *
 * T264 contains 5 ARM SMMU instances (all are of SMMU-600AE variant, SMMUv3.1
 * spec and version of ARMv8.2.
 *
 * muiltiple instances are implemented:
 *    ISO
 *    NISO-SR (non-ISO safety related)
 *    NISO (regular non-ISO)
 *    iGPU
 *    Display SMMU
 *
 * each SMMU instance contains 1 TCU unit.
 *
 */

#define TEGRA264_SMMU_COUNT	5U
#define TCU_TAG_CORRUPTED	7U
#define TCU_DATA_CORRUPTED	8U

struct smmu_ras_error_records {
	char *name;
	uint64_t base;
	uint32_t interrupt;
};

static const char *smmu_ierr_str[] = {
	"stage 1, level 0 walk cache",
	"stage 1, level 1 walk cache",
	"stage 1, level 2 walk cache",
	"stage 1, level 3 walk cache",
	"stage 2, level 0 walk cache",
	"stage 2, level 1 walk cache",
	"stage 2, level 2 walk cache",
	"stage 2, level 3 walk cache",
	"Configuration cache",
};

/*
 * the serr for parity error on ARM Poseidon core is 0b11010. ierr field
 * is valid only if serr field is parity error, in which case ierr identifies
 * which specific parity error is detected.
 */

#define SERR_CORE_PARITY_ERROR	0x1AU

#define for_each_err(_i, _info, records) \
	for ((_i) = 0U, (_info) = records; \
		(_i) < ARRAY_SIZE(records); \
		(_i)++, (_info)++)

static bool tegra_plat_is_not_fpga(uint32_t die, uint32_t instance);
static bool tegra_soc_is_t264(uint32_t die, uint32_t instance);
static bool is_slc_slice_present(uint32_t die, uint32_t slice);

static struct ras_err_descriptor cluster_misc_ras_errors[] = {
	CLUSTER_MISC_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor cluster_clocks_ras_errors[] = {
	CLUSTER_CLKS_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor uch_abu_ras_errors[] = {
	UCH_ABU_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor uch_iob_ras_errors[] = {
	UCH_IOB_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor uch_rist_ras_errors[] = {
	UCH_RIST_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor uch_ih_ras_errors[] = {
	UCH_IH_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor ucf_cache_ras_errors[] = {
	UCF_CACHE_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor ucf_psw_ras_errors[] = {
	UCF_PSW_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor ucf_rsw_ras_errors[] = {
	UCF_RSW_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor ucf_msw_ras_errors[] = {
	UCF_MSW_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor ucf_csw_ras_errors[] = {
	UCF_CSW_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor ucf_usw_ras_errors[] = {
	UCF_USW_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor ucf_scb_ras_errors[] = {
	UCF_USW_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor scb_igpu_ras_errors[] = {
	SCB_IGPU_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

static struct ras_err_descriptor gicfainlight_fmu_ras_errors[] = {
	GIC_FAINLIGHT_FMU_RAS_ERRORS(ONE_RAS_ERROR_DESCRIPTOR)
};

DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_0_0, cluster_misc, 0U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_0_1, cluster_misc, 1U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_0_2, cluster_misc, 2U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_0_3, cluster_misc, 3U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_1_0, cluster_misc, 4U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_1_1, cluster_misc, 5U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_1_2, cluster_misc, 6U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_1_3, cluster_misc, 7U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_2_0, cluster_misc, 8U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_2_1, cluster_misc, 9U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_2_2, cluster_misc, 10U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_2_3, cluster_misc, 11U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_3_0, cluster_misc, 12U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_misc_3_1, cluster_misc, 13U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_0_0, ucf_cache, 0U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_0_1, ucf_cache, 1U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_1_0, ucf_cache, 2U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_1_1, ucf_cache, 3U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_2_0, ucf_cache, 4U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_2_1, ucf_cache, 5U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_3_0, ucf_cache, 6U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_3_1, ucf_cache, 7U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_4_0, ucf_cache, 8U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_4_1, ucf_cache, 9U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_5_0, ucf_cache, 10U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_5_1, ucf_cache, 11U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_6_0, ucf_cache, 12U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_6_1, ucf_cache, 13U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_7_0, ucf_cache, 14U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_cache_7_1, ucf_cache, 15U, is_slc_slice_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_clocks_0_0, cluster_clocks, 0U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_clocks_0_1, cluster_clocks, 2U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_clocks_1_0, cluster_clocks, 4U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_clocks_1_1, cluster_clocks, 6U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_clocks_2_0, cluster_clocks, 8U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_clocks_2_1, cluster_clocks, 10U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA_FS(cluster_clocks_3_0, cluster_clocks, 12U, tegra264_is_cluster_present)
DEFINE_ONE_RAS_AUX_DATA(uch_abu, uch_abu)
DEFINE_ONE_RAS_AUX_DATA(uch_iob, uch_iob)
DEFINE_ONE_RAS_AUX_DATA_FS(uch_rist0, uch_rist, 0U, tegra_soc_is_t264)
DEFINE_ONE_RAS_AUX_DATA_FS(uch_rist1, uch_rist, 1U, tegra_plat_is_not_fpga)
DEFINE_ONE_RAS_AUX_DATA(uch_ih, uch_ih)
DEFINE_ONE_RAS_AUX_DATA(ucf_psw_0, ucf_psw)
DEFINE_ONE_RAS_AUX_DATA(ucf_psw_1, ucf_psw)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_psw_2, ucf_psw, 2U, tegra_soc_is_t264)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_psw_3, ucf_psw, 3U, tegra_soc_is_t264)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_rsw, ucf_rsw, 0U, tegra_soc_is_t264)
DEFINE_ONE_RAS_AUX_DATA(ucf_msw_0, ucf_msw)
DEFINE_ONE_RAS_AUX_DATA(ucf_msw_1, ucf_msw)
DEFINE_ONE_RAS_AUX_DATA(ucf_msw_2, ucf_msw)
DEFINE_ONE_RAS_AUX_DATA(ucf_msw_3, ucf_msw)
DEFINE_ONE_RAS_AUX_DATA(ucf_msw_4, ucf_msw)
DEFINE_ONE_RAS_AUX_DATA(ucf_msw_5, ucf_msw)
DEFINE_ONE_RAS_AUX_DATA(ucf_msw_6, ucf_msw)
DEFINE_ONE_RAS_AUX_DATA(ucf_msw_7, ucf_msw)
DEFINE_ONE_RAS_AUX_DATA(ucf_csw_0, ucf_csw)
DEFINE_ONE_RAS_AUX_DATA(ucf_csw_1, ucf_csw)
DEFINE_ONE_RAS_AUX_DATA(ucf_usw, ucf_usw)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_scb_ha_0, ucf_scb, 0U, tegra_soc_is_t264)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_scb_ha_1, ucf_scb, 0U, tegra_soc_is_t264)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_scb_ra_0, ucf_scb, 0U, tegra_soc_is_t264)
DEFINE_ONE_RAS_AUX_DATA_FS(ucf_scb_ra_1, ucf_scb, 0U, tegra_soc_is_t264)
DEFINE_ONE_RAS_AUX_DATA(scb_igpu_0_0, scb_igpu)
DEFINE_ONE_RAS_AUX_DATA(scb_igpu_0_1, scb_igpu)
DEFINE_ONE_RAS_AUX_DATA(scb_igpu_0_2, scb_igpu)
DEFINE_ONE_RAS_AUX_DATA(scb_igpu_0_3, scb_igpu)
DEFINE_ONE_RAS_AUX_DATA(scb_igpu_1_0, scb_igpu)
DEFINE_ONE_RAS_AUX_DATA_FS(scb_igpu_1_1, scb_igpu, 5, tegra_plat_is_not_fpga)
DEFINE_ONE_RAS_AUX_DATA_FS(scb_igpu_1_2, scb_igpu, 6, tegra_plat_is_not_fpga)
DEFINE_ONE_RAS_AUX_DATA_FS(scb_igpu_1_3, scb_igpu, 7, tegra_plat_is_not_fpga)
DEFINE_ONE_RAS_AUX_DATA(gicfainlight_fmu, gicfainlight_fmu)

/*
 * This function is used to clear the memmap RAS error records
 */
static int clear_memmap_ras_error_records(uint64_t base, struct ras_aux_data *aux)
{
	uint32_t i, ret = 0;
	uint32_t ierr, serr;
	struct ras_err_descriptor *err_list = aux->err_descriptor;
	uint64_t status, addr, misc0, misc1, misc2, misc3;

	assert(aux != NULL);

	ret = mmap_add_dynamic_region(base, base,
			PAGE_SIZE, MT_DEVICE | MT_RW | MT_SECURE);
	assert(ret == 0);

	addr = ser_get_addr(base, 0U);
	status = ser_get_status(base, 0U);
	misc0 = ser_get_misc0(base, 0U);
	misc1 = ser_get_misc1(base, 0U);
	misc2 = mmio_read_64(base + ERR_MISC2(0U));
	misc3 = mmio_read_64(base + ERR_MISC3(0U));

#if ENABLE_FSI_ERROR_REPORTING
	/* Report UE RAS error info to FSI */
	if (ERR_STATUS_GET_FIELD(status, UE) != 0U) {
		REPORT_RAS_ERROR_TO_FSI(
			base,
			status,
			addr,
			misc0,
			misc1,
			misc2,
			misc3
		);
	}
#endif

	ierr = (uint32_t)ERR_STATUS_GET_FIELD(status, IERR);
	serr = (uint32_t)ERR_STATUS_GET_FIELD(status, SERR);

	ERROR("******** %s *************\n", __func__);
	if (ERR_STATUS_GET_FIELD(status, UE) != 0U) {
		ERROR("RAS Uncorrectable Error in %s, mpidr=0x%lx\n", aux->name, read_mpidr());
		ret = -ENOTRECOVERABLE;

	} else if (ERR_STATUS_GET_FIELD(status, CE) != 0U) {
		ERROR("RAS Correctable Error in %s, mpidr=0x%lx\n", aux->name, read_mpidr());

	} else if (ERR_STATUS_GET_FIELD(status, DE) != 0U) {
		ERROR("RAS Deferred Error in %s, mpidr=0x%lx\n", aux->name, read_mpidr());

#if RAS_ERROR_INJECTION
		/* In case DUI bit is set, a DE gets reported as a ERI */
		uint64_t err_ctlr = mmio_read_64(base + ERR_CTLR(0));
		if (err_ctlr & BIT(ERR_CTLR_DUI_SHIFT)) {
			ret = -ENOTRECOVERABLE;
		}
#endif
	} else {
		ERROR("Unkown Error Type\n");
	}

	/* IERR to error message */
	for (i = 0; i < aux->num_of_errors; i++) {
		if ((ierr + 32U) == err_list[i].error_bit_offset) {
			ERROR("\tIERR = %s: 0x%x\n",
				err_list[i].error_description, ierr);
			break;
		}
	}

	if (i == aux->num_of_errors) {
		ERROR("\tUnknown IERR: 0x%x\n", ierr);
	}

	ERROR("\tStatus = 0x%" PRIx64 "\n", status);
	ERROR("\tSERR = %s: 0x%x\n", ras_serr_to_str(serr), serr);

	/* Overflow, multiple errors have been detected. */
	if (ERR_STATUS_GET_FIELD(status, OF) != 0U) {
		ERROR("\tOverflow (there may be more errors)\n");
	}

	/* Miscellaneous Register Valid. */
	if (ERR_STATUS_GET_FIELD(status, MV) != 0U) {
		ERROR("\tMISC0 = 0x%" PRIx64 "\n", misc0);
		ERROR("\tMISC1 = 0x%" PRIx64 "\n", misc1);
		ERROR("\tMISC2 = 0x%" PRIx64 "\n", misc2);
		ERROR("\tMISC3 = 0x%" PRIx64 "\n", misc3);
	}

	/* Address Valid. */
	if (ERR_STATUS_GET_FIELD(status, AV) != 0U) {
		ERROR("\tADDR = 0x%" PRIx64 "\n", addr);
	}

	if (ERR_STATUS_GET_FIELD(status, ER) != 0U) {
		ERROR("\tIn Band Error (External Abort) Detected\n");
	}

	ERROR("**************************************\n");

	/* Write to clear reported error records - as per GFD */
	/* clear corrected error count */
	mmio_write_64(base + ERR_MISC0(0), 0UL);

	/* clear error status */
	ERR_STATUS_CLR_FIELD(status, SERR);
	ERR_STATUS_CLR_FIELD(status, IERR);

	VERBOSE("%s: write 0x%" PRIx64 " to clear error status\n",
		__func__, status);
	mmio_write_64(base + ERR_STATUS(0), status);

	status = mmio_read_64(base + ERR_STATUS(0));
	if (status != 0U) {
		WARN("%s: error status not cleared 0x%" PRIx64 "\n",
			__func__, status);
	}

	/* clear miscellaneous registers */
	mmio_write_64(base + ERR_MISC0(0), 0UL);
	mmio_write_64(base + ERR_MISC1(0), 0UL);
	mmio_write_64(base + ERR_MISC2(0), 0UL);
	mmio_write_64(base + ERR_MISC3(0), 0UL);
	mmio_write_64(base + ERR_ADDR(0), 0UL);

	mmap_remove_dynamic_region(base, PAGE_SIZE);

	/* set flag to use for triggering system halt later */
	system_is_not_recoverable = (ret == -ENOTRECOVERABLE);

	return ret;
}

#if ENABLE_FSI_ERROR_REPORTING
void tegra264_report_ras_errors_to_fsi(struct fsi_sivc_ras_error_info *err_data)
{
	uint64_t target_cpu = plat_my_core_pos();
	tegra_sivc_error_frame_t error_report_frame[] = { {0} };
	uint32_t i;
	uint64_t *error_fields[] = {
		&err_data->base,
		&err_data->addr,
		&err_data->status,
		&err_data->misc0,
		&err_data->misc1,
		&err_data->misc2,
		&err_data->misc3
	};

	if (!tegra_fsi_fw_is_loaded()) {
		WARN("%s: Skipping error reporting as FSI-FW is not loaded\n", __func__);
		return;
	}

	error_report_frame->reporterid = (tegra_sivc_reporterid_t)ATF_RAS_ERROR_REPORT_ID;
	error_report_frame->timestamp = read_cntps_tval_el1();

	VERBOSE("tegra264_report_ras_errors_to_fsi:\n"
		"\tstatus: 0x%lx\n"
		"\taddr:   0x%lx\n"
		"\tmisc0:  0x%lx\n"
		"\tmisc1:  0x%lx\n"
		"\tmisc2:  0x%lx\n"
		"\tmisc3:  0x%lx\n",
		err_data->status, err_data->addr,
		err_data->misc0, err_data->misc1,
		err_data->misc2, err_data->misc3);

	/* Report all error fields in a loop */
	for (i = 0U; i < (sizeof(error_fields) / sizeof(error_fields[0])); i++) {
		error_report_frame->errorcode = (uint32_t)((*error_fields[i] >> 32) & UINT32_MAX);
		error_report_frame->error_attribute = (uint32_t)(*error_fields[i] & UINT32_MAX);
		CHECK_ERROR_STUB(tegra_sivc_write(error_report_frame, SIVC_FATAL_ERROR, target_cpu));
	}
}
#endif

static bool tegra_plat_is_not_fpga(uint32_t die, uint32_t instance)
{
	return !tegra_platform_is_fpga();
}

static bool tegra_soc_is_t264(uint32_t die, uint32_t instance)
{
	return tegra_chipid_is_t264();
}

static bool is_slc_slice_present(uint32_t die, uint32_t slice)
{
	return tegra264_is_slc_slice_present(die, slice);
}

/*
 * This function dumps core RAS records from the previous boot. This is a
 * required interface.
 */
void tegra_ras_dump_core_records(void)
{
	; /* do nothing */
}

/*
 * Disable the generation of RAS faults and error interrupts for
 * corrected and  deferrable errors
 *
 * Keep uncorrected errors and by extension RAS mux enabled as required by GFD.
 */
void tegra264_core_ras_disable(void)
{
	u_register_t err_ctlr = read_erxctlr_el1();

	/* Disable fault handling interrupt for Corrected errors */
	ERR_CTLR_CLR_FIELD(err_ctlr, CFI);

	/*
	 * Disable fault handling interrupt for Deferred and Uncorrected
	 * errors
	 */
	ERR_CTLR_CLR_FIELD(err_ctlr, FI);

	/* Enable error recovery interrupt for Uncorrected errors */
	ERR_CTLR_SET_FIELD(err_ctlr, UI, 1U);

	write_erxctlr_el1(err_ctlr);
}

static struct ras_err_descriptor tegra264_poseidon_desc_list[] = {
	{
		.error_description = "unknown source of internal state parity error",
	},
	{
		.error_description = "parity error on general register file",
	},
	{
		.error_description = "parity error on vector register file",
	},
	{
		.error_description = "unknown error",
	},
	{
		.error_description = "parity error on loadstore unit",
	},
	{
		.error_description = "parity error on vector unit",
	},
	{
		.error_description = "parity error on MMU",
	},
	{
		.error_description = "parity error on level 2 unit",
	},
	{
		.error_description = "parity error on GIC CPU interface",
	},
	{
		.error_description = "unknown error",
	},
	{
		.error_description = "parity error on intruction fetch unit",
	},
	{
		.error_description = "parity error on intruction decode unit",
	},
	{
		.error_description = "parity error on rename unit",
	},
	{
		.error_description = "parity error on commit unit",
	},
	{
		.error_description = "unknown error",
	},
	{
		.error_description = "parity error on integer execution unit",
	},
	{
		.error_description = "parity error on AXI stream converter",
	},
};
static struct ras_aux_data tegra264_sysreg_ras_record = {
	.name = "Poseidon Core",
	.err_descriptor = tegra264_poseidon_desc_list,
	.num_of_errors = ARRAY_SIZE(tegra264_poseidon_desc_list),
};

static int tegra264_gicfmu_ras_probe(const struct err_record_info *info,
						int *probe_data)
{
	return gic700_fmu_probe(info->memmap.base_addr, probe_data);
}

static int tegra264_gicfmu_ras_handler(
			const struct err_record_info *info, int probe_data,
			const struct err_handler_data *const data)
{
	uint64_t errstatus = gic700_fmu_ras_handler(info->memmap.base_addr, probe_data);

	/*
	 * If the error was uncorrectable:
	 *    - Set return value to indicate unrecoverable error
	 *    - Set global flag to trigger system halt
	 *    - Report UE RAS error info to FSI
	 */
	if (errstatus != 0UL) {
		if ((errstatus & FMU_ERRSTATUS_UE_BIT) != 0U) {
			/* set flag to use for triggering system halt later */
			system_is_not_recoverable = true;
#if ENABLE_FSI_ERROR_REPORTING
			/* Report UE RAS error info to FSI */
			REPORT_RAS_ERROR_TO_FSI(
				info->memmap.base_addr,
				errstatus,
				(uint64_t)gic700_fmu_read_smrdata(info->memmap.base_addr),
				RAS_ERROR_DUMMY_PATTERN,
				RAS_ERROR_DUMMY_PATTERN,
				RAS_ERROR_DUMMY_PATTERN,
				RAS_ERROR_DUMMY_PATTERN
			);
#endif
		}
	}

	return 0;
}

static int tegra264_sysreg_ras_probe(const struct err_record_info *info,
						int *err_idx)
{
	return ser_probe_sysreg(info->sysreg.idx_start, info->sysreg.num_idx,
				err_idx);
}

static int tegra264_sysreg_ras_handler(
			const struct err_record_info *info, int probe_data,
			const struct err_handler_data *const data)
{
	uint32_t ret = 0;
	uint32_t ierr, serr;
	uint64_t status, addr, misc0, misc1, misc2, misc3;
	struct ras_aux_data *aux = (struct ras_aux_data *)info->aux_data;

	ser_sys_select_record((uint32_t)probe_data);

	status = read_erxstatus_el1();
	addr = read_erxaddr_el1();
	misc0 = read_erxmisc0_el1();
	misc1 = read_erxmisc1_el1();
	misc2 = read_erxmisc2_el1();
	misc3 = read_erxmisc3_el1();

	ierr = (uint32_t)ERR_STATUS_GET_FIELD(status, IERR);
	serr = (uint32_t)ERR_STATUS_GET_FIELD(status, SERR);

#if ENABLE_FSI_ERROR_REPORTING
	/* Report UE RAS error to FSI */
	if (ERR_STATUS_GET_FIELD(status, UE) != 0U) {
		REPORT_RAS_ERROR_TO_FSI(
			RAS_ERROR_DUMMY_PATTERN,
			status,
			addr,
			misc0,
			misc1,
			misc2,
			misc3
		);
	}
#endif

	ERROR("******** %s ***************\n", __func__);

	/* Find the error type and clear the status bit */
	if (ERR_STATUS_GET_FIELD(status, UE) != 0U) {
		ERROR("RAS Uncorrectable Error in %s\n", aux->name);
		ret = -ENOTRECOVERABLE;
	} else if (ERR_STATUS_GET_FIELD(status, CE) != 0U) {
		ERROR("RAS Corrected Error in %s\n", aux->name);
	} else if (ERR_STATUS_GET_FIELD(status, DE) != 0U) {
		ERROR("RAS Deferred Error in %s\n", aux->name);
	} else {
		ERROR("Unkown Error Type\n");
	}

	ERROR("\tStatus = 0x%" PRIx64 "\n", status);
	ERROR("\tSERR = %s: 0x%x\n", ras_serr_to_str(serr), serr);

	if (serr == SERR_CORE_PARITY_ERROR) {
		const char *str_ierr = "unknown_error";
		if (ierr < aux->num_of_errors)
			str_ierr = aux->err_descriptor[ierr].error_description;
		ERROR("\tIERR = %s: 0x%x\n", str_ierr, ierr);
	}

	/* Overflow, multiple errors have been detected. */
	if (ERR_STATUS_GET_FIELD(status, OF) != 0U) {
		ERROR("\tOverflow Detected (there may be more errors)\n");
	}

	/* Miscellaneous Register Valid. */
	if (ERR_STATUS_GET_FIELD(status, MV) != 0U) {
		ERROR("\tMISC0 = 0x%" PRIx64 "\n", misc0);
		ERROR("\tMISC1 = 0x%" PRIx64 "\n", misc1);
		ERROR("\tMISC2 = 0x%" PRIx64 "\n", misc2);
		ERROR("\tMISC3 = 0x%" PRIx64 "\n", misc3);
	}

	/* Address Valid. */
	if (ERR_STATUS_GET_FIELD(status, AV) != 0U) {
		ERROR("\tADDR = 0x%" PRIx64 "\n", addr);
	}

	if (ERR_STATUS_GET_FIELD(status, ER) != 0U) {
		ERROR("\tIn Band Error (External Abort) Detected\n");
	}

	ERROR("**************************************\n");

	/* Write to clear reported error records */
	/* clear corrected error count */
	write_erxmisc0_el1(0U);

	/* clear error status */
	ERR_STATUS_CLR_FIELD(status, SERR);
	ERR_STATUS_CLR_FIELD(status, IERR);

	VERBOSE("%s: write 0x%" PRIx64 " to clear error status\n",
		__func__, status);
	write_erxstatus_el1(status);

	status = read_erxstatus_el1();
	if (status != 0U) {
		WARN("%s: error status not cleared 0x%" PRIx64 "\n",
			__func__, status);
	}

	/* set flag to use for triggering system halt later */
	system_is_not_recoverable = (ret == -ENOTRECOVERABLE);

	/* error handled */
	return ret;
}

static int tegra264_memmap_ras_probe(const struct err_record_info *info,
						int *err_idx)
{
	uint32_t ret = 0;
	uint64_t base = info->memmap.base_addr;
	struct ras_aux_data *data = (struct ras_aux_data *)info->aux_data;

	if (data->is_present == false) {
		return 0;
	}

	if ((t264_get_socket_count() == 1U) &&
	    (base > TEGRA_REMOTE_CHIP_MEM_OFFSET(1U))) {
		return 0;
	}

	ret = mmap_add_dynamic_region(base, base,
			PAGE_SIZE, MT_DEVICE | MT_RW | MT_SECURE);

	assert(ret == 0);
	ret = ser_probe_memmap(base, info->memmap.size_num_k,
				err_idx);

	mmap_remove_dynamic_region(base, PAGE_SIZE);

	return ret;
}

static int tegra264_memmap_ras_handler(
			const struct err_record_info *info, int probe_data,
			const struct err_handler_data *const data)
{
	uint32_t ret = 0;
	uint64_t base = info->memmap.base_addr;
	struct ras_aux_data *aux = (struct ras_aux_data *)info->aux_data;

	assert(base < PLAT_PHY_ADDR_SPACE_SIZE);

	ret = clear_memmap_ras_error_records(base, aux);

	return ret;
}

#define ERR_RECORD_CLUSTER_MISC(die, psn, cluster) \
	ERR_RECORD_MEMMAP_V1(PSN ## psn ## _CLUSTER ## cluster ## _MISC_RAS_BASE +\
		TEGRA_REMOTE_CHIP_MEM_OFFSET(die), \
		STD_ERR_NODE_SIZE_NUM_K,				\
		tegra264_memmap_ras_probe, tegra264_memmap_ras_handler, \
		&cluster_misc_ ## psn ## _ ## cluster ## _aux_data)

#define ERR_RECORD_CLUSTER_CLOCKS(die, psn, ras_num) \
	ERR_RECORD_MEMMAP_V1(PSN ## psn ## _CLUSTER_CLOCKS_RAS ## ras_num ## _BASE +\
		TEGRA_REMOTE_CHIP_MEM_OFFSET(die), \
		STD_ERR_NODE_SIZE_NUM_K,				\
		tegra264_memmap_ras_probe, tegra264_memmap_ras_handler, \
		&cluster_clocks_ ## psn ## _ ## ras_num ## _aux_data)

#define ERR_RECORD_ONE_NODE(BASE, descriptor) \
	ERR_RECORD_MEMMAP_V1( BASE,  STD_ERR_NODE_SIZE_NUM_K, \
		tegra264_memmap_ras_probe, tegra264_memmap_ras_handler, \
		&descriptor ## _aux_data),				\
	ERR_RECORD_MEMMAP_V1( BASE + TEGRA_REMOTE_CHIP_MEM_OFFSET(1U),	\
		STD_ERR_NODE_SIZE_NUM_K,				\
		tegra264_memmap_ras_probe, tegra264_memmap_ras_handler, \
		&descriptor ## _aux_data)

#define ERR_RECORD_UCF_CACHE(msn, slice) \
	ERR_RECORD_MEMMAP_V1( MSN ## msn ##_SCC_SLICE ## slice ## _RAS_BASE, \
		STD_ERR_NODE_SIZE_NUM_K,				\
		tegra264_memmap_ras_probe, tegra264_memmap_ras_handler, \
		&ucf_cache_ ## msn ## _ ## slice ## _aux_data),		\
	ERR_RECORD_MEMMAP_V1( MSN ## msn ##_SCC_SLICE ## slice ## _RAS_BASE + \
		TEGRA_REMOTE_CHIP_MEM_OFFSET(1U),			\
		STD_ERR_NODE_SIZE_NUM_K,				\
		tegra264_memmap_ras_probe, tegra264_memmap_ras_handler, \
		&ucf_cache_ ## msn ## _ ## slice ## _aux_data)

#define ERR_RECORD_SCB_IGPU(csw, ras_inst) \
	ERR_RECORD_MEMMAP_V1( UCF_CSW ## csw ##_SCB_GA_PA_RAS ## ras_inst ## _BASE, \
		STD_ERR_NODE_SIZE_NUM_K,				\
		tegra264_memmap_ras_probe, tegra264_memmap_ras_handler, \
		&scb_igpu_ ## csw ## _ ## ras_inst ## _aux_data),	\
	ERR_RECORD_MEMMAP_V1( UCF_CSW ## csw ##_SCB_GA_PA_RAS ## ras_inst ## _BASE +\
		TEGRA_REMOTE_CHIP_MEM_OFFSET(1U),			\
		STD_ERR_NODE_SIZE_NUM_K,				\
		tegra264_memmap_ras_probe, tegra264_memmap_ras_handler, \
		&scb_igpu_ ## csw ## _ ## ras_inst ## _aux_data)

#define ERR_RECORD_GICFAINLIGHT_FMU(base)			\
	ERR_RECORD_MEMMAP_V1( base, STD_ERR_NODE_SIZE_NUM_K,	\
	tegra264_gicfmu_ras_probe, tegra264_gicfmu_ras_handler,	\
	&gicfainlight_fmu_aux_data)

static struct err_record_info tegra264_cluster_misc_ras_records[] = {
	ERR_RECORD_CLUSTER_MISC(0, 0, 0),
	ERR_RECORD_CLUSTER_MISC(0, 0, 1),
	ERR_RECORD_CLUSTER_MISC(0, 0, 2),
	ERR_RECORD_CLUSTER_MISC(0, 0, 3),
	ERR_RECORD_CLUSTER_MISC(0, 1, 0),
	ERR_RECORD_CLUSTER_MISC(0, 1, 1),
	ERR_RECORD_CLUSTER_MISC(0, 1, 2),
	ERR_RECORD_CLUSTER_MISC(0, 1, 3),
	ERR_RECORD_CLUSTER_MISC(0, 2, 0),
	ERR_RECORD_CLUSTER_MISC(0, 2, 1),
	ERR_RECORD_CLUSTER_MISC(0, 2, 2),
	ERR_RECORD_CLUSTER_MISC(0, 2, 3),
	ERR_RECORD_CLUSTER_MISC(0, 3, 0),
	ERR_RECORD_CLUSTER_MISC(0, 3, 1),
	{0}, /* core 14 */
	{0}, /* core 15 */
	ERR_RECORD_CLUSTER_MISC(1, 0, 0),
	ERR_RECORD_CLUSTER_MISC(1, 0, 1),
	ERR_RECORD_CLUSTER_MISC(1, 0, 2),
	ERR_RECORD_CLUSTER_MISC(1, 0, 3),
	ERR_RECORD_CLUSTER_MISC(1, 1, 0),
	ERR_RECORD_CLUSTER_MISC(1, 1, 1),
	ERR_RECORD_CLUSTER_MISC(1, 1, 2),
	ERR_RECORD_CLUSTER_MISC(1, 1, 3),
	ERR_RECORD_CLUSTER_MISC(1, 2, 0),
	ERR_RECORD_CLUSTER_MISC(1, 2, 1),
	ERR_RECORD_CLUSTER_MISC(1, 2, 2),
	ERR_RECORD_CLUSTER_MISC(1, 2, 3),
	ERR_RECORD_CLUSTER_MISC(1, 3, 0),
	ERR_RECORD_CLUSTER_MISC(1, 3, 1),
	{0}, /* core 30 */
	{0}, /* core 31 */
};

static struct err_record_info tegra264_cluster_clks_ras_records[] = {
	ERR_RECORD_CLUSTER_CLOCKS(0, 0, 0),
	ERR_RECORD_CLUSTER_CLOCKS(0, 0, 1),
	ERR_RECORD_CLUSTER_CLOCKS(0, 1, 0),
	ERR_RECORD_CLUSTER_CLOCKS(0, 1, 1),
	ERR_RECORD_CLUSTER_CLOCKS(0, 2, 0),
	ERR_RECORD_CLUSTER_CLOCKS(0, 2, 1),
	ERR_RECORD_CLUSTER_CLOCKS(0, 3, 0),
	ERR_RECORD_CLUSTER_CLOCKS(1, 0, 0),
	ERR_RECORD_CLUSTER_CLOCKS(1, 0, 1),
	ERR_RECORD_CLUSTER_CLOCKS(1, 1, 0),
	ERR_RECORD_CLUSTER_CLOCKS(1, 1, 1),
	ERR_RECORD_CLUSTER_CLOCKS(1, 2, 0),
	ERR_RECORD_CLUSTER_CLOCKS(1, 2, 1),
	ERR_RECORD_CLUSTER_CLOCKS(1, 3, 0),
};

static struct err_record_info tegra264_poseidon_ras_records[] = {
	ERR_RECORD_SYSREG_V1(0U, 1U, tegra264_sysreg_ras_probe,
		tegra264_sysreg_ras_handler, &tegra264_sysreg_ras_record),
};

static struct err_record_info tegra264_gicfainlight_ras_record =
	ERR_RECORD_GICFAINLIGHT_FMU(TEGRA_GICFMU_BASE);

static struct err_record_info tegra264_noncore_ras_records[] = {
	ERR_RECORD_ONE_NODE(UCF_UCH_ABU_RAS_BASE, uch_abu),
	ERR_RECORD_ONE_NODE(UCF_UCH_IOB_RAS_BASE, uch_iob),
	ERR_RECORD_ONE_NODE(UCF_UCH_RIST_RAS0_BASE, uch_rist0),
	ERR_RECORD_ONE_NODE(UCF_UCH_RIST_RAS1_BASE, uch_rist1),
	ERR_RECORD_ONE_NODE(UCF_UCH_IH_RAS_BASE, uch_ih),

	ERR_RECORD_UCF_CACHE(0, 0),
	ERR_RECORD_UCF_CACHE(0, 1),
	ERR_RECORD_UCF_CACHE(1, 0),
	ERR_RECORD_UCF_CACHE(1, 1),
	ERR_RECORD_UCF_CACHE(2, 0),
	ERR_RECORD_UCF_CACHE(2, 1),
	ERR_RECORD_UCF_CACHE(3, 0),
	ERR_RECORD_UCF_CACHE(3, 1),
	ERR_RECORD_UCF_CACHE(4, 0),
	ERR_RECORD_UCF_CACHE(4, 1),
	ERR_RECORD_UCF_CACHE(5, 0),
	ERR_RECORD_UCF_CACHE(5, 1),
	ERR_RECORD_UCF_CACHE(6, 0),
	ERR_RECORD_UCF_CACHE(6, 1),
	ERR_RECORD_UCF_CACHE(7, 0),
	ERR_RECORD_UCF_CACHE(7, 1),

	ERR_RECORD_ONE_NODE(UCF_PSN0_PSW_RAS_BASE, ucf_psw_0),
	ERR_RECORD_ONE_NODE(UCF_PSN1_PSW_RAS_BASE, ucf_psw_1),
	ERR_RECORD_ONE_NODE(UCF_PSN2_PSW_RAS_BASE, ucf_psw_2),
	ERR_RECORD_ONE_NODE(UCF_PSN3_PSW_RAS_BASE, ucf_psw_3),

	ERR_RECORD_ONE_NODE(UCF_MSN0_MSW_RAS_BASE, ucf_msw_0),
	ERR_RECORD_ONE_NODE(UCF_MSN1_MSW_RAS_BASE, ucf_msw_1),
	ERR_RECORD_ONE_NODE(UCF_MSN2_MSW_RAS_BASE, ucf_msw_2),
	ERR_RECORD_ONE_NODE(UCF_MSN3_MSW_RAS_BASE, ucf_msw_3),
	ERR_RECORD_ONE_NODE(UCF_MSN4_MSW_RAS_BASE, ucf_msw_4),
	ERR_RECORD_ONE_NODE(UCF_MSN5_MSW_RAS_BASE, ucf_msw_5),
	ERR_RECORD_ONE_NODE(UCF_MSN6_MSW_RAS_BASE, ucf_msw_6),
	ERR_RECORD_ONE_NODE(UCF_MSN7_MSW_RAS_BASE, ucf_msw_7),

	ERR_RECORD_ONE_NODE(UCF_CSW_RAS0_BASE, ucf_csw_0),
	ERR_RECORD_ONE_NODE(UCF_CSW_RAS1_BASE, ucf_csw_1),

	ERR_RECORD_ONE_NODE(UCF_UHUBX_UHUBX_RAS_BASE, ucf_usw),

	ERR_RECORD_ONE_NODE(UCF_UHUBX_RSW_RAS_BASE, ucf_rsw),

	ERR_RECORD_ONE_NODE(UCF_UHUBX_REQUESTING_AGENT_RAS0_BASE, ucf_scb_ra_0),
	ERR_RECORD_ONE_NODE(UCF_UHUBX_REQUESTING_AGENT_RAS1_BASE, ucf_scb_ra_1),
	ERR_RECORD_ONE_NODE(UCF_UHUBX_HOME_AGENT_RAS0_BASE, ucf_scb_ha_0),
	ERR_RECORD_ONE_NODE(UCF_UHUBX_HOME_AGENT_RAS1_BASE, ucf_scb_ha_1),

	ERR_RECORD_SCB_IGPU(0, 0),
	ERR_RECORD_SCB_IGPU(0, 1),
	ERR_RECORD_SCB_IGPU(0, 2),
	ERR_RECORD_SCB_IGPU(0, 3),
	ERR_RECORD_SCB_IGPU(1, 0),
	ERR_RECORD_SCB_IGPU(1, 1),
	ERR_RECORD_SCB_IGPU(1, 2),
	ERR_RECORD_SCB_IGPU(1, 3),
};

REGISTER_ERR_RECORD_INFO(tegra264_noncore_ras_records);

static uint64_t get_error_type_bitmap(void *data, uint32_t error_type)
{
	uint32_t i;
	uint64_t bitmap = 0UL;
	struct ras_aux_data *aux_data = (struct ras_aux_data *)data;
	struct ras_err_descriptor *descriptor = aux_data->err_descriptor;

	for (i = 0U; i < aux_data->num_of_errors; i++) {
		if (descriptor[i].ras_error_type == error_type) {
			bitmap |= BIT_64(descriptor[i].error_bit_offset);
		}
	}

	return bitmap;
}

#define ras_mux_addr_by_cluster(die, cluster, reg)			\
	(UCF_UCH_IH_RAS_MUX + TEGRA_REMOTE_CHIP_MEM_OFFSET(die) +	\
	 (RAS_MUX_CORE_APERTURE_SIZE * (cluster)) + (reg))

#define ras_mux_addr_by_mpidr(mpidr, reg)				\
	ras_mux_addr_by_cluster(MPIDR_AFFLVL3_VAL(mpidr),		\
				MPIDR_AFFLVL2_VAL(mpidr), (reg))

static void disable_per_core_ras_mux(uint64_t mpidr)
{
	uint32_t die = (uint32_t)MPIDR_AFFLVL3_VAL(mpidr);
	int32_t core_pos = plat_core_pos_by_mpidr(mpidr);
	assert(core_pos >= 0);
	uint32_t cpu = (uint32_t)core_pos;

	uint64_t addr = ras_mux_addr_by_mpidr(mpidr,
					      RAS_MUX_CORE_0_GENERAL_ENABLE);
	struct ras_aux_data *aux;

	assert(cpu < ARRAY_SIZE(tegra264_cluster_misc_ras_records));
	aux = tegra264_cluster_misc_ras_records[cpu].aux_data;

	if (aux == NULL) {
		return;
	}

	if (aux->fs_check != NULL) {
		aux->is_present = aux->fs_check(die, aux->instance);
		/* this shall never be called if the core floor swept */
		assert(aux->is_present);
	}

	mmio_write_64(addr, 0ULL);
}

static void enable_per_core_ras_mux(uint64_t mpidr)
{
	uint32_t die = (uint32_t)MPIDR_AFFLVL3_VAL(mpidr);
	int32_t core_pos = plat_core_pos_by_mpidr(mpidr);
	assert(core_pos >= 0);
	uint32_t cpu = (uint32_t)core_pos;

	uint64_t addr, val;
	struct ras_aux_data *aux;

	assert(cpu < ARRAY_SIZE(tegra264_cluster_misc_ras_records));
	aux = tegra264_cluster_misc_ras_records[cpu].aux_data;

	if (aux == NULL) {
		return;
	}

	if (aux->fs_check != NULL) {
		aux->is_present = aux->fs_check(die, aux->instance);
		if (aux->is_present == false) {
			INFO("init skipping over %s\n", aux->name);
			return;
		}
	}

	/* Do read-modify-write to IH_RAS_MUX to avoid overwriting bits */
	addr = ras_mux_addr_by_mpidr(mpidr, RAS_MUX_CORE_0_GENERAL_ENABLE);
	val = mmio_read_64(addr);

	/* FHI is routed to self only. ERI is broadcasted. */
	val |= BIT_FHI_INT_EN_REQ_SELF | BIT_ERI_INT_EN_REQ_SELF |
		BIT_ERI_CLUSTER_CLOCKS_INT | BIT_ERI_UCF_GIC_INT;

	mmio_write_64(addr, val);
}

static void configure_global_ras_mux(void)
{
	/* enable GIC interrupts to RAS MUX */
	uint64_t val = NFAULTIRQ_EN | NERRIRQ_EN;
	uint64_t addr = UCF_UCH_IH_RAS_MUX + RAS_MUX_GIC_RAS_INTERRUPT_CTLR;
	mmio_write_64(addr, val);

	/* enable FHI and ERI from ARM Poseidon to RAS MUX */
	int ret = mmap_add_dynamic_region(PSNG_CLUSTER_MISC_RAS_BASE,
				PSNG_CLUSTER_MISC_RAS_BASE,
				PAGE_SIZE, MT_DEVICE | MT_RW | MT_SECURE);
	assert(ret == 0);
	addr = PSNG_CLUSTER_MISC_RAS_BASE + CLUSTER_MISC_RAS_INTERRUPT_CTRL;
	val = NFAULTIRQ_EN | NERRIRQ_EN;
	mmio_write_64(addr, val);
	ret = mmap_remove_dynamic_region(PSNG_CLUSTER_MISC_RAS_BASE, PAGE_SIZE);
	assert(ret == 0);
}

static void configure_one_ras_record(struct err_record_info *err_info)
{
	int ret;
	uint32_t die;
	uint64_t err_fr;
	uint64_t error_bitmap;
	uint64_t err_ctlr = 0ULL;
	uint64_t base = err_info->memmap.base_addr;
	struct ras_aux_data *aux = (struct ras_aux_data *)err_info->aux_data;

	if (aux == NULL) {
		/* tegra264_cluster_misc_ras_records contains holes */
		return;
	}

	assert(base < PLAT_PHY_ADDR_SPACE_SIZE);

	/* skip over records for remote socket if there is only 1 socket */
	if ((t264_get_socket_count() == 1U) &&
	    (base > TEGRA_REMOTE_CHIP_MEM_OFFSET(1U))) {
		return;
	}

	if (aux->fs_check != NULL) {
		if (base > TEGRA_REMOTE_CHIP_MEM_OFFSET(1U)) {
			die = 1;
		} else {
			die = 0;
		}
		aux->is_present = aux->fs_check(die, aux->instance);
		if (aux->is_present == false) {
			INFO("init skipping over %s\n", aux->name);
			return;
		}
	}

	/* map the aperture */
	ret = mmap_add_dynamic_region(base, base,
			PAGE_SIZE, MT_DEVICE | MT_RW | MT_SECURE);
	assert(ret == 0);

	err_fr  = mmio_read_64(base + ERR_FR(0));

	error_bitmap = get_error_type_bitmap(
		err_info->aux_data, RAS_ERROR_UNCORR);
	if ((error_bitmap & err_fr) != 0UL) {
		ERR_CTLR_ENABLE_FIELD(err_ctlr, UI);
	}
	err_ctlr |= error_bitmap;

	/* fault handling interrupt for corrected errors enable */
	error_bitmap = get_error_type_bitmap(
		err_info->aux_data, RAS_ERROR_CORR);
	if ((error_bitmap & err_fr) != 0UL) {
		ERR_CTLR_ENABLE_FIELD(err_ctlr, CFI);
	}
	err_ctlr |= error_bitmap;

	/* fault logging and reporting for deferred errors enable */
	error_bitmap = get_error_type_bitmap(
		err_info->aux_data, RAS_ERROR_DEFERRED);
	err_ctlr |= error_bitmap;

	/* enable error reporting and logging */
	ERR_CTLR_ENABLE_FIELD(err_ctlr, ED);
	mmio_write_64(base + ERR_CTLR(0), err_ctlr);

	mmap_remove_dynamic_region(base, PAGE_SIZE);
}

#define BIT_GLOBAL_UCF_DEFERRED			BIT(12)
#define BIT_GLOBAL_UCF_UNCORR			BIT(11)
#define BIT_GLOBAL_CLUSTER_CLKS_UNCORR		BIT(10)
#define BIT_GLOBAL_CORE_DOMAIN_UNCORR		BIT(9)
#define BIT_GLOBAL_UCF_CORR			BIT(8)
#define BIT_GLOBAL_CLUSTER_CLKS_CORR		BIT(7)
#define BIT_GLOBAL_CORE_DOMAIN_CORR		BIT(6)
#define BIT_GLOBAL_REMOTE_SOCKET		BIT(5)
#define BIT_GLOBAL_HOME_SOCKET			BIT(4)
#define BIT_GLOBAL_UCF_ERI_GIC			BIT(3)
#define BIT_GLOBAL_UCF_FHI_GIC			BIT(2)
#define BIT_GLOBAL_CLUSTER_CLKS_ERI_GIC		BIT(1)
#define BIT_GLOBAL_CLUSTER_CLKS_FHI_GIC		BIT(0)

#define RAS_ERROR_CORE_DETECTED	(BIT_GLOBAL_CORE_DOMAIN_UNCORR | \
				BIT_GLOBAL_CORE_DOMAIN_CORR)
#define RAS_ERROR_UCF_DETECTED	(BIT_GLOBAL_UCF_DEFERRED | \
				BIT_GLOBAL_UCF_UNCORR | \
				BIT_GLOBAL_UCF_CORR | \
				BIT_GLOBAL_UCF_ERI_GIC | \
				BIT_GLOBAL_UCF_FHI_GIC)
#define RAS_ERROR_CLUSTER_CLKS_DETECTED ( \
				BIT_GLOBAL_CLUSTER_CLKS_UNCORR | \
				BIT_GLOBAL_CLUSTER_CLKS_CORR | \
				BIT_GLOBAL_CLUSTER_CLKS_ERI_GIC | \
				BIT_GLOBAL_CLUSTER_CLKS_FHI_GIC)

/* Clear the specified interrupt status in the per core interrupt status reg */
static void tegra264_clear_core_intsts(uint32_t die, uint32_t cluster,
				       uint64_t mask)
{
	uint64_t addr;
	assert(die < (uint32_t)PLATFORM_SOCKET_COUNT);
	assert(cluster < (uint32_t)PLATFORM_CLUSTER_COUNT);
	addr = ras_mux_addr_by_cluster(die, cluster, RAS_MUX_CORE_0_INTSTSCLR);
	mmio_write_64(addr, mask);
}

static void tegra264_clear_self_intsts(uint32_t die, uint32_t cluster,
				       bool uncorr)
{
	if (uncorr) {
		tegra264_clear_core_intsts(die, cluster, BIT_ERI_INT_EN_REQ_SELF);
	} else {
		tegra264_clear_core_intsts(die, cluster, BIT_FHI_INT_EN_REQ_SELF);
	}
}

static void tegra264_handle_core_errors(const struct err_handler_data *err_data)
{
	int32_t err_idx;

	uint64_t mpidr = read_mpidr();
	uint32_t die = (uint32_t)MPIDR_AFFLVL3_VAL(mpidr);
	uint32_t cluster = (uint32_t)MPIDR_AFFLVL2_VAL(mpidr);
	int32_t core_pos = plat_core_pos_by_mpidr(mpidr);
	assert(core_pos >= 0);
	uint32_t cpu = (uint32_t)core_pos;

	struct err_record_info *err_info;

	/* verify the interrupt status bit for this core is set */
	uint64_t addr = ras_mux_addr_by_cluster(die, cluster, RAS_MUX_CORE_0_INTSTS);
	const uint64_t core_intsts = mmio_read_64(addr);

	if (((core_intsts & BIT_ERI_INT_EN_REQ_SELF) != 0U) ||
	    ((core_intsts & BIT_FHI_INT_EN_REQ_SELF) != 0U)) {
		const uint64_t eri = mmio_read_64(UCF_UCH_IH_RAS_MUX +
					RAS_MUX_GLOBAL_ERI_INTSTS);
		const uint64_t fhi = mmio_read_64(UCF_UCH_IH_RAS_MUX +
					RAS_MUX_GLOBAL_FHI_INTSTS);
		assert(fhi != 0U || eri != 0U);
		err_info = &tegra264_poseidon_ras_records[0U];
		if (err_info->probe(err_info, &err_idx) != 0) {
			int32_t ret = err_info->handler(err_info, err_idx,
							err_data);
			/* handler clears first seen err, check for UE */
			tegra264_clear_self_intsts(die, cluster,
						(ret == -ENOTRECOVERABLE));
		} else {
			err_info = &tegra264_cluster_misc_ras_records[cpu];
			if ((err_info->probe != NULL) &&
			    (err_info->probe(err_info, &err_idx) != 0)) {
				int32_t ret = err_info->handler(err_info,
							err_idx, err_data);
				/* handler clears first seen err, check for UE */
				tegra264_clear_self_intsts(die, cluster,
						(ret == -ENOTRECOVERABLE));
			}
		}
	} else if ((core_intsts & BIT_ERI_INT_EN_REQ_OTHERS) != 0) {
		/*
		 * global status is 0 which means the error has been handled,
		 * check the per core error status and clear it. No need to
		 * check for FHI here as it is only routed to self.
		 */
		tegra264_clear_core_intsts(die, cluster, BIT_ERI_INT_EN_REQ_OTHERS);
	} else {
		; /* do nothing */
	}
}

static void tegra264_handle_cluster_clks_errors(const struct
						err_handler_data *err_data)
{
	uint32_t i;
	int32_t ret;
	int32_t err_idx;
	struct err_record_info *err_info;

	uint64_t mpidr = read_mpidr();
	uint32_t die = (uint32_t)MPIDR_AFFLVL3_VAL(mpidr);
	uint32_t cluster = (uint32_t)MPIDR_AFFLVL2_VAL(mpidr);

	uint64_t val = mmio_read_64(UCF_UCH_IH_RAS_MUX +
				    RAS_MUX_GLOBAL_MISC_INTSTS);
	if ((val & RAS_ERROR_CLUSTER_CLKS_DETECTED) != 0U) {
		for_each_err(i, err_info, tegra264_cluster_clks_ras_records) {
			assert(err_info->probe != NULL);
			assert(err_info->handler != NULL);

			if (err_info->probe(err_info, &err_idx) == 0) {
				continue;
			}

			ret = err_info->handler(err_info, err_idx, err_data);
			if (ret != 0) {
				/* cluster clocks has only UE errors */
				tegra264_clear_core_intsts(die, cluster,
					BIT_ERI_CLUSTER_CLOCKS_INT);
				break;
			}
		}
	} else {
		/*
		 * global status is 0 which means the error has been handled,
		 * check the per core error status and clear it.
		 */
		uint64_t addr = ras_mux_addr_by_cluster(die, cluster,
							RAS_MUX_CORE_0_INTSTS);
		val = mmio_read_64(addr);
		if (val & (BIT_FHI_CLUSTER_CLOCKS_INT | BIT_ERI_CLUSTER_CLOCKS_INT)) {
			tegra264_clear_core_intsts(die, cluster,
				 BIT_ERI_CLUSTER_CLOCKS_INT);
		}
	}

}

static void tegra264_handle_gic_fmu_errors(const struct err_handler_data *err_data)
{
#if GIC700_FMU_RAS_HANDLING
	struct err_record_info *err_info = &tegra264_gicfainlight_ras_record;
	int32_t err_idx;

	uint64_t mpidr = read_mpidr();
	uint32_t die = (uint32_t)MPIDR_AFFLVL3_VAL(mpidr);
	uint32_t cluster = (uint32_t)MPIDR_AFFLVL2_VAL(mpidr);

	if ((tegra_platform_is_silicon() || tegra_platform_is_fpga())
	    && (err_info->probe(err_info, &err_idx) != 0U)) {
		int32_t ret = err_info->handler(err_info, err_idx, err_data);
		tegra264_clear_self_intsts(die, cluster,
					(ret == -ENOTRECOVERABLE));
	}
#endif
}

static void tegra264_handle_ucf_errors(const struct err_handler_data *err_data)
{
	uint32_t i;
	int32_t ret;
	int32_t err_idx;
	struct err_record_info *err_info;

	uint64_t mpidr = read_mpidr();
	uint32_t die = (uint32_t)MPIDR_AFFLVL3_VAL(mpidr);
	uint32_t cluster = (uint32_t)MPIDR_AFFLVL2_VAL(mpidr);

	for_each_err_record_info(i, err_info) {
		assert(err_info->probe != NULL);
		assert(err_info->handler != NULL);
		if (err_info->probe(err_info, &err_idx) == 0) {
			continue;
		}

		/* handler clears first seen error, check for UE */
		ret = err_info->handler(err_info, err_idx, err_data);
		uint64_t mask = (ret == -ENOTRECOVERABLE) ?
				BIT_ERI_UCF_GIC_INT : BIT_FHI_UCF_GIC_INT;
		tegra264_clear_core_intsts(die, cluster, mask);
	}
}

static void tegra264_check_ucf_errors(const struct err_handler_data *err_data)
{
	uint64_t mpidr = read_mpidr();
	uint32_t die = (uint32_t)MPIDR_AFFLVL3_VAL(mpidr);
	uint32_t cluster = (uint32_t)MPIDR_AFFLVL2_VAL(mpidr);

	/* read the global mux after grabbing the lock */
	uint64_t addr = UCF_UCH_IH_RAS_MUX + RAS_MUX_GLOBAL_MISC_INTSTS;
	uint64_t val = mmio_read_64(addr);

	if ((val & RAS_ERROR_UCF_DETECTED) != 0U) {
		tegra264_handle_gic_fmu_errors(err_data);
		tegra264_handle_ucf_errors(err_data);
	} else {
		/*
		 * global status is 0 which means the error has been handled,
		 * check the per core error status and clear it.
		 */
		uint64_t per_core_addr = ras_mux_addr_by_cluster(die, cluster,
							RAS_MUX_CORE_0_INTSTS);
		val = mmio_read_64(per_core_addr);
		if ((val & (BIT_FHI_UCF_GIC_INT | BIT_ERI_UCF_GIC_INT)) != 0U) {
			tegra264_clear_core_intsts(die, cluster,
				(BIT_FHI_UCF_GIC_INT | BIT_ERI_UCF_GIC_INT));
		}
	}
}

bool tegra264_ras_is_irq_from_smmu(uint32_t intr_raw)
{
	bool ret = false;

	if ((intr_raw == TEGRA264_RAS_SPI_SMMU0) ||
		(intr_raw == TEGRA264_RAS_SPI_SMMU1) ||
		(intr_raw == TEGRA264_RAS_SPI_SMMU2) ||
		(intr_raw == TEGRA264_RAS_SPI_SMMU3) ||
		(intr_raw == TEGRA264_RAS_SPI_SMMU4)) {
		ret = true;
	}

	return ret;
}

static void tegra264_handle_smmu_error(const struct err_handler_data *err_data)
{
	uint32_t i, status, serr, ierr;
	int32_t ret;
	struct smmu_ras_error_records records[TEGRA264_SMMU_COUNT] = {
		{"ISO", TEGRA_SMMU0_BASE, TEGRA264_RAS_SPI_SMMU0},
		{"NISO NSR" , TEGRA_SMMU1_BASE, TEGRA264_RAS_SPI_SMMU1},
		{"GPU", TEGRA_SMMU2_BASE, TEGRA264_RAS_SPI_SMMU2},
		{"DISP_ISO", TEGRA_SMMU3_BASE, TEGRA264_RAS_SPI_SMMU3},
		{"NISO SR", TEGRA_SMMU4_BASE, TEGRA264_RAS_SPI_SMMU4},
	};

	/* find the SMMU ras record corresponding to the interrupt received */
	for (i = 0U; i < TEGRA264_SMMU_COUNT; i++) {
		if (records[i].interrupt == err_data->interrupt) {

			ret = mmap_add_dynamic_region(records[i].base + TCU_OFFSET,
                	        records[i].base + TCU_OFFSET,
                        	PAGE_SIZE, MT_DEVICE | MT_RW | MT_SECURE);
			assert(ret == 0);

        		status = mmio_read_32(records[i].base + TCU_ERRSTATUS_LO);
			assert(ERR_STATUS_GET_FIELD(status, V) == 1U);

		        ERROR("******** %s *************\n", __func__);
	        	if (ERR_STATUS_GET_FIELD(status, CE) != 0U) {
        	        	serr = ERR_STATUS_GET_FIELD(status, SERR);
	                	assert(((serr == TCU_TAG_CORRUPTED) || (serr == TCU_DATA_CORRUPTED)));
		                ierr = ERR_STATUS_GET_FIELD(status, IERR);
        		        assert(ierr < ARRAY_SIZE(smmu_ierr_str));
                		ERROR("RAS corrected Error in SMMU%u, %s %s\n", i,
                        		smmu_ierr_str[ierr],
	                        	serr == TCU_TAG_CORRUPTED ? "TCU tag corrupted" :
                                                "TCU data corrupted");
		                /* clear the error record */
        		        ERR_STATUS_SET_FIELD(status, CE, 3U);
                		ERR_STATUS_SET_FIELD(status, V, 1U);
		                ERR_STATUS_SET_FIELD(status, OF, 1U);
        		        mmio_write_32(records[i].base + TCU_ERRSTATUS_LO, status);

			#if RAS_ERROR_INJECTION
                		/* clear ERRGEN register */
	                	mmio_write_64(records[i].base + TCU_ERRGEN_LO, 0U);
			#endif

       			} else {
		                /* SERR == 0 when CE == 0 */
		                assert(ERR_STATUS_GET_FIELD(status, SERR) == 0U);
			}

		        ret = mmap_remove_dynamic_region(records[i].base + TCU_OFFSET, PAGE_SIZE);
			assert(ret == 0);

		}
	}
}

int tegra264_ras_handler(uint32_t irq_num)
{
	const struct err_handler_data err_data = {
		.version = ERR_HANDLER_VERSION,
		.interrupt = irq_num,
		.cookie = NULL,
		.handle = NULL,
	};

	bakery_lock_get(&tegra264_ras_lock);

	if (tegra264_ras_is_irq_from_smmu(irq_num)) {
		tegra264_handle_smmu_error(&err_data);
	} else {
		tegra264_handle_core_errors(&err_data);
		tegra264_handle_cluster_clks_errors(&err_data);
		tegra264_check_ucf_errors(&err_data);
	}

	bakery_lock_release(&tegra264_ras_lock);

#if !(RAS_ERROR_INJECTION)
	/* halt the system for uncorrectable error */
	if (system_is_not_recoverable) {
		ERROR("Powering off cores\n");
		/* Power off the system */
		plat_halt_system();
	}
#endif

	return 0;
}

/*
 * This function is used to check if the error is from PCIe poison SERR
 *
 * If the error is from PCIe poison SERR, the function will return true
 * otherwise, the function will return false
 */
static bool is_pcie_poison_serr(void)
{
	bool ret_val = false;
	uint32_t ret;
	uint32_t ierr, status_v;
	uint64_t base = UCF_UCH_IOB_RAS_BASE;
	uint64_t status;

	/* Add the dynamic region to the memory map */
	ret = mmap_add_dynamic_region(base, base,
				PAGE_SIZE, MT_DEVICE | MT_RW | MT_SECURE);
	assert(ret == 0);

	/* Read the error status register */
	status = ser_get_status(base, 0U);
	ierr = (uint32_t)ERR_STATUS_GET_FIELD(status, IERR);
	status_v = (uint32_t)ERR_STATUS_GET_FIELD(status, V);

	/* Remove the dynamic region from the memory map */
	ret = mmap_remove_dynamic_region(base, PAGE_SIZE);
	assert(ret == 0);

	/*
	 * Check if the error is from internal memory and IOB ERRSTATUS.V is set
	 */
	if ((ierr == IERR_DATA_FROM_INTERNAL_MEM) &&
			(status_v != 0U))
	{
		INFO("SERR identified as PCIe poison deferred error - handled and recovered.\n");
		INFO("Please ignore the following RAS Error report related to the DE.\n");
		ret_val = true;
	}

	return ret_val;
}

/*
 * This function is used to handle the PCIe poison SERR error
 * and return 1 if the error is from PCIe poison SERR
 * and 0 otherwise
 */
uint32_t handle_pcie_poison_error(void)
{
	uint32_t ret = 1;
	uint64_t base = UCF_UCH_IOB_RAS_BASE;
	struct ras_aux_data *aux = &uch_iob_aux_data;

	/* Get the lock to prevent race condition */
	bakery_lock_get(&tegra264_ras_lock);

	/* Clear the PCIe poison SERR error records */
	if (is_pcie_poison_serr()) {
		ret = 0U;
		clear_memmap_ras_error_records(base, aux);
	}

	/* Release the lock */
	bakery_lock_release(&tegra264_ras_lock);

	return ret;
}

void tegra264_core_ras_enable(void)
{
	uint32_t i;
	uint32_t num_err_records;
	uint64_t err_ctlr = 0ULL;

	/*
	 * enable fault handling interrupt for corrected errors
	 * enable error recovery interrupt for uncorrected errors
	 * enable error detection and correction
	 */
	ERR_CTLR_ENABLE_FIELD(err_ctlr, ED);
	ERR_CTLR_ENABLE_FIELD(err_ctlr, UI);
	ERR_CTLR_ENABLE_FIELD(err_ctlr, CFI);

	/*
	 * read the highest index of error records
	 *
	 * for Poseidon core, there is only 1 error record
	 */
	num_err_records = read_erridr_el1();
	if (tegra_platform_is_fpga()) {
		assert(num_err_records == 1U);
	}

	for (i = 0U; i < num_err_records; i++) {
		ser_sys_select_record(i);
		write_erxctlr_el1(err_ctlr);
	}
}

static void configure_smmu_ras(void)
{
	int ret;
	uint32_t i;
	uint64_t base[TEGRA264_SMMU_COUNT] = {
		TEGRA_SMMU0_BASE,
		TEGRA_SMMU1_BASE,
		TEGRA_SMMU2_BASE,
		TEGRA_SMMU3_BASE,
		TEGRA_SMMU4_BASE,
	};

	uint64_t base_addr_limit[TEGRA264_SMMU_COUNT] = {
		TEGRA_SMMU0_BASE + TEGRA_SMMU_APERTURE_SIZE_LIMIT,
		TEGRA_SMMU1_BASE + TEGRA_SMMU_APERTURE_SIZE_LIMIT,
		TEGRA_SMMU2_BASE + TEGRA_SMMU_APERTURE_SIZE_LIMIT,
		TEGRA_SMMU3_BASE + TEGRA_SMMU_APERTURE_SIZE_LIMIT,
		TEGRA_SMMU4_BASE + TEGRA_SMMU_APERTURE_SIZE_LIMIT,
	};


	/* Enable Fault handling */
	for (i = 0U; i < TEGRA264_SMMU_COUNT; i++) {
		if ((i == 1) && !tegra_chipid_is_t264()) {
			continue;
		}

		assert(base_addr_limit[i] >= base[i]);
		assert((base_addr_limit[i] - base[i]) >= TCU_OFFSET);
		ret = mmap_add_dynamic_region(base[i] + TCU_OFFSET, base[i] + TCU_OFFSET,
			PAGE_SIZE, MT_DEVICE | MT_RW | MT_SECURE);
		assert(ret == 0);

		assert((base_addr_limit[i] - base[i]) >= TCU_ERRCTLR_LO);
		mmio_write_64(base[i] + TCU_ERRCTLR_LO, TCU_ERRCTLR_FHI_EN);

		ret = mmap_remove_dynamic_region(base[i] + TCU_OFFSET, PAGE_SIZE);
		assert(ret == 0);
	}
}

#define FMU_BLK_COMMON_RAS_RECORDS \
		(BIT(FMU_BLK_GICD_NON_CRITICAL) | \
		 BIT(FMU_BLK_GICD_CRITICAL) | \
		 BIT(FMU_BLK_SPICOL_NON_CRITICAL) | \
		 BIT(FMU_BLK_SPICOL_CRITICAL) | \
		 BIT(FMU_BLK_ITS_NON_CRITICAL) | \
		 BIT(FMU_BLK_ITS_CRITICAL) | \
		 BIT(FMU_BLK_FMU_NON_CRITICAL) | \
		 BIT(FMU_BLK_FMU_CRITICAL))

#define FMU_BLK_PER_CORE_RAS_RECORDS \
		(BIT(FMU_BLK_GCI_NON_CRITICAL) | BIT(FMU_BLK_GCI_CRITICAL))

/* EL2 physical timer interrupt ID */
#define CNTHPIRQ				U(26)

/* virtual timer interrupt ID */
#define CNTVIRQ					U(27)

/* platform defined, revealed by reading GICR_CFGID1 */
#define PPIS_PER_PROCESSOR			U(32)
#define NUM_CPUS_PER_GCI_BLOCK			U(4)

/* calculate PPI wire number (count linearly across all PEs in a GCI block) */
#define gic_fmu_gci_intid(pe, ppi)		\
	(((pe) * PPIS_PER_PROCESSOR) + ((ppi) - MIN_PPI_ID))

void tegra264_enable_per_core_ras(uint64_t mpidr)
{
#if GIC700_FMU_RAS_HANDLING
	uint32_t cluster = (uint32_t)MPIDR_AFFLVL2_VAL(mpidr);
	uint32_t gci_block = cluster / NUM_CPUS_PER_GCI_BLOCK;
	uint32_t gci_pe = cluster % NUM_CPUS_PER_GCI_BLOCK;

	/* GCI records of GIC FMU are powered up along with GICR of the cores */
	if (tegra_platform_is_silicon() || tegra_platform_is_fpga()) {
		gic700_fainlight_fmu_init(TEGRA_GICFMU_BASE, FMU_BLK_PER_CORE_RAS_RECORDS,
			BIT(gci_block), true, true);

		/* Workaround for timer interrupt critical errors */
		gic700_fmu_disable_ppi_protection(TEGRA_GICFMU_BASE, gci_block,
			gic_fmu_gci_intid(gci_pe, CNTHPIRQ));
		gic700_fmu_disable_ppi_protection(TEGRA_GICFMU_BASE, gci_block,
			gic_fmu_gci_intid(gci_pe, CNTVIRQ));
	}
#endif

	enable_per_core_ras_mux(mpidr);
}

void tegra264_disable_per_core_ras(uint64_t mpidr)
{
	disable_per_core_ras_mux(mpidr);
}

void tegra264_ras_init_common(void)
{
	uint32_t i;
	uint32_t num_err_records;
	uint64_t addr, val;

	num_err_records = ARRAY_SIZE(tegra264_noncore_ras_records);
	for (i = 0U; i < num_err_records; i++) {
		configure_one_ras_record(&tegra264_noncore_ras_records[i]);
	}

#if GIC700_FMU_RAS_HANDLING
	if (tegra_platform_is_silicon() || tegra_platform_is_fpga()) {
		/*
		 * WAR to clear the FMU errors in error record 4,
		 * which is for SPI collator critical errors.
		 */
		gic700_fainlight_fmu_clear_spi_collator_errors(TEGRA_GICFMU_BASE);

		/* configure GIC FMU */
		gic700_fainlight_fmu_init(TEGRA_GICFMU_BASE, FMU_BLK_COMMON_RAS_RECORDS,
			UINT64_MAX, true, true);
	}
#endif

	num_err_records = ARRAY_SIZE(tegra264_cluster_clks_ras_records);
	for (i = 0U; i < num_err_records; i++) {
		configure_one_ras_record(&tegra264_cluster_clks_ras_records[i]);
	}

	num_err_records = ARRAY_SIZE(tegra264_cluster_misc_ras_records);
	/* configure the cluster misc RAS nodes for all clusters */
	for (i = 0U; i < num_err_records; i++) {
		configure_one_ras_record(&tegra264_cluster_misc_ras_records[i]);
	}

	/*
	 * tegra264_ras_init_common is called only for cold and warmboot, so
	 * the current core is BSP core. The RAS MUX for this core needs to be
	 * configured just like all other secondary cores.
	 */
	tegra264_enable_per_core_ras(read_mpidr_el1());

	/*
	 * By default, FHI for UCF and cluster clocks are assigned to boot
	 * core. This shall not be done for any secondary cores.
	 */
	addr = ras_mux_addr_by_mpidr(read_mpidr_el1(),
				     RAS_MUX_CORE_0_GENERAL_ENABLE);
	val = mmio_read_64(addr);
	val |= (BIT_FHI_UCF_GIC_INT | BIT_FHI_CLUSTER_CLOCKS_INT);
	mmio_write_64(addr, val);

	configure_global_ras_mux();

	configure_smmu_ras();

	if (tegra_chipid_is_t264()) {
		/* ToDo: Enable cross socket RAS once Super Thor support is enabled */
		mmio_write_64(UCF_UCH_IH_RAS_MUX + RAS_MUX_CROSS_SOCKET_ERROR, 0U);
	}
}

#if RAS_ERROR_INJECTION
#define ERR_MISC0_CEC_SHIFT		U(32)
#define ERR_MISC0_CEC_VALUE		ULL(0x7F7F)

static bool tegra264_ras_is_floorswept(uintptr_t base)
{
	uint32_t i;
	struct err_record_info *err_info;
	struct ras_aux_data *aux;
	uint32_t socket = MPIDR_AFFLVL3_VAL(read_mpidr_el1());

	VERBOSE("%s: base=0x%lx\n", __func__, base);

	for_each_err(i, err_info, tegra264_cluster_misc_ras_records) {
		if ((err_info->access == ERR_ACCESS_MEMMAP) &&
		    (err_info->memmap.base_addr == base)) {
			aux = err_info->aux_data;
			if (aux->fs_check != NULL) {
				return !aux->fs_check(socket, aux->instance);
			} else {
				return false;
			}
		}
	}

	for_each_err(i, err_info, tegra264_cluster_clks_ras_records) {
		if ((err_info->access == ERR_ACCESS_MEMMAP) &&
		    (err_info->memmap.base_addr == base)) {
			aux = err_info->aux_data;
			if (aux->fs_check != NULL) {
				return !aux->fs_check(socket, aux->instance);
			} else {
				return false;
			}
		}
	}

	for_each_err_record_info(i, err_info) {
		if ((err_info->access == ERR_ACCESS_MEMMAP) &&
		    (err_info->memmap.base_addr == base)) {
			aux = err_info->aux_data;
			if (aux->fs_check != NULL) {
				return !aux->fs_check(socket, aux->instance);
			} else {
				return false;
			}
		}
	}

	ERROR("%s: base=0x%lx is not found in the error records\n",
		__func__, base);
	return true;
}

/*
 * Return value:
 * 1: One error is successfully injected
 * 0: No error injected (due to floorswept node)
 * < 0: Error
 */
int32_t tegra264_ras_inject_fault(uint64_t arg1, uint64_t arg2, uint64_t arg3)
{
	int ret;
	uint64_t errctlr, pfgf, err_ctlr, val;
	uint64_t base, pfgcdn, pfgctl, erx0misc;

	INFO("%s: base=0x%lx, pfgcdn/erxmisc0=0x%lx, pfgctl=0x%lx\n", __func__, arg1, arg2, arg3);

	/* Check if sysreg error injection */
	if ((arg1 == 0x0) && ((arg2 & 0xF) != 0)) {
		erx0misc = (arg2 & 0xF);
		pfgctl = arg3;

		/* sysreg error injection request */
		write_erxmisc0_el1(erx0misc);
		write_erxpfgcdn_el1(1UL);
		VERBOSE("writing 1 to erxpfgcdn_el1\n");
		val = read_erxpfgctl_el1();
		val |= pfgctl;
		write_erxpfgctl_el1(val);
		VERBOSE("writing 0x%lx to erxpfgctl_el1\n", val);

		return 1;

	} else { /* memmap error injection */
		base = arg1;
		pfgcdn = arg2;
		pfgctl = arg3;

		if (tegra264_ras_is_floorswept(base)) {
			INFO("%s: base=0x%lx is floorswept, skipping error injection\n",
				__func__, base);

			/*
			 * trigger SDEI event manually
			 * since RAS handler is not called
			 */
			ret = sdei_dispatch_event((int)TEGRA_SDEI_EP_EVENT_0);
			assert(ret == 0);

			return 0;
		}

		ret = mmap_add_dynamic_region(base, base,
                                PAGE_SIZE, MT_DEVICE | MT_RW | MT_SECURE);
		assert(ret == 0);
		/* Read feature reg */
		pfgf = mmio_read_64(base + ERR_PFGF(0));
		VERBOSE("pfgf=0x%lx\n", pfgf);

		/* Read err_ctlr to see if interrupts are enabled */
		err_ctlr = mmio_read_64(base + ERR_CTLR(0));
		VERBOSE("err_ctlr to check inerrupts are enable = 0x%lx\n", err_ctlr);

		/* Set ERR<n>MISC0.CEC bits injecting CE errors */
		val = mmio_read_64(base + ERR_MISC0(0));
		val |= (ERR_MISC0_CEC_VALUE << ERR_MISC0_CEC_SHIFT);
		mmio_write_64(base + ERR_MISC0(0), val);

		errctlr = mmio_read_64(base + ERR_PFGCTL(0));
		errctlr |= pfgctl;
		VERBOSE("update pdfcdn=0x%lx pfgctl=0x%lx registers\n", pfgcdn, pfgctl);
		mmio_write_64(base + ERR_PFGCDN(0), pfgcdn);
		mmio_write_64(base + ERR_PFGCTL(0), pfgctl);
		VERBOSE("done\n");
		mmap_remove_dynamic_region(base, PAGE_SIZE);

		return 1;
	}
}
#endif /* RAS_ERROR_INJECTION */

#endif /* RAS_EXTENSION */
