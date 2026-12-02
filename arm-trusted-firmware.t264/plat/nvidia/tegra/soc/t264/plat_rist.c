/*
 * Copyright (c) 2024, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch.h>
#include <arch_helpers.h>
#include <common/fdt_wrappers.h>
#include <lib/el3_runtime/context_mgmt.h>
#include <lib/libfdt/libfdt.h>
#include <errno.h>
#include <plat/common/platform.h>
#include <rist_ctrl.h>
#include <tegra264_private.h>

/*
 * Top level Runtime IST unit which contains the implementations for all the
 * external interfaces and Runtime IST SW scheduler.
 */
static plat_rist_params_t plat_rist_params;

/**
 * @brief Return RIST platform params
 */
plat_rist_params_t *plat_rist_get_params(void)
{
	return &plat_rist_params;
}

static void plat_rist_parse_tid_table(const void *fdt, int offset,
				      uint32_t socket)
{
	if (socket < PLATFORM_SOCKET_COUNT) {
		uint64_t val;
		int ret = fdt_read_uint64(fdt, offset, "tid-table-addr", &val);
		plat_rist_params.tid_table_addr[socket] = (ret == 0) ? val :
								ULL(0XBAADBAAD);
	}
}

static void plat_rist_parse_debug_mode_props(const void *fdt, int offset)
{
	uint32_t val = 0U;
	(void)fdt_read_uint32(fdt, offset, "use_engg_key", &val);
	plat_rist_params.use_engg_key = (val == 1U) ? true : false;

	val = 0;
	(void)fdt_read_uint32(fdt, offset, "bca_disable", &val);
	plat_rist_params.bca_disable = (val == 1U) ? true : false;

	val = 0;
	(void)fdt_read_uint32(fdt, offset, "results_wb_enb", &val);
	plat_rist_params.results_wb_enb = (val == 1U) ? true : false;

	val = 0;
	(void)fdt_read_uint32(fdt, offset, "allow_clk_switch", &val);
	plat_rist_params.allow_clk_switch = (val == 1U) ? true : false;

	val = 0;
	(void)fdt_read_uint32(fdt, offset, "intr_mask",
			&plat_rist_params.intr_mask);
	(void)fdt_read_uint32(fdt, offset, "odc_err_mask_enb",
			&plat_rist_params.odc_err_mask_enb);
	(void)fdt_read_uint32(fdt, offset, "ecc_err_mask_enb",
			&plat_rist_params.ecc_err_mask_enb);
	(void)fdt_read_uint32(fdt, offset, "bresp_err_mask_enb",
			&plat_rist_params.bresp_err_mask_enb);
	(void)fdt_read_uint32(fdt, offset, "rresp_err_mask_enb",
			&plat_rist_params.rresp_err_mask_enb);
	(void)fdt_read_uint32(fdt, offset, "dma_ft_err_mask_enb",
			&plat_rist_params.dma_ft_err_mask_enb);
	(void)fdt_read_uint32(fdt, offset, "plm3_timer_stop",
			&plat_rist_params.plm3_timer_stop);
}

/**
 * @brief Parse the manifest for RIST related properties
 */
void plat_rist_manifest_parse(const void *fdt, int offset,
				     const char *name)
{
	if (strncmp(name, "die@0", strlen("die@0")) == 0) {
		plat_rist_parse_tid_table(fdt, offset, 0);
	} else if (strncmp(name, "die@1", strlen("die@1")) == 0) {
		plat_rist_parse_tid_table(fdt, offset, 1);
	} else if (strncmp(name, "rist", strlen("rist")) == 0) {
		const uint32_t prod = mmio_read_32(TEGRA_FUSE_BASE +
						OPT_PRODUCTION) & BIT(0);
		if (prod == 0U) {
			plat_rist_parse_debug_mode_props(fdt, offset);
			plat_rist_params.debug_mode = true;
		} else  {
			plat_rist_params.debug_mode = false;
		}
	}
}

/**
 * @brief Fuse check to see if RIST is enabled on the platform
 *
 * @return true if present, false otherwise
 */
static bool plat_rist_is_present(void)
{
	const uint32_t perm_disabled = mmio_read_32(TEGRA_FUSE_BASE +
					OPT_RIST_PERMANENT_DISABLE) & BIT(0);
	const uint32_t infield_disabled = mmio_read_32(TEGRA_FUSE_BASE +
					OPT_RIST_INFIELD_DISABLE) & BIT(0);

	return ((perm_disabled == 0) && (infield_disabled == 0));
}

/**
 * @brief setup event buffer map
 *
 * @param [in]	evt_buff	Pointer to event buffer
 */
static void plat_rist_evt_buff_init(uint64_t evt_buff, uint32_t socket)
{
	int32_t ret = 0;

	if (evt_buff != 0) {
		ret = mmap_add_dynamic_region(evt_buff, evt_buff,
				PAGE_SIZE,
				MT_DEVICE | MT_RW | MT_SECURE);
		if (ret == 0) {
			VERBOSE("evt_buff:0x%lx\n", evt_buff);
			plat_rist_params.event_buffer[socket] = evt_buff;
		} else {
			WARN("RIST: Missing event buffer, events wont be logged\n");
		}
	} else {
		WARN("RIST: Missing event buffer, events wont be logged\n");
	}
}

/**
 * @brief Perform one time HW setup of the RIST controllers
 *
 * This function checks to make sure if the platform supports RIST and goes on
 * to initialize the controllers. It gets invoked upon receiving the
 * TEGRA_SIP_RIST_SETUP SMC.
 *
 * @param [in] tvt_addr	Test Vector Table base address aligned to 4K boundary
 * @param [in] tvt_size Test Vector Table size
 * @param [in] evt_buff Address of a buffer for holding profiling data
 * @param [in] flags	Optional flags to control/tune RIST modes
 */
int32_t plat_rist_setup(uint64_t tvt_addr, uint64_t tvt_size,
			uint64_t evt_buff, uint64_t flags)
{
	int32_t ret = 0;

	/* perform fuse and security checks */
	if (plat_rist_is_present()) {
		const u_register_t mpidr = read_mpidr();
		const uint32_t socket = MPIDR_AFFLVL3_VAL(mpidr);

		/* allow buffers to be initialized only once */
		if (plat_rist_params.tvt_addr[socket] == 0 &&
		    plat_rist_params.tvt_size[socket] == 0) {
			plat_rist_params.tvt_addr[socket] = tvt_addr;
			plat_rist_params.tvt_size[socket] = tvt_size;
			plat_rist_evt_buff_init(evt_buff, socket);
		}

		/* invoke setup only if the buffer address haven't changed */
		if (tvt_addr == plat_rist_params.tvt_addr[socket] &&
		    tvt_size == plat_rist_params.tvt_size[socket] &&
		    evt_buff == plat_rist_params.event_buffer[socket]) {
			/* duplicate calls of setup are only for changing flags */
			plat_rist_params.clock_src = ((flags & BIT(0)) == 0x1) ?
							RIST_CORE_CLOCK_PLLX :
							RIST_CORE_CLOCK_NAFLL;
			/* HW inititalization */
			ret = rist_ctrl_setup(plat_rist_params.tvt_addr[socket],
				      plat_rist_params.tvt_size[socket],
				      plat_rist_params.tid_table_addr[socket]);
		} else {
			ERROR("RIST: buffer addr changed, config not updated\n");
			ret = -EBADF;
		}
	} else {
		/* RIST is not supported on this platform */
		ERROR("RIST: disabled in fuses\n");
		ret = -ENOTSUP;
	}

	return ret;
}

/**
 * @brief Top level interrupt handler for handling all RIST related interrupts
 *
 * @param [in] irq	Interrupt Request ID
 */
void plat_rist_irq_handler(unsigned int irq)
{
	rist_ctrl_irq_handler(irq);
}

/**
 * @brief Query status of the last RIST operation
 *
 * This function reports the status of the last IST operation which can be
 * either TEGRA_SIP_RIST_SETUP or TEGRA_SIP_RIST_TRIGGER. It gets invoked upon
 * receiving the TEGRA_SIP_RIST_STATUS SMC.
 *
 * @param [in] cpu	MPIDR of the CPU whose status is desired, optional if
 *			status for the SETUP SMC is being queried.
 */
void plat_rist_get_status(uint64_t cpu)
{
	int32_t status;
	uint64_t ist_status;
	const cpu_context_t *ctx = cm_get_context(NON_SECURE);

	if (plat_rist_is_present()) {
		status = rist_ctrl_get_status(cpu, &ist_status);
		if (status == 0) {
			/* read ist_status only if status is valid */
			write_ctx_reg(get_gpregs_ctx(ctx), CTX_GPREG_X2,
				      ist_status);
		}
	} else {
		status = -ENOTSUP;
	}

	write_ctx_reg(get_gpregs_ctx(ctx), CTX_GPREG_X1, status);
}

/**
 * @brief Trigger Runtime IST on the core on the current core
 *
 * This function puts the core in RIST-CC7 state and starts the test on the
 * core.
 *
 * @param [in] tid	ID of the test number which will be run on the core
 * @return
 */
int32_t plat_rist_trigger(uint64_t tid)
{
	int32_t ret;

	if (plat_rist_is_present()) {
		ret = rist_ctrl_trigger(tid, plat_rist_params.clock_src);
	} else {
		/* Trigger RAS RIST_SW_SCHEDULING error */
		ret = -ENOTSUP;
	}

	return ret;
}

void plat_rist_log_event(uint32_t id, uint32_t event)
{
	const u_register_t mpidr = read_mpidr();
	const uint32_t socket = MPIDR_AFFLVL3_VAL(mpidr);

	uint64_t *buffer = (uint64_t *)plat_rist_params.event_buffer[socket];
	if (buffer != NULL) {
		if (id < RIST_CTRL_ID_CNT && event < RIST_EVENT_COUNT) {
			/* id = 0, 1 */
			uint32_t buf_idx = (id > 0) ? (RIST_EVENT_COUNT + event) :
						event;
			buffer[buf_idx] = mmio_read_32(TEGRA_TMRUS_BASE);
		}
	}
}
