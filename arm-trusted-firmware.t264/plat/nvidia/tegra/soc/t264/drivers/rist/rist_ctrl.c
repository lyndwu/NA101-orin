/*
 * Copyright (c) 2024, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch.h>
#include <arch_helpers.h>
#include <assert.h>
#include <bl31/interrupt_mgmt.h>
#include <drivers/arm/dsu.h>
#include <drivers/delay_timer.h>
#include <drivers/arm/gicv3.h>
#include <errno.h>
#include <lib/xlat_tables/xlat_tables_v2.h>
#include <plat/common/platform.h>
#include <psci/psci_private.h>
#include <stdbool.h>
#include <string.h>
#include <tegra_platform.h>
#include <tegra_private.h>
#include <tegra264_private.h>
#include <tegra264_ras.h>
#include <tegra_gic.h>
#include <rist_ctrl.h>

static rist_ctrl_info_t rist_ctrl;

/**
 * @brief array of cores currently under test in each controller
 */
static uint64_t rist_seq_mpidr_under_test[RIST_CTRL_ID_CNT] = { UINT64_MAX};

static uint32_t rist_ctrl_trigger_irq[RIST_CTRL_ID_CNT] = {
	TEGRA264_RIST_TRIGGER_IRQ_0,
	TEGRA264_RIST_TRIGGER_IRQ_1
};

static uint32_t rist_ctrl_complete_irq[RIST_CTRL_ID_CNT] = {
	TEGRA264_RIST_COMPLETE_IRQ_0,
	TEGRA264_RIST_COMPLETE_IRQ_1,
};

/**
 * @brief Apply LA clamps
 *
 * @param[in] id	RIST HW Controller ID
 * @param[in] enb	true, for applying clamps done on completion
 *			false, for removing the clamps for running RIST
 */
static void rist_ctrl_ssn_la_clamp(uint32_t id, bool enb)
{
	uint64_t reg = (id == RIST_CTRL_ID_0) ?	RIST_CREG_SSN_ROOT_CONFIG_0 :
						RIST_CREG_SSN_ROOT_CONFIG_1;
	uint64_t rv = rist_creg_read_64(reg);
	uint32_t val = (enb) ? 1U : 0;
	rv = REG_SET_FIELD(rv, RIST_SSN_ROOT_LA_CLAMP_MASK,
			   RIST_SSN_ROOT_LA_CLAMP_SHIFT, val);
	rist_creg_write_64(reg, rv);
}

/**
 * @brief Reset the backbone after running RIST
 *
 * @param[in] id	RIST HW Controller ID
 */
static void rist_ctrl_connector_reset(uint32_t id)
{
	uint64_t reg = (id == RIST_CTRL_ID_0) ? RIST_CREG_CONFIG_0 :
					       RIST_CREG_CONFIG_1;
	/* write 1 */
	uint64_t rv = rist_creg_read_64(reg);
	rv = REG_SET_FIELD(rv, RIST_CONNECTOR_RESET_MASK,
			   RIST_CONNECTOR_RESET_SHIFT, 0x1U);
	rist_creg_write_64(reg, rv);

	/* 30 clock cycles at ~90MHz => ~300 nsec delay */
	udelay(1);

	/* write 0 */
	rv = rist_creg_read_64(reg);
	rv = REG_SET_FIELD(rv, RIST_CONNECTOR_RESET_MASK,
			   RIST_CONNECTOR_RESET_SHIFT, 0);
	rist_creg_write_64(reg, rv);
}

/**
 * @brief Enable RIST for the backbone
 *
 * @param[in] id	RIST HW Controller ID
 * @param[in] enb	true, for enabling RIST
 *			false, for disabling RIST
 */
static void rist_ctrl_connector_mode_prog(uint32_t id, bool enb)
{
	uint64_t reg = (id == RIST_CTRL_ID_0) ? RIST_CREG_CONFIG_0 :
					       RIST_CREG_CONFIG_1;
	uint64_t rv = rist_creg_read_64(reg);
	uint32_t val = (enb) ? 1U : 0;
	rv = REG_SET_FIELD(rv, RIST_CONNECTOR_MODE_MASK,
			   RIST_CONNECTOR_MODE_SHIFT, val);
	rist_creg_write_64(reg, rv);
}

/**
 * @brief Look up the controller for a specific CPU
 *
 * @return RIST HW Controller ID
 */
static uint32_t rist_ctrl_by_mpidr(const uint64_t mpidr)
{
	const uint32_t aff2 = MPIDR_AFFLVL2_VAL(mpidr);
	uint32_t id;

	if (aff2 >= RIST_CTRL_0_AFF2_START && aff2 <= RIST_CTRL_0_AFF2_END) {
		id = RIST_CTRL_ID_0;
	} else if (aff2 >= RIST_CTRL_1_AFF2_START &&
			aff2 <= RIST_CTRL_1_AFF2_END) {
		id = RIST_CTRL_ID_1;
	} else {
		id = RIST_CTRL_ID_CNT;
	}

	return id;
}

/**
 * @brief Look up the controller for the current CPU
 *
 * @return RIST HW Controller ID
 */
static uint32_t rist_ctrl_my_id(void)
{
	return rist_ctrl_by_mpidr(read_mpidr());
}

/**
 * @brief Target IST complete and IST trigger interrupts to next core
 *
 * Use MPIDRs for calculating the destn CPU as logical CPU IDs
 * may change once RIST is fully functional
 *
 * @param [in]	id	RIST HW controller ID
 */
static void rist_ctrl_irq_prog(uint32_t id)
{
	const uint32_t start_aff2 = (id == RIST_CTRL_ID_0) ?
				RIST_CTRL_0_AFF2_START: RIST_CTRL_1_AFF2_START;
	const uint32_t end_aff2 = (id == RIST_CTRL_ID_0) ?
				RIST_CTRL_0_AFF2_END : RIST_CTRL_1_AFF2_END;
	const u_register_t my_mpidr = read_mpidr();
	u_register_t dest_mpidr = 0U;
	uint32_t aff2 = 0U;

	for (aff2 = start_aff2; aff2 <= end_aff2; aff2++) {
		u_register_t mpidr = (my_mpidr &
				~(MPIDR_AFFLVL_MASK << MPIDR_AFF2_SHIFT)) |
				(aff2 << MPIDR_AFF2_SHIFT);
		if (mpidr != my_mpidr && plat_is_secondary_present(mpidr)) {
			/* found the destn */
			dest_mpidr = mpidr;
			break;
		}
	}

	plat_ic_set_spi_routing(rist_ctrl_trigger_irq[id],
				INTR_ROUTING_MODE_PE, dest_mpidr);
	plat_ic_set_spi_routing(rist_ctrl_complete_irq[id],
				INTR_ROUTING_MODE_PE, dest_mpidr);
}

/**
 * @brief Enable RIST-CC7 mode on the CPU
 *
 * @param[in] cluster	valid CPU ID
 * @param[in] enb	true, for putting core in RIST-CC7
 *			false, for take core out of RIST-CC7
 */
static void rist_ctrl_ist_cc7_enb(uint32_t cluster, bool enb)
{
	static const uint64_t ist_ctrl_cregs[] = {
		RIST_CREG_IST_CTRL_CLUSTER_0,
		RIST_CREG_IST_CTRL_CLUSTER_1,
		RIST_CREG_IST_CTRL_CLUSTER_2,
		RIST_CREG_IST_CTRL_CLUSTER_3,
		RIST_CREG_IST_CTRL_CLUSTER_4,
		RIST_CREG_IST_CTRL_CLUSTER_5,
		RIST_CREG_IST_CTRL_CLUSTER_6,
		RIST_CREG_IST_CTRL_CLUSTER_7,
		RIST_CREG_IST_CTRL_CLUSTER_8,
		RIST_CREG_IST_CTRL_CLUSTER_9,
		RIST_CREG_IST_CTRL_CLUSTER_10,
		RIST_CREG_IST_CTRL_CLUSTER_11,
		RIST_CREG_IST_CTRL_CLUSTER_12,
		RIST_CREG_IST_CTRL_CLUSTER_13
	};
	uint64_t val = (enb) ? 1U : 0;
	rist_creg_write_64(ist_ctrl_cregs[cluster], val);
}

/**
 * @brief Put core in RIST CC7 mode
 */
static void rist_ctrl_rist_cc7_enter(void)
{
	const u_register_t mpidr = read_mpidr();
	const uint32_t cluster = MPIDR_AFFLVL2_VAL(mpidr);
	const uint32_t socket = MPIDR_AFFLVL3_VAL(mpidr);

	psci_pwrdown_cpu(0);

	tegra_gic_cpuif_deactivate();

	rist_ctrl_ist_cc7_enb(cluster, true);

	/* Trigger dynamic CC7 */
	int32_t ret = dsu_ppu_core_power_off(socket, cluster, PWR_DYN_EN_BIT,
					     PWR_DYN_EN_BIT);
	if (ret < 0) {
		ERROR("%s: DSU PPU did not power off core %d\n", __func__,
			plat_my_core_pos());
		assert(1);
	}

#if RAS_EXTENSION
	tegra264_core_ras_disable();
#endif

	dsbsy();
	isb();
	wfi();
}

/**
 * @brief validate JTAG clock frequency
 *
 * This function checks to make sure the JTAG CLK frequency is correctly set to
 * 90MHz as specified by the IAS.
 *
 * @param [in] none
 * @return bool
 * @retval true		Clock frequency is correct,
 * @retval false	Incorrect clock frequency or Unverified
 */
static bool rist_ctrl_is_jtag_clk_valid(void)
{
	/* ToDo: Check if BPMP FW has set JTAG clock to 90MHz */
	return true;
}

/**
 * @brief Gate/Ungate IXDB clocks
 *
 * This function controls the IXDB clock for the specified RIST controller.
 *
 * @param [in] id	RIST HW Controller ID
 * @param [in] val	0: Disable, 1: Enable
 */
static void rist_ctrl_clk_config_write(uint32_t id, uint32_t val)
{
	uint32_t rv = rist_ixdb_read_32(id, RIST_IXDB_MISC_REG);
	rv = REG_SET_FIELD(rv, RIST_IXDB_CLK_CONFIG_EN_MASK,
			   RIST_IXDB_CLK_CONFIG_EN_SHIFT, val);
	rist_ixdb_write_32(id, RIST_IXDB_MISC_REG, rv);
}

/**
 * @brief Gate RIST HW unit clocks
 *
 * This function gates all the RIST controller clocks.
 *
 * @param [in] id	RIST HW Controller ID
 */
static void rist_ctrl_clk_gate(uint32_t id)
{
	rist_ctrl_clk_config_write(id, 0);

	uint32_t rv = rist_seq_read_32(id, RIST_SEQ_MCC_FEATURE_DISABLE);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_DISABLE_MASK,
			   RIST_MTC_SLOW_CLOCK_DISABLE_SHIFT, 1U);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_DISABLE_MASK,
			   RIST_MTC_FAST_CLOCK_DISABLE_SHIFT, 1U);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_DISABLE_MASK,
			   RIST_MSC_SEC_CLOCK_DISABLE_SHIFT, 1U);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_DISABLE_MASK,
			   RIST_MSC_FAST_CLOCK_DISABLE_SHIFT, 1U);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_DISABLE_MASK,
			   RIST_SEQ_FAST_CLOCK_DISABLE_SHIFT, 1U);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_DISABLE_MASK,
			   RIST_JTAG_SLOW_CLOCK_DISABLE_SHIFT, 1U);
	rist_seq_write_32(id, RIST_SEQ_MCC_FEATURE_DISABLE, rv);
}

/**
 * @brief Ungate RIST HW unit clocks
 *
 * This function ungates the RIST controller clocks.
 *
 * @param [in] id	RIST HW Controller ID
 */
static void rist_ctrl_clk_ungate(uint32_t id)
{
	rist_ctrl_clk_config_write(id, 1U);
	uint32_t rv = rist_seq_read_32(id, RIST_SEQ_MCC_FEATURE_DISABLE);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_DISABLE_MASK,
			   RIST_MTC_SLOW_CLOCK_DISABLE_SHIFT, 0);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_DISABLE_MASK,
			   RIST_MTC_FAST_CLOCK_DISABLE_SHIFT, 0);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_DISABLE_MASK,
			   RIST_MSC_SEC_CLOCK_DISABLE_SHIFT, 0);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_DISABLE_MASK,
			   RIST_MSC_FAST_CLOCK_DISABLE_SHIFT, 0);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_DISABLE_MASK,
			   RIST_SEQ_FAST_CLOCK_DISABLE_SHIFT, 0);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_DISABLE_MASK,
			   RIST_JTAG_SLOW_CLOCK_DISABLE_SHIFT, 0);
	rist_seq_write_32(id, RIST_SEQ_MCC_FEATURE_DISABLE, rv);
}

/**
 * @brief clear the TID information programmed for trigger
 *
 * @param [in] id		RIST HW Controller ID
 */
void rist_ctrl_tid_reset(uint32_t id)
{
	rist_seq_write_32(id, RIST_SEQ_TID_INDEX, 0);
	rist_seq_write_32(id, RIST_SEQ_TID_START_ADDR_LSB, 0);
	rist_seq_write_32(id, RIST_SEQ_TID_START_ADDR_MSB, 0);
}

/**
 * @brief program the TID information into the controller
 *
 * @param [in] id		RIST HW Controller ID
 * @param [in] tid		Test ID
 * @param [in] tid_packet	pointer to the TID packet in the tid_table
 */
static void rist_ctrl_tid_config(uint32_t id, uint32_t tid,
				 tid_packet_t *tid_packet)
{
	rist_seq_write_32(id, RIST_SEQ_TID_INDEX, tid);
	rist_seq_write_32(id, RIST_SEQ_TID_START_ADDR_LSB,
			  tid_packet->tid_start_addr_lsb);
	rist_seq_write_32(id, RIST_SEQ_TID_START_ADDR_MSB,
			  tid_packet->tid_start_addr_msb);
	VERBOSE("%s tid:%d lsb:0x%x msb:0x%x\n", __func__, tid,
		tid_packet->tid_start_addr_lsb,
		tid_packet->tid_start_addr_msb);
}

/**
 * @brief Check if diagnostic initialization has passed on all controllers
 *
 * @return true if diag passed on all the controllers, false otherwise
 */
static bool rist_ctrl_is_diag_pass(void)
{
	bool ret = true;
	uint32_t cnt = RIST_CTRL_ID_CNT;

	if (tegra_platform_is_fpga()) {
		cnt = RIST_CTRL_ID_1;
	}

	for (uint32_t i = 0; i < cnt; i++) {
		if (rist_ctrl.per_ctrl_state[i] != RIST_CTRL_DIAG_PASS) {
			ret = false;
			break;
		}
	}
	return ret;
}

/**
 * @brief Clear IST status and interrupt
 *
 * @param [in] id	RIST HW Controller ID
 */
static void rist_ctrl_ist_status_clr(uint32_t id)
{
	rist_seq_write_32(id, RIST_SEQ_STATUS, 0x0);
}

/**
 * @brief Diagnostic Initialization cleanup sequence
 *
 * Clear the hardware controller after the diagnostic complete interrupt has
 * been received.
 *
 * @param [in] id	RIST HW Controller ID
 */
static void rist_ctrl_diag_cleanup(uint32_t id)
{
	uint32_t rv = rist_seq_read_32(id, RIST_SEQ_MCC_FEATURE_ENABLE);
	rv = REG_SET_FIELD(rv, RIST_HASH_PACKET_ENABLE_MASK,
			   RIST_HASH_PACKET_ENABLE_SHIFT, 0);
	rv = REG_SET_FIELD(rv, RIST_SKIP_TEST_EXECUTION_MASK,
			   RIST_SKIP_TEST_EXECUTION_SHIFT, 0);
	rist_seq_write_32(id, RIST_SEQ_MCC_FEATURE_ENABLE, rv);
	rist_seq_write_32(id, RIST_SEQ_HASH_PACKET_ADDR_LSB, 0);
	rist_seq_write_32(id, RIST_SEQ_HASH_PACKET_ADDR_MSB, 0);
	rist_seq_write_32(id, RIST_SEQ_HASH_PACKET_SIZE, 0);
	rist_seq_write_32(id, RIST_SEQ_HASH_CACHE_START_INDEX, 0);
	rist_seq_write_32(id, RIST_SEQ_HASH_CACHE_END_INDEX, 0);
	rist_seq_write_32(id, RIST_SEQ_JTAG_CTRL, 0);
	rist_seq_write_32(id, RIST_SEQ_TRIGGER, 0);
	/* 50 nsec delay for write propagaion */
	udelay(1);
	/* clear the status to clear the interrupt */
	rist_ctrl_ist_status_clr(id);
	rist_ctrl_clk_gate(id);
}

static void rist_ctrl_clken_clr(uint32_t cluster)
{
	static uint64_t rist_trigger_regs[] = {
		RIST_CREG_TRIGGER_CLUSTER_0,
		RIST_CREG_TRIGGER_CLUSTER_1,
		RIST_CREG_TRIGGER_CLUSTER_2,
		RIST_CREG_TRIGGER_CLUSTER_3,
		RIST_CREG_TRIGGER_CLUSTER_4,
		RIST_CREG_TRIGGER_CLUSTER_5,
		RIST_CREG_TRIGGER_CLUSTER_6,
		RIST_CREG_TRIGGER_CLUSTER_7,
		RIST_CREG_TRIGGER_CLUSTER_8,
		RIST_CREG_TRIGGER_CLUSTER_9,
		RIST_CREG_TRIGGER_CLUSTER_10,
		RIST_CREG_TRIGGER_CLUSTER_11,
		RIST_CREG_TRIGGER_CLUSTER_12,
		RIST_CREG_TRIGGER_CLUSTER_13
	};
	uint64_t rv = rist_creg_read_64(rist_trigger_regs[cluster]);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_EN_CLR_MASK, RIST_CLOCK_EN_CLR_SHIFT,
			   1U);
	rist_creg_write_64(rist_trigger_regs[cluster], rv);

	rv = rist_creg_read_64(rist_trigger_regs[cluster]);
	rv = REG_SET_FIELD(rv, RIST_CLOCK_EN_CLR_MASK, RIST_CLOCK_EN_CLR_SHIFT,
			   0);
	rist_creg_write_64(rist_trigger_regs[cluster], rv);
}

static uint32_t rist_ctrl_clk_src_select(uint32_t cluster, uint32_t clk_src_req)
{
	/*
	 * Each clk_mux_control register is shared amongst two clusters so we
	 * have one register per following pairs of core:
	 * {0,1} {2,3} {4,5} {6,7} {8,9} {9,10} {10,11} {12,13} share
	 * the array below contains repeats so that cluster can be used to
	 * index into the array.
	 */
	static uint64_t rist_clk_src_regs[] = {
		RIST_CREG_PSN0_IST_CLK0_MUX_CTRL,
		RIST_CREG_PSN0_IST_CLK0_MUX_CTRL,
		RIST_CREG_PSN0_IST_CLK1_MUX_CTRL,
		RIST_CREG_PSN0_IST_CLK1_MUX_CTRL,
		RIST_CREG_PSN1_IST_CLK0_MUX_CTRL,
		RIST_CREG_PSN1_IST_CLK0_MUX_CTRL,
		RIST_CREG_PSN1_IST_CLK1_MUX_CTRL,
		RIST_CREG_PSN1_IST_CLK1_MUX_CTRL,
		RIST_CREG_PSN2_IST_CLK0_MUX_CTRL,
		RIST_CREG_PSN2_IST_CLK0_MUX_CTRL,
		RIST_CREG_PSN2_IST_CLK1_MUX_CTRL,
		RIST_CREG_PSN2_IST_CLK1_MUX_CTRL,
		RIST_CREG_PSN3_IST_CLK0_MUX_CTRL,
		RIST_CREG_PSN3_IST_CLK0_MUX_CTRL,
	};

	uint64_t rv = rist_creg_read_64(rist_clk_src_regs[cluster]);
	const uint32_t shift = ((cluster % 2) == 0) ?
					RIST_CLK_MUX_CORE_SEL0_SHIFT :
					RIST_CLK_MUX_CORE_SEL1_SHIFT;
	uint32_t curr_clk_src = (rv >> shift) & RIST_CLK_MUX_CORE_SEL_MASK;

	/* check if the core is on desired clock source */
	if (clk_src_req == RIST_CORE_CLOCK_NAFLL &&
	    curr_clk_src == RIST_CLK_MUX_CORE_SEL_PLLX_VAL) {
		rv = REG_SET_FIELD(rv, RIST_CLK_MUX_CORE_SEL_MASK, shift,
				   RIST_CLK_MUX_CORE_SEL_NAFLL_VAL);
	} else if (clk_src_req == RIST_CORE_CLOCK_PLLX &&
		   curr_clk_src == RIST_CLK_MUX_CORE_SEL_NAFLL_VAL) {
		rv = REG_SET_FIELD(rv, RIST_CLK_MUX_CORE_SEL_MASK, shift,
				   RIST_CLK_MUX_CORE_SEL_PLLX_VAL);
	} else {
		/* clock source already set; do nothing */
	}

	rist_creg_write_64(rist_clk_src_regs[cluster], rv);
	return (curr_clk_src == RIST_CLK_MUX_CORE_SEL_NAFLL_VAL) ?
		RIST_CORE_CLOCK_NAFLL : RIST_CORE_CLOCK_PLLX;
}

/**
 * @brief Trigger Completion cleanup sequence
 */
static void rist_ctrl_trigger_complete(uint32_t id)
{
	/* read HW latency for profiling */
	uint64_t latency = rist_seq_read_32(id, RIST_SEQ_SHUTDOWN_TIMEOUT_ELAPSED);
	uint64_t rv = rist_seq_read_32(id, RIST_SEQ_SHUTDOWN_TIMEOUT_ELAPSED_MSB);
	latency |= (rv << 32);
	NOTICE("IST latency: %ld\n", latency);

	const uint32_t cluster = MPIDR_AFFLVL2_VAL(rist_seq_mpidr_under_test[id]);

	/* apply clamps */
	rist_ctrl_ssn_la_clamp(id, true);

	/* 10ns delay */
	udelay(1);

	/* reset JTAG */
	rist_seq_write_32(id, RIST_SEQ_JTAG_CTRL, 0);

	/* clear Trigger */
	rist_seq_write_32(id, RIST_SEQ_TRIGGER, 0);

	udelay(1);

	/* clear the status to clear the interrupt */
	rist_ctrl_ist_status_clr(id);

	/* clock gate the HW */
	rist_ctrl_clk_gate(id);

	/* Switch back clock source */
	rist_ctrl_clk_src_select(cluster, rist_ctrl.per_cpu_clk_src[cluster]);

	/* disable PPU core clk */
	rist_ctrl_clken_clr(cluster);

	/* reset JTAG backbone */
	rist_ctrl_connector_reset(id);

	/* disable RIST mode for connector */
	rist_ctrl_connector_mode_prog(id, false);

	/* clear the test vectors */
	rist_ctrl_tid_reset(id);

	/* turn off IST for the cluster */
	rist_ctrl_ist_cc7_enb(cluster, false);
}

static void rist_ctrl_trigger_irq_clr(uint32_t cluster)
{
	static uint64_t rist_trigger_regs[] = {
		RIST_CREG_TRIGGER_CLUSTER_0,
		RIST_CREG_TRIGGER_CLUSTER_1,
		RIST_CREG_TRIGGER_CLUSTER_2,
		RIST_CREG_TRIGGER_CLUSTER_3,
		RIST_CREG_TRIGGER_CLUSTER_4,
		RIST_CREG_TRIGGER_CLUSTER_5,
		RIST_CREG_TRIGGER_CLUSTER_6,
		RIST_CREG_TRIGGER_CLUSTER_7,
		RIST_CREG_TRIGGER_CLUSTER_8,
		RIST_CREG_TRIGGER_CLUSTER_9,
		RIST_CREG_TRIGGER_CLUSTER_10,
		RIST_CREG_TRIGGER_CLUSTER_11,
		RIST_CREG_TRIGGER_CLUSTER_12,
		RIST_CREG_TRIGGER_CLUSTER_13
	};
	uint64_t rv = rist_creg_read_64(rist_trigger_regs[cluster]);
	rv = REG_SET_FIELD(rv, RIST_TRIGGER_IRQ_CLR_MASK,
			   RIST_TRIGGER_IRQ_CLR_SHIFT, 1U);
	rist_creg_write_64(rist_trigger_regs[cluster], rv);

	rv = rist_creg_read_64(rist_trigger_regs[cluster]);
	rv = REG_SET_FIELD(rv, RIST_TRIGGER_IRQ_CLR_MASK,
			   RIST_TRIGGER_IRQ_CLR_SHIFT, 0);
	rist_creg_write_64(rist_trigger_regs[cluster], rv);
}


/**
 * @brief RIST Trigger interrupt handler
 *
 * This function is the interrupt handler that gets invoked after the core
 * under test goes into RIST CC7 mode. As part of this function the rist
 * controller for the core is programmed to start the test.
 *
 * Interrupt handler for RIST complete interrupt which gets triggered when
 * either diagnostic initialization completes or the RIST test completes. This
 * function checks the per_ctrl_state to determine which of the two events have
 * happened and performs the appropriate HW cleanup.
 *
 * @param [in] irq	Interrupt Request ID
 */
static void rist_ctrl_trigger_handler(uint32_t irq)
{
	uint32_t id = (irq == TEGRA264_RIST_TRIGGER_IRQ_0) ? RIST_CTRL_ID_0 :
							       RIST_CTRL_ID_1;
	/* verify the state is correct */
	assert(rist_ctrl.per_ctrl_state[id] == RIST_CTRL_TRIGGER_START);

	const uint64_t cluster = MPIDR_AFFLVL2_VAL(rist_seq_mpidr_under_test[id]);

	/* clear the interrupt source */
	rist_ctrl_trigger_irq_clr(cluster);

	/* retrive the pll_sel settings from plat_params */
	plat_rist_params_t *params = plat_rist_get_params();

	/* Switch clock source and save the last value */
	rist_ctrl.per_cpu_clk_src[cluster] = rist_ctrl_clk_src_select(cluster, params->clock_src);

	/* select RIST JTAG controller as CRAB initiator */
	rist_ctrl_connector_mode_prog(id, true);

	/* ungate HW */
	rist_ctrl_clk_ungate(id);

	/* reset JTAG */
	rist_seq_write_32(id, RIST_SEQ_JTAG_CTRL, 0x1);

	/* release clamps */
	rist_ctrl_ssn_la_clamp(id, false);

	/* 10nsec delay */
	udelay(1);

	/* trigger RIST */
	rist_seq_write_32(id, RIST_SEQ_TRIGGER, 0x3);
}


/**
 * @brief RIST Complete interrupt handler
 *
 * @param [in] irq	Interrupt Request ID
 */
static void rist_ctrl_complete_handler(uint32_t irq)
{
	uint32_t id = (irq == TEGRA264_RIST_COMPLETE_IRQ_0) ? RIST_CTRL_ID_0 :
							        RIST_CTRL_ID_1;
	/* Read IST status */
	uint32_t rv = rist_seq_read_32(id, RIST_SEQ_STATUS);
	rist_ctrl.per_ctrl_status[id] = (rv >> RIST_SEQ_STATUS_SHIFT) &
					RIST_SEQ_STATUS_MASK;
	if (rist_ctrl.per_ctrl_state[id] == RIST_CTRL_DIAG_START) {
		/*
		 * received interrupt after diagnostic initialization completed
		 * perform diag complete cleanup
		 */
		plat_rist_log_event(id, RIST_EVENT_SDI_END);
		rist_ctrl_diag_cleanup(id);
		if (rist_ctrl.per_ctrl_status[id] == RIST_SEQ_STATUS_PASS) {
			/* diagnostic initialization passed */
			rist_ctrl.per_ctrl_state[id] = RIST_CTRL_DIAG_PASS;
			/* check if diag init passed on all controllers */
			if (rist_ctrl_is_diag_pass()) {
				/* change the platform state */
				rist_ctrl.plat_state = RIST_CTRL_DIAG_PASS;
			}
		} else {
			/* diagnostic initialization failed */
			rist_ctrl.per_ctrl_state[id] = RIST_CTRL_DIAG_FAIL;
			rist_ctrl.plat_state = RIST_CTRL_DIAG_FAIL;
		}
	} else if (rist_ctrl.per_ctrl_state[id] == RIST_CTRL_TRIGGER_START) {
		/* RIST has been completed */
		plat_rist_log_event(id, RIST_EVENT_TRIGGER_END);

		rist_ctrl.per_ctrl_state[id] = RIST_CTRL_TRIGGER_DONE;

		/* perform rist trigger cleanup */
		rist_ctrl_trigger_complete(id);
	} else {
		/* invalid controller state */
		assert(1);
	}
}

/**
 * @brief Program the Hash information into the RIST HW controller
 *
 * This function parses the TID table's Start Packet to retrieve the location
 * of the hashes in the Test Image and programs it to the sequencer HW which is
 * used to perform the RSA authentication of the Test Image. The results of the
 * authentication are stored in local RAM within the controller and verified
 * everytime before running a test.
 *
 * @param [in] id	RIST HW Controller ID
 */
static void rist_ctrl_hash_config(uint32_t id, tid_start_packet_t *start_packet)
{
	rist_seq_write_32(id, RIST_SEQ_HASH_PACKET_ADDR_LSB,
			  start_packet->hash_packet_addr_lsb);
	rist_seq_write_32(id, RIST_SEQ_HASH_PACKET_ADDR_MSB,
			  start_packet->hash_packet_addr_msb);
	rist_seq_write_32(id, RIST_SEQ_HASH_PACKET_SIZE,
			  start_packet->hash_packet_size);
	rist_seq_write_32(id, RIST_SEQ_HASH_CACHE_START_INDEX,
			  start_packet->hash_cache_start_index);
	rist_seq_write_32(id, RIST_SEQ_HASH_CACHE_END_INDEX,
			  start_packet->hash_cache_end_index);
}

/**
 * @brief Enable RSA authentication in RIST HW controller
 *
 * This function enables the Diagnostic Initialization which calculates the
 * hash of the hashes and stores them in the controller for future use.
 *
 * @param [in] id	RIST HW Controller ID
 */
static void rist_ctrl_diag_enb(uint32_t id)
{
	uint32_t rv = rist_seq_read_32(id, RIST_SEQ_MCC_FEATURE_ENABLE);
	rv = REG_SET_FIELD(rv, RIST_HASH_PACKET_ENABLE_MASK,
			   RIST_HASH_PACKET_ENABLE_SHIFT, 0x2B);
	rv = REG_SET_FIELD(rv, RIST_SKIP_TEST_EXECUTION_MASK,
			   RIST_SKIP_TEST_EXECUTION_SHIFT, 0xD);
	rv = REG_SET_FIELD(rv, RIST_HASH_CACHE_MISS_MASK,
			   RIST_HASH_CACHE_MISS_SHIFT, 0x34);
	rist_seq_write_32(id, RIST_SEQ_MCC_FEATURE_ENABLE, rv);
}

/**
 * @brief Configure Streaming Scan Network Wrapper
 *
 * This function initializes the SSN wrapper and gets it ready to run RIST. SSN
 * bus is used for distributing the test data to the cores.
 */
static void rist_ssn_config(void)
{
	/* controller 1 programming is not needed */
	uint64_t val = REG_SET_FIELD(0, RIST_SSN_SCANOUT_VAL_MASK,
				     RIST_SSN_SCANOUT_VAL_SHIFT, 16U);
	val = REG_SET_FIELD(val, RIST_SSN_SCANIN_VAL_MASK,
			    RIST_SSN_SCANIN_VAL_SHIFT, 6U);
	val = REG_SET_FIELD(val, RIST_SSN_SCANIN_MASK_MASK,
			    RIST_SSN_SCANIN_MASK_SHIFT, 1U);
	val = REG_SET_FIELD(val, RIST_SSN_SCANOUT_MASK_MASK,
			    RIST_SSN_SCANOUT_MASK_SHIFT, 1U);
	rist_creg_write_64(RIST_CREG_SSN_ROOT_CONFIG_0, val);

	/*
	 * IAS requires 50nsec delay needed to ensure writes are propagated,
	 * use 1usec as that's the least SW can do.
	 */
	udelay(1);

	val = REG_SET_FIELD(val, RIST_SSN_SCANIN_ENB_MASK,
			    RIST_SSN_SCANIN_ENB_SHIFT, 1U);
	val = REG_SET_FIELD(val, RIST_SSN_SCANOUT_ENB_MASK,
			    RIST_SSN_SCANOUT_ENB_SHIFT, 1U);
	rist_creg_write_64(RIST_CREG_SSN_ROOT_CONFIG_0, val);

	/*
	 * IAS requires 50nsec delay needed to ensure writes are propagated,
	 * use 1usec as that's the least SW can do.
	 */
	udelay(1);
}

/**
 * @brief Allow non secure access for IXDB channels
 *
 * @param [in] id	RIST HW Controller ID
 *
 * @return none
 */
static void rist_ixdb_protect_en(uint32_t id)
{
	uint32_t reg = rist_ixdb_read_32(id, RIST_IXDB_AW_CHANNEL_CONFIG);
	reg = REG_SET_FIELD(reg, RIST_IXDB_AWPROT_MASK, RIST_IXDB_AWPROT_SHIFT,
			    0x2U);
	rist_ixdb_write_32(id, RIST_IXDB_AW_CHANNEL_CONFIG, reg);

	reg = rist_ixdb_read_32(id, RIST_IXDB_AR_CHANNEL_CONFIG);
	reg = REG_SET_FIELD(reg, RIST_IXDB_AWPROT_MASK, RIST_IXDB_AWPROT_SHIFT,
			    0x2U);
	rist_ixdb_write_32(id, RIST_IXDB_AR_CHANNEL_CONFIG, reg);
}

/**
 * @brief IST Extendible Data Bridge configuration
 *
 * This function initializes the IXDB which converts the requests from
 * Sequencer into AXI protocol.
 *
 * @param [in] id	RIST HW Controller ID
 */
static void rist_ctrl_ixdb_config(uint32_t id)
{
	rist_ixdb_write_32(id, RIST_IXDB_AXI_READ_BURST_LENGTH, 0x2U);
	rist_ixdb_write_32(id, RIST_IXDB_AXI_WRITE_BURST_LENGTH, 0x2U);
	rist_ixdb_write_32(id, RIST_IXDB_IST_TYPE, 0x0U);
	rist_ixdb_protect_en(id);
	/*
	 * ToDo: Adjust this value based on ucf_clk/scf_clk so that itl
	 * is 2msec
	 */
	rist_ixdb_write_32(id, RIST_IXDB_CHANNEL_TIMER_TIMEOUT, 0x6E8480U);
	/* set ready bit at the end of IXDB configuration */
	rist_ixdb_write_32(id, RIST_IXDB_RDY, 0x3U);
}

/**
 * @brief Disable result writeback to DRAM
 *
 * @param [in] id	RIST HW Controller ID
 */
static void rist_ctrl_mcc_result_wb_disable(uint32_t id)
{
	plat_rist_params_t *params = plat_rist_get_params();
	uint32_t val = rist_seq_read_32(id, RIST_SEQ_MCC_FEATURE_DISABLE);

	/* result WB needs to be disabled */
	val = REG_SET_FIELD(val, RIST_MCC_RESULT_WB_MASK,
			    RIST_MCC_RESULT_WB_SHIFT, 0x1CU);

	/* unless in debug debug mode and wb flag is set */
	if (params->debug_mode && params->results_wb_enb) {
		VERBOSE("RIST: debug: Enable results WB\n");
		val = REG_SET_FIELD(val, RIST_MCC_RESULT_WB_MASK,
				RIST_MCC_RESULT_WB_SHIFT, 0U);
	}

	rist_seq_write_32(id, RIST_SEQ_MCC_FEATURE_DISABLE, val);
}

/**
 * @brief MCC Sequencer configuration
 *
 * This function initializes the MCC (MATHS Central Controller) sequencer which
 * sequencing of operations in RIST HW controller and is responsible for
 * reading/writing packets from DRAM.
 */
static void rist_ctrl_mcc_config(uint32_t id)
{
	rist_seq_write_32(id, RIST_SEQ_USE_MODE, 0x3U);
	rist_seq_write_32(id, RIST_SEQ_PRI_CLAMP_DISABLE, 0x1U);
	rist_seq_write_32(id, RIST_SEQ_NVPK_CORE_CONFIG, 0x6008U);
	rist_seq_write_32(id, RIST_SEQ_SHA3_CONFIG, 0xADAU);
	rist_ctrl_mcc_result_wb_disable(id);
	rist_seq_write_32(id, RIST_SEQ_M2H_LOOPBACK_MODE, 0xFFFFFFF1U);
}

/**
 * @brief RIST timeout programming
 *
 * Program various timeouts needed to figure out hangs during IST operation
 */
static void rist_ctrl_timeout_prog(uint32_t id)
{
	rist_seq_write_32(id, RIST_SEQ_GLOBAL_SHUTDOWN_TIMEOUT_LSB,
			    RIST_SEQ_SHUTDOWN_TIMEOUT_VAL_LSB);
	rist_seq_write_32(id, RIST_SEQ_GLOBAL_SHUTDOWN_TIMEOUT_MSB,
			    RIST_SEQ_SHUTDOWN_TIMEOUT_VAL_MSB);
	rist_seq_write_32(id, RIST_SEQ_EMMCCTRL_TIMEOUT,
			    RIST_SEQ_EMMCCTRL_TIMEOUT_VAL);
	rist_seq_write_32(id, RIST_SEQ_MSC_TIMEOUT,
			    RIST_SEQ_MSC_TIMEOUT_VAL);
	rist_seq_write_32(id, RIST_SEQ_LBISTTOP_TIMEOUT,
			    RIST_SEQ_LBISTTOP_TIMEOUT_VAL);
}

/**
 * @brief Test vector image address programming
 *
 * Program the address of the Test Vector Image passed into the Controller so
 * that it can fetch the data during the test.
 *
 * @param [in] tvt_addr	Test Vector Table Address in DRAM
 */
static void rist_ctrl_tvt_prog(uint32_t id, uint64_t tvt_addr)
{
	uint32_t lsb = tvt_addr & 0xFFFFFFFF;
	uint32_t msb = (tvt_addr >> 32) & 0xFFFFFFFF;

	rist_seq_write_32(id, RIST_SEQ_START_ADDRESS_LSB, lsb);
	rist_seq_write_32(id, RIST_SEQ_START_ADDRESS_MSB, msb);
}

/**
 * @brief Enable debug mode
 *
 * Read the manifest to see if production fuse isn't blown and enable the debug
 * flags specified in the manifest.
 */
static void rist_ctrl_debug_enb(void)
{
	/* ToDo: IAS sec: 7.1.4.1.4 */
}

/**
 * @brief Program OEM keys
 *
 * Load OEM public (6K bits) and custom keys (512 bits) from the boot parms
 * and write them to the controller register sequentially 32 bits at a time.
 * Controller stores the key in a 2KB RAM for usage at runtime.
 */
static void rist_ctrl_oem_key_prog(void)
{
	/* ToDo: IAS sec: 7.1.4.3 */
}

/**
 * @brief Perform SW overrides
 *
 * Disable BCA and select the Engr vs Prod keys based on fuses and debug flags.
 */
static void rist_ctrl_sw_override(void)
{
	plat_rist_params_t *params = plat_rist_get_params();

	if (!params->debug_mode) {
		return;
	}

	for (uint32_t i = 0; i < RIST_CTRL_ID_CNT; i++) {
		if (params->bca_disable) {
			VERBOSE("RIST: BCA disabled\n");
			rist_seq_write_32(i, RIST_SEQ_BCA_DISABLE, 0x1U);
		}
		if (params->use_engg_key) {
			VERBOSE("RIST: Using Engg key\n");
			rist_seq_write_32(i, RIST_SEQ_USE_ENGR_KEY, 0x1U);
		}
		if (params->intr_mask != 0U) {
			rist_seq_write_32(i, RIST_SEQ_INTR_MASK_COND,
				params->intr_mask);
		}
		if (params->odc_err_mask_enb == 1U) {
			uint32_t val = rist_seq_read_32(i, RIST_SEQ_MTC_CONFIG);
			rist_seq_write_32(i, RIST_SEQ_MTC_CONFIG, val | BIT(1));
		}
		if (params->ecc_err_mask_enb == 1U) {
			uint32_t val = rist_seq_read_32(i, RIST_SEQ_MTC_CONFIG);
			rist_seq_write_32(i, RIST_SEQ_MTC_CONFIG, val | BIT(2));
		}
		if (params->dma_ft_err_mask_enb == 1U) {
			uint32_t val = rist_ixdb_read_32(i,
						RIST_IXDB_PLM3_INT_MASK);
			rist_ixdb_write_32(i, RIST_IXDB_PLM3_INT_MASK,
					   val | BIT(0));
		}
		if (params->bresp_err_mask_enb == 1U) {
			uint32_t val = rist_ixdb_read_32(i,
						RIST_IXDB_PLM3_INT_MASK);
			rist_ixdb_write_32(i, RIST_IXDB_PLM3_INT_MASK,
					   val | BIT(1));
		}
		if (params->rresp_err_mask_enb == 1U) {
			uint32_t val = rist_ixdb_read_32(i,
						RIST_IXDB_PLM3_INT_MASK);
			rist_ixdb_write_32(i, RIST_IXDB_PLM3_INT_MASK,
					   val | BIT(2));
		}
		if (params->plm3_timer_stop == 1U) {
			rist_ixdb_write_32(i, RIST_IXDB_PLM3_TIMER_STOP,
					params->plm3_timer_stop);
		}

		VERBOSE("RIST: ERR MASK:0x%x\n",
			rist_seq_read_32(i, RIST_SEQ_INTR_MASK_COND));
		VERBOSE("RIST: MTC config:0x%x\n",
			rist_seq_read_32(i, RIST_SEQ_MTC_CONFIG));
		VERBOSE("RIST: plm3 timer stop:0x%x\n",
			rist_ixdb_read_32(i, RIST_IXDB_PLM3_TIMER_STOP));
		VERBOSE("RIST: IXDB PLM3 interrupt mask:0x%x\n",
			rist_ixdb_read_32(i, RIST_IXDB_PLM3_INT_MASK));
	}
}

/**
 * @brief Apply carveout checks for Test Vector Image
 *
 * Enable carveout checks for the section of memory where the test vector
 * image is loaded in DRAM. Ensure start address is 4K aligned and round up
 * the TOM to last 4K page.
 *
 * @param [in] tvt_addr	Test Vector Table base address aligned to 4K offset
 * @param [in] tvt_size Test Vector Table size
 */
static void rist_ctrl_carveout_check_enb(uint64_t tvt_addr,
					      uint64_t tvt_size)
{
	uint64_t tvt_start = REG_SET_FIELD(tvt_addr, RIST_CARVEOUT_LOCK_MASK,
					   RIST_CARVEOUT_LOCK_SHIFT, 0x1U);
	uint64_t tvt_mask = REG_SET_FIELD(RIST_CARVEOUT_MASK_VAL,
					  RIST_CARVEOUT_LOCK_MASK,
					  RIST_CARVEOUT_LOCK_SHIFT, 0x1U);
	uint64_t tvt_end = tvt_addr + tvt_size;
	/* TOM must point to a 4K aligned boundary */
	tvt_end =  tvt_end + (0x1000 - (tvt_end % 0x1000U));
	tvt_end = REG_SET_FIELD(tvt_end, RIST_CARVEOUT_LOCK_MASK,
			        RIST_CARVEOUT_LOCK_SHIFT, 0x1U);
	tvt_end = REG_SET_FIELD(tvt_end, RIST_CARVEOUT_TOM_EN_MASK,
				RIST_CARVEOUT_TOM_EN_SHIFT, 0x1U);

	mmio_write_64(RIST_CREG_REGION_BOM_GLOBAL, tvt_start);
	mmio_write_64(RIST_CREG_REGION_MASK_GLOBAL, tvt_mask);
	mmio_write_64(RIST_CREG_REGION_TOM_GLOBAL, tvt_end);
}

/**
 * @brief Memory map memory regions required for controller programming
 */
static void rist_ctrl_mmap(void)
{
	/*
	 * Runtime IST controller Hardware Abstraction Layer.
	 */
	static uint64_t rist_mmap_regions[] = {
		RIST_CREG_REGION_BOM_GLOBAL,
		RIST_CREG_CONFIG_0,
		RIST_CREG_CONFIG_1,
		RIST_CREG_IST_CTRL_CLUSTER_0,
		RIST_CREG_IST_CTRL_CLUSTER_1,
		RIST_CREG_IST_CTRL_CLUSTER_2,
		RIST_CREG_IST_CTRL_CLUSTER_3,
		RIST_CREG_IST_CTRL_CLUSTER_4,
		RIST_CREG_IST_CTRL_CLUSTER_5,
		RIST_CREG_IST_CTRL_CLUSTER_6,
		RIST_CREG_IST_CTRL_CLUSTER_7,
		RIST_CREG_IST_CTRL_CLUSTER_8,
		RIST_CREG_IST_CTRL_CLUSTER_9,
		RIST_CREG_IST_CTRL_CLUSTER_10,
		RIST_CREG_IST_CTRL_CLUSTER_11,
		RIST_CREG_IST_CTRL_CLUSTER_12,
		RIST_CREG_IST_CTRL_CLUSTER_13,
		RIST_CREG_PSN0_IST_CLK0_MUX_CTRL,
		RIST_CREG_PSN0_IST_CLK1_MUX_CTRL,
		RIST_CREG_PSN1_IST_CLK0_MUX_CTRL,
		RIST_CREG_PSN1_IST_CLK1_MUX_CTRL,
		RIST_CREG_PSN2_IST_CLK0_MUX_CTRL,
		RIST_CREG_PSN2_IST_CLK1_MUX_CTRL,
		RIST_CREG_PSN3_IST_CLK0_MUX_CTRL,
		RIST_CREG_PSN3_IST_CLK1_MUX_CTRL,
		RIST_SEQ_0_BASE,
		RIST_SEQ_1_BASE,
		RIST_IXDB_0_BASE,
		RIST_IXDB_1_BASE,
	};
	uint32_t i;

	for (i = 0; i < ARRAY_SIZE(rist_mmap_regions); i++) {
		uint64_t region = rist_mmap_regions[i];
		if ((region % PAGE_SIZE) != 0) {
			/* align to page boundary if needed */
			region -= region % PAGE_SIZE;
		}

		int32_t ret = mmap_add_dynamic_region(region, region, PAGE_SIZE,
				MT_DEVICE | MT_RW | MT_SECURE);
		assert(ret == 0);
	}
}

/**
 * @brief Perform one time RSA authentication
 *
 * This function disables the test execution and triggers RIST in order to
 * do a RSA authentication for RIST test vector and ucode in DRAM. The
 * RIST_COMPLETE interrupt is triggered upon the completion of the
 * authentication.
 */
static void rist_ctrl_diag_init(uint32_t id, tid_start_packet_t *start_packet)
{
	/* ungate RIST HW units */
	rist_ctrl_clk_ungate(id);

	/* enable RSA authentication */
	rist_ctrl_diag_enb(id);

	/* trigger diagnostic initialization */
	rist_ctrl_hash_config(id, start_packet);

	/* reset JTAG */
	rist_seq_write_32(id, RIST_SEQ_JTAG_CTRL, 0x1);

	/* log event */
	plat_rist_log_event(id, RIST_EVENT_SDI_START);

	/* Trigger RIST */
	rist_seq_write_32(id, RIST_SEQ_TRIGGER, 0x3);
}

/**
 * @brief Setup both instances of RIST HW controllers
 *
 * Perform one time HW programming of all the HW blocks within the controller
 * and trigger a RSA authentication of the Test Vector Image in DRAM. The
 * completion of the authentication triggers the RIST complete interrupt for
 * each controller.
 *
 * @param [in] tvt_addr	Test Vector Table base address aligned to 4K boundary
 * @param [in] tvt_size Test Vector Table size
 *
 * @return status of setup
 * @retval 0 if diagnostic has been triggered successfully
 * @retval -RIST_ERR_BAD_CLK_RATE if JTAG clock isn't initialized correctly
 */
static int32_t rist_ctrl_setup_once(uint64_t tvt_addr, uint64_t tvt_size,
				    tid_start_packet_t *start_packet)
{
	int32_t ret = 0;

	if (rist_ctrl_is_jtag_clk_valid()) {
		/* mmap all the required HW regions */
		rist_ctrl_mmap();

		/* enable carveout checks on Test Vector Image Data */
		rist_ctrl_carveout_check_enb(tvt_addr, tvt_size);

		/* Perform any SW overrides */
		rist_ctrl_sw_override();

		/* Load OEM keys */
		rist_ctrl_oem_key_prog();

		/* Enable debug mode if needed */
		rist_ctrl_debug_enb();

		/* per controller initialization for valid controllers */
		for (uint32_t i = 0; i < RIST_CTRL_ID_CNT; i++) {
			/* Program the Test Vector Table addresses */
			rist_ctrl_tvt_prog(i, tvt_addr);

			/* Program timeout counters */
			rist_ctrl_timeout_prog(i);

			/* Initialize the MCC - MATHS central controller */
			rist_ctrl_mcc_config(i);

			/* Initialize the IXDB - IST Extensible Data Bridge */
			rist_ctrl_ixdb_config(i);
		}

		/* Configure RIST SSN - Streaming Scan Network for both controllers */
		rist_ssn_config();

		/* track the combined state of all controllers */
		rist_ctrl.plat_state = RIST_CTRL_DIAG_START;

		/* per controller diag start for valid controllers */
		for (uint32_t i = 0; i < RIST_CTRL_ID_CNT; i++) {
			/* keep track of diag init status */
			rist_ctrl.per_ctrl_state[i] = RIST_CTRL_DIAG_START;
			/* start authentication of images */
			rist_ctrl_diag_init(i, start_packet);
		}
	} else {
		ret = -RIST_ERR_BAD_CLK_RATE;
	}

	return ret;
}

/* External Interfaces */

/**
 * @brief Setup both instances of RIST HW controllers
 *
 * Perform hw setup for all controllers if it hasn't been done already.
 *
 * @param [in] tvt_addr	Test Vector table address aligned to 4K boundary
 * @param [in] tvt_size	Test Vector table size
 * @param [in] tid_table_addr TZDRAM address of the TID table
 *
 * @return status of setup
 * @retval 0 if diagnostic has been triggered successfully
 * @retval anything else is an error
 */
int32_t rist_ctrl_setup(uint64_t tvt_addr, uint64_t tvt_size,
			uintptr_t tid_table_addr)
{
	int32_t ret;

	ret = rist_tid_table_init(tid_table_addr);
	if (ret == 0) {
		/*
		 * make sure the start_packet is valid before starting any
		 * diagnostic initialization which can be hard to undo
		 */
		tid_start_packet_t *start_packet = rist_tid_get_start_packet();
		if (start_packet != NULL) {
			if (rist_ctrl.plat_state == RIST_CTRL_RESET) {
				ret = rist_ctrl_setup_once(tvt_addr,
							   tvt_size,
							   start_packet);
			} else if (rist_ctrl.plat_state == RIST_CTRL_READY) {
				ret = 0;
			} else {
				ret = -EBUSY;
			}
		} else {
			ret = -EAUTH;
		}
	} else {
		ret = -EAUTH;
	}

	return ret;
}

/**
 * @brief Report the platform level and per controller level status
 *
 * Report the top level and per controller status
 *
 * @param [in] mpidr		CPU for which status is being requested
 * @param [out] ist_status	HW sequencer status for the sequencer
 *				corresponding to the specified CPU when
 *				platform is in READY state. Packed status
 *				of both controllers when platform is in
 *				DIAG_DONE state.
 *
 * @return status of setup
 * @retval 0 if diagnostic initialization has completed
 * @retval EBUSY if diagnostic initialization is ongoing
 * @retval -1 if there is no status to report
 */
int32_t rist_ctrl_get_status(uint64_t mpidr, uint64_t *ist_status)
{
	int32_t ret;
	uint32_t id = rist_ctrl_by_mpidr(mpidr);

	switch (rist_ctrl.plat_state) {
	case RIST_CTRL_RESET:
		/* no status to report */
		ret = -EPERM;
		break;
	case RIST_CTRL_DIAG_PASS:
		/* transition platform status to READY and report pass */
		rist_ctrl.per_ctrl_state[RIST_CTRL_ID_0] = RIST_CTRL_READY;
		rist_ctrl.per_ctrl_state[RIST_CTRL_ID_1] = RIST_CTRL_READY;
		*ist_status = (rist_ctrl.per_ctrl_status[RIST_CTRL_ID_1] << 32) |
			      rist_ctrl.per_ctrl_status[RIST_CTRL_ID_0];
		/* clear controller status after reporting */
		rist_ctrl.per_ctrl_status[RIST_CTRL_ID_0] = RIST_SEQ_STATUS_INVALID;
		rist_ctrl.per_ctrl_status[RIST_CTRL_ID_1] = RIST_SEQ_STATUS_INVALID;
		rist_ctrl.plat_state = RIST_CTRL_READY;
		ret = 0;
		break;
	case RIST_CTRL_DIAG_START:
		/* Diag not complete on all controllers, report busy */
		ret = -EBUSY;
		break;
	case RIST_CTRL_READY:
		/*
		 * platform is ready to handle IST requests, now check
		 * controller states to make sure there is no ongoing RIST on
		 * any controller.
		 */
		if (id < RIST_CTRL_ID_CNT) {
			if (rist_ctrl.per_ctrl_state[id] == RIST_CTRL_TRIGGER_START) {
				/* RIST is ongoing, report busy */
				ret = -EBUSY;
			} else if (rist_ctrl.per_ctrl_state[id] == RIST_CTRL_TRIGGER_DONE) {
				/* RIST is complete, read the status */
				*ist_status = rist_ctrl.per_ctrl_status[id];
				rist_ctrl.per_ctrl_state[id] = RIST_CTRL_READY;
				/* clear contrller status after reporting */
				rist_ctrl.per_ctrl_status[id] =
							RIST_SEQ_STATUS_INVALID;
				ret = 0;
			} else if (rist_ctrl.per_ctrl_state[id] == RIST_CTRL_READY) {
				/* nothing to report */
				ret = -EPERM;
			} else {
				/* should never get here */
				ERROR("RIST: Invalid Controller State Detected\n");
				ret = -EINVAL;
			}
		} else {
			/* invalid mpidr sent */
			ERROR("RIST: Invalid Controller\n");
			ret = -EINVAL;
		}
		break;
	default:
		/* should never get here */
		ret = -EINVAL;
	}

	return ret;
}

/**
 * @brief Top level interrupt handler for handling all RIST related interrupts
 *
 * @param [in] irq	Interrupt Request ID
 */
void rist_ctrl_irq_handler(unsigned int irq)
{
	if (irq == TEGRA264_RIST_COMPLETE_IRQ_0 ||
	    irq == TEGRA264_RIST_COMPLETE_IRQ_1) {
		rist_ctrl_complete_handler(irq);
	} else if (irq == TEGRA264_RIST_TRIGGER_IRQ_0 ||
		   irq == TEGRA264_RIST_TRIGGER_IRQ_1) {
		rist_ctrl_trigger_handler(irq);
	} else {
		assert(1);
	}
}

/**
 * @brief Trigger RIST on the current core
 *
 * @param [in] tid	Test ID to be programmed into the HW controller
 */
int32_t rist_ctrl_trigger(uint64_t tid, uint32_t clock_src)
{
	int32_t ret = 0;

	/* RIST fuses have been checked before calling this function */
	if (rist_ctrl.plat_state == RIST_CTRL_READY) {
		uint32_t id = rist_ctrl_my_id();
		assert(id < RIST_CTRL_ID_CNT);
		if (rist_ctrl.per_ctrl_state[id] == RIST_CTRL_READY) {
			tid_packet_t *tid_packet = rist_tid_get_tid_packet(
							tid, clock_src);
			if (tid_packet != NULL) {
				const uint32_t core = plat_my_core_pos();

				/* update the states */
				rist_ctrl.per_ctrl_state[id] =
						RIST_CTRL_TRIGGER_START;
				/* keep track of core under test */
				rist_seq_mpidr_under_test[id] = read_mpidr();
				/* program TID */
				rist_ctrl_tid_config(id, tid, tid_packet);
				/* reroute TRIGGER and COMPLETE IRQ */
				rist_ctrl_irq_prog(id);
				/*
				 * set the affinity to OFF so that core can be
				 * powered on later after RIST is completed.
				 */
				psci_set_aff_info_state_by_idx(core,
							       AFF_STATE_OFF);
				if ((psci_spd_pm != NULL) &&
					(psci_spd_pm->svc_off != NULL)) {
					ret = psci_spd_pm->svc_off(0);
					assert(ret == 0);
				}
				plat_rist_log_event(id, RIST_EVENT_TRIGGER_START);
				/*
				 * put core in RIST CC7 mode this function
				 * will not return
				 */
				rist_ctrl_rist_cc7_enter();
				/* should not reach here */
				panic();
			} else {
				ret = -EINVAL;
			}
		}
	} else {
		/* not configured */
		ret = -ENXIO;
	}

	return ret;
}
