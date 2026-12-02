/*
 * Copyright (c) 2022-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch.h>
#include <arch_helpers.h>
#include <assert.h>
#include <inttypes.h>
#include <stdbool.h>
#include <string.h>
#include <utils.h>

#include <bpmp_ipc.h>
#include <common/bl_common.h>
#include <common/debug.h>
#include <context.h>
#include <drivers/arm/dsu.h>
#include <drivers/arm/gicv3.h>
#include <lib/el3_runtime/context_mgmt.h>
#include <lib/mmio.h>
#include <lib/psci/psci.h>
#include <lib/psci/psci_lib.h>
#include <memctrl_v2.h>
#include <neoverse_poseidon.h>
#include <plat/common/platform.h>
#include <psc_mailbox.h>
#include <se.h>
#include <spinlock.h>
#include <tegra_platform.h>
#include <tegra_private.h>
#include <tegra_memauth.h>
#include <tegra_sivc.h>
#include <tegra264_private.h>
#include <tegra264_ras.h>
#include <tsc_sync.h>
#include <unified_logging.h>

#if defined(SPD_tzvaultd)
#include <tzvault.h>
#endif

/* state id mask */
#define TEGRA264_STATE_ID_MASK		0xFU

/* Global knob to simulate system suspend entry and exit */
extern bool tegra264_fake_system_suspend;

/* CPU Extended control EL1 register */
DEFINE_RENAME_SYSREG_RW_FUNCS(cpuectlr_el1, NEOVERSE_POSEIDON_CPUECTLR_EL1)

/* Lock to protect core_pair_clock_freq array */
static spinlock_t set_cpu_freq_lock;

/*
 * Array to store clock frequency for each core pair.
 * Only need to store half of the number of cores since a core pair
 * shares a frequency.
 */
static uint32_t core_pair_clock_freq[PLATFORM_CLUSTER_COUNT >> 1];

/*******************************************************************************
 * This helper function will set all the TZDRAM to 0
 ******************************************************************************/
static void tegra_clear_tzdram(void)
{
	int ret;

	const bl31_plat_params_t *params_from_bl2 = bl31_get_plat_params();
	uint64_t *tzdram_base_ptr = (uint64_t *)params_from_bl2->tzdram_base;
	uint64_t tzdram_size = params_from_bl2->tzdram_size;

#if defined(SPD_tzvaultd)
	/*
	 * TZVAULT is located at the end of the TZDRAM, so we need to subtract
	 * the size of the TZVAULT from the size of the TZDRAM.
	 */
	assert(tzdram_size >= TZVAULT_S_MAX_GLOBAL_CTX_SIZE);
	tzdram_size -= TZVAULT_S_MAX_GLOBAL_CTX_SIZE;
#endif

	/*
	 * Map the memory first, clean it and then unmap it.
	 */
	ret = mmap_add_dynamic_region((uintptr_t)tzdram_base_ptr, /* PA */
				(uintptr_t)tzdram_base_ptr, /* VA */
				tzdram_size, /* size */
				MT_MEMORY | MT_RW | MT_SECURE); /* attrs */
	assert(ret == 0);

#if defined(SPD_tzvaultd)
	zeromem((void *)((uintptr_t)tzdram_base_ptr + tzdram_size), TZVAULT_S_MAX_GLOBAL_CTX_SIZE);
	flush_dcache_range(((uintptr_t)tzdram_base_ptr + tzdram_size), TZVAULT_S_MAX_GLOBAL_CTX_SIZE);
#endif

	zeromem((void *)tzdram_base_ptr, tzdram_size);
	flush_dcache_range((uintptr_t)tzdram_base_ptr, tzdram_size);

	ret = mmap_remove_dynamic_region((uintptr_t)tzdram_base_ptr, tzdram_size);
	assert(ret == 0);
}

/*******************************************************************************
 * Platform handler to validate the current power state
 ******************************************************************************/
int32_t tegra_soc_validate_power_state(uint32_t power_state,
					psci_power_state_t *req_state)
{
	uint8_t state_id = (uint8_t)psci_get_pstate_id(power_state) & TEGRA264_STATE_ID_MASK;
	int32_t ret = PSCI_E_SUCCESS;

	switch (state_id) {
	case PSTATE_ID_CORE_POWERDN:
		req_state->pwr_domain_state[MPIDR_AFFLVL0] = state_id;
		break;
	default:
		ERROR("%s: unsupported state id (%d)\n", __func__, state_id);
		ret = PSCI_E_INVALID_PARAMS;
		break;
	}

	return ret;
}

/*******************************************************************************
 * Platform handler to enter CPU standby on the current MPIDR
 ******************************************************************************/
int32_t tegra_soc_cpu_standby(plat_local_state_t cpu_state)
{
	/* Enter CPU idle */

	return PSCI_E_SUCCESS;
}

/*******************************************************************************
 * Platform handler to enter CPU suspend on the current MPIDR
 ******************************************************************************/
int32_t tegra_soc_pwr_domain_suspend(const psci_power_state_t *target_state)
{
	const plat_local_state_t *pwr_domain_state;
	uint8_t stateid_afflvl0, stateid_afflvl2;

	pwr_domain_state = target_state->pwr_domain_state;

	stateid_afflvl0 = pwr_domain_state[MPIDR_AFFLVL0] &
				TEGRA264_STATE_ID_MASK;
	stateid_afflvl2 = pwr_domain_state[PLAT_MAX_PWR_LVL] &
				TEGRA264_STATE_ID_MASK;

	if (stateid_afflvl0 == PSTATE_ID_CORE_POWERDN) {
		/*
		 * before entering CC7 suspend, we need to configure the wake timer which
		 * will wake up the CPU core when it's expired.
		 */
		t264_program_wake_timer();
	}

	/* for SC7, ATF needs to notify PSC-FW */
	if ((stateid_afflvl2 == PSTATE_ID_SOC_POWERDN) &&
	    (tegra264_fake_system_suspend == false)) {
			tegra_psc_notify_sc7_entry();
	}

	return PSCI_E_SUCCESS;
}

/*******************************************************************************
 * Helper function to check if this is the last ON CPU in the cluster
 ******************************************************************************/
static bool tegra_last_on_cpu_in_cluster(const plat_local_state_t *states,
			uint32_t ncpu)
{
	plat_local_state_t target;
	bool last_on_cpu = true;
	uint32_t num_cpus = ncpu;

	for (uint32_t pos = 0; pos < num_cpus; pos++) {
		target = states[pos];
		if (target != PLAT_MAX_OFF_STATE) {
			last_on_cpu = false;
		}
	}

	return last_on_cpu;
}

/*******************************************************************************
 * Helper function to get target power state for the cluster
 ******************************************************************************/
static plat_local_state_t tegra_get_afflvl1_pwr_state(const plat_local_state_t *states,
			uint32_t ncpu)
{
	/*
	 * Each cluster contains only 1 core. the core position within
	 * cluster is always 0. For the purpose of power state keeping,
	 * treat cluster position as core position
	 */
	uint32_t core_pos = MPIDR_AFFLVL2_VAL((uint32_t)read_mpidr());
	plat_local_state_t target = states[core_pos];

	/* CPU off */
	if (target == PLAT_MAX_OFF_STATE) {

		/* Enable cluster powerdn from last CPU in the cluster */
		if (tegra_last_on_cpu_in_cluster(states, ncpu)) {

			/* Enable CC6 state and turn off wake mask */

		} else {

			/* Turn off wake_mask */
			target = PSCI_LOCAL_STATE_RUN;
		}
	}

	return target;
}

/*******************************************************************************
 * Platform handler to calculate the proper target power level at the
 * specified affinity level
 ******************************************************************************/
plat_local_state_t tegra_soc_get_target_pwr_state(uint32_t lvl,
					     const plat_local_state_t *states,
					     uint32_t ncpu)
{
	plat_local_state_t target = PSCI_LOCAL_STATE_RUN;
	uint32_t cpu = plat_my_core_pos();

	/* System Suspend */
	if ((lvl == (uint32_t)MPIDR_AFFLVL2) && (states[cpu] == PSTATE_ID_SOC_POWERDN)) {
		target = PSTATE_ID_SOC_POWERDN;
	}

	/* CPU off, CPU suspend */
	if (lvl == (uint32_t)MPIDR_AFFLVL1) {
		target = tegra_get_afflvl1_pwr_state(states, ncpu);
	}

	/* target cluster/system state */
	return target;
}

/*******************************************************************************
 * Platform Handler called when a power domain is about to be suspended.
 ******************************************************************************/
int32_t tegra_soc_pwr_domain_suspend_pwrdown_early(const psci_power_state_t *target_state)
{
	return PSCI_E_NOT_SUPPORTED;
}

#if CTX_INCLUDE_PAUTH_REGS
static void tegra_soc_pauth_context_save(struct pauth *pauth_ctx)
{
	write_ctx_reg(pauth_ctx, CTX_PACIAKEY_LO, read_apiakeylo_el1());
	write_ctx_reg(pauth_ctx, CTX_PACIAKEY_HI, read_apiakeyhi_el1());
	write_ctx_reg(pauth_ctx, CTX_PACIBKEY_LO, read_apibkeylo_el1());
	write_ctx_reg(pauth_ctx, CTX_PACIBKEY_HI, read_apibkeyhi_el1());
	write_ctx_reg(pauth_ctx, CTX_PACDAKEY_LO, read_apdakeylo_el1());
	write_ctx_reg(pauth_ctx, CTX_PACDAKEY_HI, read_apdakeyhi_el1());
	write_ctx_reg(pauth_ctx, CTX_PACDBKEY_LO, read_apdbkeylo_el1());
	write_ctx_reg(pauth_ctx, CTX_PACDBKEY_HI, read_apdbkeyhi_el1());
	write_ctx_reg(pauth_ctx, CTX_PACGAKEY_LO, read_apgakeylo_el1());
	write_ctx_reg(pauth_ctx, CTX_PACGAKEY_HI, read_apgakeyhi_el1());
}
#endif

/*******************************************************************************
 * Calculate SHA512 digest for TZSRAM region
 *
 * Parameters:
 *   None
 * Return:
 *   0: Success
 ******************************************************************************/
static int32_t tegra_soc_derive_tzsram_sha_digest(void)
{

#if ENABLE_SC7_MEM_DIGEST
	/*
	 * Steps for TZSRAM SHA digest:
	 * 1. Trampoline code copied to TZSRAM end (at boot)
	 * 2. Cache flush
	 * 3. TZSE setup (power & clock)
	 * 4. TZSRAM hash regs settings
	 * 5. Flush caches
	 * 6. Disable MMU
	 * 7. Jump to trampoline
	 */

	uint64_t tzsram_base = TEGRA_AON_TZRAM_BASE;
	/* Skip the last 1K trampoline code for SHA digest */
	uint64_t tzsram_size = TEGRA_TZSRAM_USABLE_MEMORY_SIZE;
	void (*func_ptr)() = (void (*)())TEGRA_TRAMPOLINE_START_ADDR;

	VERBOSE("TZSRAM : base = 0x%lx with size 0x%lx\n", tzsram_base, tzsram_size);
	/* setup tzse registers before jump to trampoline code */
	tegra_se_calc_tzsram_hash(tzsram_base, tzsram_size);
	VERBOSE("Jump to the trampoline code\n");

	/*
	 * Clean and invalidate all data cache by set/way before jump to
	 * trampoline code
	 */
	dcsw_op_all(DCCSW);

	disable_mmu_el3();
	func_ptr();
#endif

	return 0;
}

/*******************************************************************************
 * DRAM regions descriptor structure for storing integrity information
 *   tzdram_hash_suspend: hash values for TZDRAM before suspend (16 entries)
 *   tzdram_hash_resume: hash values for TZDRAM after resume (16 entries)
 ******************************************************************************/
#if ENABLE_SC7_MEM_DIGEST
static struct dram_regions_descriptor *dram_integrity_data =
	(struct dram_regions_descriptor *) DRAM_AUTH_PARAM_ADDR;
#endif

/*******************************************************************************
 * Calculate SHA512 digest for TZDRAM region
 * Do nothing if SC7_MEM_DIGEST is disabled.
 *
 * Parameters:
 *   None
 * Return:
 *   None
 ******************************************************************************/
#if ENABLE_SC7_MEM_DIGEST
static void tegra_generate_tzdram_sha_digest(void)
{
	/* Get the tzdram information from boot parameters */
	const bl31_plat_params_t *plat_params;
	void *p_hash_results;
	uint64_t tzdram_base;
	uint64_t tzdram_size;

	plat_params = bl31_get_plat_params();
	p_hash_results = &dram_integrity_data->tzdram_hash_suspend[0];

	tzdram_base = plat_params->tzdram_base;
	tzdram_size = plat_params->tzdram_size;

	tegra_se_calc_tzdram_hash(tzdram_base, tzdram_size,
					(void *) p_hash_results);
}
#endif

/*******************************************************************************
 * Platform Handler called at the end of the power domain suspend sequence.
 ******************************************************************************/
int32_t tegra_soc_pwr_domain_power_down_wfi(const psci_power_state_t *target_state)
{
	uint32_t socket_num = MPIDR_AFFLVL3_VAL(read_mpidr());
	uint32_t core_num = MPIDR_AFFLVL2_VAL(read_mpidr());
	uint32_t val;
	int32_t ret;
	uint8_t stateid_afflvl0 = target_state->pwr_domain_state[MPIDR_AFFLVL0] &
					TEGRA264_STATE_ID_MASK;
	uint8_t stateid_afflvl2 = target_state->pwr_domain_state[PLAT_MAX_PWR_LVL] &
					TEGRA264_STATE_ID_MASK;

#if CTX_INCLUDE_PAUTH_REGS
	/*
	 * PSCI suspend doesn't expect to save any system registers across
	 * suspend and accordingly clears out the NS context, this clears out
	 * the PAUTH registers that were saved on entry. Redo the save here
	 * as we want PAUTH registers to be persistent across suspend states.
	 * Before performing save, retrieve pauth context.
	 */
	struct cpu_context *ns_ctx = cm_get_context(NON_SECURE);
	assert(ns_ctx != NULL);
	struct pauth *pauth_ctx = get_pauth_ctx(ns_ctx);
	tegra_soc_pauth_context_save(pauth_ctx);
#endif

#if TEGRA264_ENABLE_FAKE_SYSTEM_SUSPEND
	uint32_t rmr_el3;

	/*
	 * If we are in fake system suspend mode, ensure we start doing
	 * procedures that help in looping back towards system suspend exit
	 * instead of calling WFI by requesting a warm reset.
	 */

	if ((stateid_afflvl2 == PSTATE_ID_SOC_POWERDN) &&
	    (tegra264_fake_system_suspend == true)) {

		rmr_el3 = read_rmr_el3();
		write_rmr_el3(rmr_el3 | RMR_WARM_RESET_CPU);
		wfi();

		/* Never return here */
		panic();
	}
#endif

	if (stateid_afflvl0 == PSTATE_ID_CORE_POWERDN ||
		(stateid_afflvl2 == PSTATE_ID_SOC_POWERDN)) {
		/*
		 * since psci lib calls this function for CPU off as well as
		 * suspend, there is no need to reprogram the DSU again since
		 * it has already been done during pwr_domain_off
		 */
		ret = dsu_ppu_core_power_off(socket_num, core_num,
				PWR_DYN_EN_BIT | PWR_POLICY_OFF,
				PWR_DYN_EN_BIT | PWR_POLICY_OFF);
		if (ret != 0) {
			ERROR("Failing to power off CPU %u in socket %u\n",
							core_num, socket_num);
			return PSCI_E_INTERN_FAIL;
		}

#if RAS_EXTENSION
		/* RAS control for suspend entry */
		tegra264_core_ras_disable();
#endif
	}

	/*
	 * The SC7 entry request is sent by ATF to BPMP-FW, which will then
	 * power off CPU rail and finish its own entry sequence
	 */
	if (stateid_afflvl2 == PSTATE_ID_SOC_POWERDN) {
		/* Lock the PPU to enable dynamic mode power transitions */
		dsu_ppu_lock(socket_num, core_num);

		/* initialise communication channel with BPMP */
		ret = tegra_bpmp_ipc_init(1U);
		assert(ret == 0);

		/* Enable SE clock before generating TZDRAM digest */
		ret = tegra_bpmp_ipc_enable_clock(TEGRA264_CLK_SEU1);
		assert(ret == 0);

#if ENABLE_DRAM_AUTH
		/* Perform dram integrity checks via HSS */
		tegra264_check_dram_integrity();
		PUBLISH_PROGRESS_CODE(PROGRESS_SC7_DRAM_AUTH_DONE);
#endif

#if ENABLE_SC7_MEM_DIGEST
		/* Calculate SHA512 digest for TZDRAM */
		tegra_generate_tzdram_sha_digest();
#endif

		/*
		 * Before executing wfi instruction to enter SC7 state,
		 * the ARM Trusted Firmware shall confirm that the PSC/OESP
		 * has completed its SC7 entry sequence.
		 */
		tegra_psc_wait_for_ack();
		PUBLISH_PROGRESS_CODE(PROGRESS_SC7_GOT_PSC_ACK_DONE);

		/* Allow BPMP write access to AON-TZSRAM powergate controls */
		val = mmio_read_32(TEGRA_AON_FABRIC_FIREWALL_BASE +
					AON_FIREWALL_2_ARF_0_WRITE_CTL);
		val |= WRITE_CTL_MSTRID_BPMP_FW_BIT;
		val |= WRITE_CTL_MSTRID_TZ_BIT;
		mmio_write_32(TEGRA_AON_FABRIC_FIREWALL_BASE +
					AON_FIREWALL_2_ARF_0_WRITE_CTL, val);
		val = mmio_read_32(TEGRA_AON_FABRIC_FIREWALL_BASE +
					AON_FIREWALL_2_ARF_0_CTL);
		val |= ARF_CTL_OWNER_BPMP_FW;
		mmio_write_32(TEGRA_AON_FABRIC_FIREWALL_BASE +
					AON_FIREWALL_2_ARF_0_CTL, val);

		tegra_bpmp_ipc_system_suspend();
		PUBLISH_PROGRESS_CODE(PROGRESS_SC7_ENTRY_FLOW_DONE);
	}

	/* Disable console if we are entering deep sleep. */
	if (target_state->pwr_domain_state[PLAT_MAX_PWR_LVL] ==
			PSTATE_ID_SOC_POWERDN) {
		INFO("%s: complete. Entering System Suspend...\n", __func__);
		console_flush();
		console_switch_state(0);

#if ENABLE_TSC_CLK_GLITCH_WAR
		/* workaround for univ_sec_clk glitch during SC7 */
		tegra264_wa_univ_sec_clk_glitch();
#endif

		/*
		 * Call the chip trampoline code for TZSRAM SHA caculations
		 * It's no return and directly enter into wfi state within
		 * the trampoline code.
		 */
		tegra_soc_derive_tzsram_sha_digest();
	}

	return PSCI_E_SUCCESS;
}

/*******************************************************************************
 * Helper function to manage core frequency (set to min or restore saved frequency)
 * for power-on: saves current NDIV freq_req value and restores value
 * for power-off: saves current NDIV freq_req value and sets to fmin
 ******************************************************************************/
static void tegra264_set_core_freq(uint32_t core_num, uint32_t socket_num,
				   uint32_t freq)
{
	uint32_t first_core = core_num & (uint32_t)GENMASK(31, 1);
	uint32_t clk_freq_index = first_core >> 1;
	int ret;

	if (tegra_platform_is_silicon()) {

		assert(core_num < (uint32_t)PLATFORM_CLUSTER_COUNT);
		assert(socket_num < (uint32_t)PLATFORM_SOCKET_COUNT);

		spin_lock(&set_cpu_freq_lock);

		/* Check status of both cores in the pair */
		if (psci_get_number_of_on_cpus(first_core, first_core + 1U) == 1U) {

			uint32_t offset = PER_CORE_FREQ_REQ_OFFSET(core_num);
			uint64_t addr = (TEGRA_MMCRAB_PER_CORE_FREQ_REQ +
				offset + TEGRA_REMOTE_CHIP_MEM_OFFSET(socket_num));

			/* Map TEGRA_MMCRAB_PER_CORE_FREQ_REQ for core pair */
			ret = mmap_add_dynamic_region(addr, addr, 0x1000U,
				MT_NS | MT_RW | MT_EXECUTE_NEVER);
			assert(ret == 0);

			/* Save previous clock_freq for core_pair */
			core_pair_clock_freq[clk_freq_index] = MAX(24U, mmio_read_32(addr));

			/* Set frequency for core pair */
			mmio_write_32(addr, freq);

			/* Unmap TEGRA_MMCRAB_PER_CORE_FREQ_REQ for core pair */
			ret = mmap_remove_dynamic_region(addr, 0x1000U);
			assert(ret == 0);
		}

		spin_unlock(&set_cpu_freq_lock);
	}
}

/*******************************************************************************
 * Trigger SGI to power on the target CPU after dynamic power off
 ******************************************************************************/
static void tegra_soc_raise_cpu_on_sgi(u_register_t target_mpidr)
{
	uint32_t target_cpu = plat_core_pos_by_mpidr(target_mpidr);

	/* Configure SGI 14 as a Group 0 (secure) interrupt for the target CPU */
	gicv3_set_interrupt_type(TEGRA264_SGI_14_IRQ, target_cpu, INTR_GROUP0);

	/*
	 * Set the interrupt priority to match the platform watchdog priority
	 * This is largely superficial as the interrupt is disabled as soon
	 * as the CPU powers on from the wake event.
	 */
	gicv3_set_interrupt_priority(TEGRA264_SGI_14_IRQ, target_cpu,
				PLAT_TEGRA_WDT_PRIO);

	/* Enable SGI 14 interrupt for the target CPU */
	gicv3_enable_interrupt(TEGRA264_SGI_14_IRQ, target_cpu);

	/* Trigger the CPU ON SGI 14 */
	gicv3_raise_sgi(TEGRA264_SGI_14_IRQ, GICV3_G0, target_mpidr);
}

/*******************************************************************************
 * Platform handler to power on a given MPIDR
 ******************************************************************************/
int32_t tegra_soc_pwr_domain_on(u_register_t mpidr)
{
	uint64_t target_cpu = plat_core_pos_by_mpidr(mpidr);
	uint32_t socket_num = MPIDR_AFFLVL3_VAL(mpidr);
	uint32_t core_num = MPIDR_AFFLVL2_VAL(mpidr);
	int ret;

	if (!plat_is_secondary_present(mpidr) || (target_cpu >= PLATFORM_CORE_COUNT)) {
		ERROR("%s: unsupported CPU 0x%" PRIx64 "\n", __func__ , mpidr);
		return PSCI_E_INTERN_FAIL;
	}

	if (!dsu_ppu_is_pwr_dyn_mode_enabled(socket_num, core_num)) {
		/*
		 * DSU is in static mode so program the PPU to power on the
		 * target CPU. Note DSU will be in static mode only on cold
		 * reset.
		 */
		ret = dsu_ppu_core_power_on(socket_num, core_num, PWR_POLICY_ON,
					PWR_POLICY_ON);
		if (ret < 0) {
			ERROR("%s: DSU PPU did not power on core %ld\n", __func__, mpidr);
			return PSCI_E_INTERN_FAIL;
		}
	} else {
		/*
		 * DSU is in dynamic mode which will be the case every time
		 * other than the cold reset. CPU would have been powered off
		 * in dynamic mode with the lock bit set, so first unlock the
		 * DSU so that it can wake up from an interrupt.
		 */
		dsu_ppu_unlock(socket_num, core_num);
		tegra_soc_raise_cpu_on_sgi(mpidr);
	}

	/*
	 * Restore clock frequency from before core was offlined
	 * only if core has been offlined previously
	 */
	if (core_pair_clock_freq[core_num >> 1] != 0U) {
		tegra264_set_core_freq(core_num, socket_num,
			core_pair_clock_freq[core_num >> 1]);
	}

	PUBLISH_PROGRESS_CODE(PROGRESS_POWER_ON_DONE);

	return PSCI_E_SUCCESS;
}

/*******************************************************************************
 * Platform handler to complete the power on sequence on the target MPIDR
 ******************************************************************************/
int32_t tegra_soc_pwr_domain_on_finish(const psci_power_state_t *target_state)
{
	uint8_t stateid_afflvl0 = target_state->pwr_domain_state[MPIDR_AFFLVL0];
	uint8_t stateid_max_lvl = target_state->pwr_domain_state[PLAT_MAX_PWR_LVL];
	unsigned int cpu = plat_my_core_pos();
	uint32_t socket_num = MPIDR_AFFLVL3_VAL(read_mpidr());
	uint32_t core_num = MPIDR_AFFLVL2_VAL(read_mpidr());
	int32_t ret = 0;

#if defined(ENABLE_ATOMIC_STORE_NEAR) && ENABLE_ATOMIC_STORE_NEAR
	uint64_t val64 = read_cpuectlr_el1();
	write_cpuectlr_el1(val64 | NEOVERSE_POSEIDON_CPUECTLR_EL1_BIT_31);
#endif

	/*
	 * If the CPU ON SGI is pending, then clear it before proceeding
	 * with the boot
	 */
	if (dsu_ppu_is_pwr_dyn_mode_enabled(socket_num, core_num) &&
		tegra_gicv3_is_interrupt_pending(TEGRA264_SGI_14_IRQ)) {
		gicv3_clear_interrupt_pending(TEGRA264_SGI_14_IRQ, cpu);
	}

	if (stateid_afflvl0 == PSTATE_ID_CORE_POWERDN) {
		/*
		 * First, disable per-core wake timer. This needs to be done
		 * to prevent the timer from expiring, which will then cause
		 * an unhandled exception.
		 */
		t264_disable_wake_timer();
		/*
		 * Then, the ARM ARCH timer needs to be restored, so that
		 * OS and other software components can still function.
		 */
		t264_restore_arch_timers();
	} else if (stateid_max_lvl == PSTATE_ID_SOC_POWERDN) {

		/* reprogram the carveouts */
		plat_memctrl_program_gsc();

		/* reprogram CPU reset vector */
		plat_secondary_setup();
		/*
		 * When chip resumes from SC7 suspend, the BPMP-FW tries to
		 * resync channel state after IVC channel is zero'ed out.
		 * As such, the ATF needs to sync the channel state as well.
		 * Otherwise, BPMP-FW would get stuck in SYNC mode, and can't
		 * enter EST mode, so further communication between ATF and
		 * BPMP-FW would be impossible.
		 */
		if (tegra264_fake_system_suspend == false) {
			uint32_t socket;
			for (socket = 0U; socket < t264_get_socket_count(); socket++) {
				tegra_bpmp_ipc_channel_sync(socket);
			}
		}
		PUBLISH_PROGRESS_CODE(PROGRESS_POWER_ON_BPMP_IPC_SYNC_DONE);

#if DRAM_PATROLLING_SUPPORT
		/* Check if FSI-FW is loaded before notifications */
		if (tegra_fsi_fw_is_loaded()) {
			/* Init hss engine registers that are scr protected */
			tegra264_hss_patrol_scrubbing_init();
			/* Grant the HSS permission to FSI */
			tegra264_fsi_modify_hss_access(GRANT_FSI_ACCESS_TO_HSS);
			/* notify FSI-FW to start DRAM patrolling */
			tegra264_fsi_notify_hss_ready(TEGRA_ATF_FSI_REQ_BASE, FSI_TZ_MSG_HSS_IS_IDLE);

			/* wait for ack */
			tegra264_fsi_wait_for_ack(TEGRA_ATF_FSI_RSP_BASE, FSI_TZ_MSG_HSS_IS_IDLE);
		}
#endif

#if RAS_EXTENSION
		/*
		 * Initialize common RAS nodes that are not specific
		 * core/clusters. This includes all UCF nodes, all switch
		 * network nodes, bridge nodes for iGPU, and GIC FMU. This
		 * also configures global RAS MUX and registers exception
		 * handler.
		 */
		tegra264_ras_init_common();
#endif
		/* initialise communication channel with BPMP */
		ret = tegra_bpmp_ipc_init(1U);
		assert(ret == 0);

		/* Disasble SE clock after SC7 exit */
		ret = tegra_bpmp_ipc_disable_clock(TEGRA_CLK_SE);
		assert(ret == 0);
	} else {
#if RAS_EXTENSION
		/*
		 * Currently there are open issues when accessing RAS MUX
		 * from non-boot CPU in simulation, so temporarily restrict
		 * this to silicon platform
		 */
		if (tegra_platform_is_silicon()) {
			tegra264_enable_per_core_ras(read_mpidr_el1());
		}
#endif
	}

#if RAS_EXTENSION
	/* Enable RAS for CPU */
	tegra264_core_ras_enable();
#endif

	/* Program CPUECTLR_EL1 for QoS settings */
	uint64_t val = read_cpuectlr_el1();
	val |= (NEOVERSE_POSEIDON_CPUECTLR_EL1_BIT_0 |
		NEOVERSE_POSEIDON_CPUECTLR_EL1_DCC_ENB_ALL);
	write_cpuectlr_el1(val);

	PUBLISH_PROGRESS_CODE(PROGRESS_POWER_ON_FINISH_DONE);

	return PSCI_E_SUCCESS;
}

/*******************************************************************************
 * Platform handler to power off current MPIDR
 ******************************************************************************/
int32_t tegra_soc_pwr_domain_off(const psci_power_state_t *target_state)
{
	uint64_t target_mpidr = read_mpidr();
	uint32_t socket_num = MPIDR_AFFLVL3_VAL(target_mpidr);
	uint32_t core_num = MPIDR_AFFLVL2_VAL(target_mpidr);
	uint32_t target_cpu = plat_core_pos_by_mpidr(target_mpidr);
	int ret;

	(void)target_state;

#if RAS_EXTENSION
	/*
	 * Currently there are open issues when accessing RAS MUX from
	 * non-boot CPU in simulation, so disable per-core RAS MUX on
	 * silicon platform only.
	 */
	if (tegra_platform_is_silicon()) {
		tegra264_disable_per_core_ras(read_mpidr_el1());
	}
#endif

	/* Turn off current CPU and put DSU in dynamic mode */
	ret = dsu_ppu_core_power_off(socket_num, core_num, PWR_DYN_EN_BIT |
					PWR_POLICY_OFF, PWR_DYN_EN_BIT |
					PWR_POLICY_OFF);
	if (ret < 0) {
		ERROR("%s: DSU PPU did not power off core %d\n", __func__,
			target_cpu);
		return PSCI_E_DENIED;
	}

	/* Lock the PPU to enable dynamic mode power transitions */
        dsu_ppu_lock(socket_num, core_num);

#if RAS_EXTENSION
	/* RAS control for suspend entry */
	tegra264_core_ras_disable();
#endif

	/* ensure all the sequence above has completed */
	dsbsy();
	isb();

	/*
	 * When both cores in a cluster pair are offline, reduce
	 * their shared frequency to fmin for power savings
	 */
	tegra264_set_core_freq(core_num, socket_num, 24U);

	PUBLISH_PROGRESS_CODE(PROGRESS_POWER_OFF_DONE);

	return PSCI_E_SUCCESS;
}

/*******************************************************************************
 * Platform handler to power off the system
 ******************************************************************************/
__dead2 void tegra_soc_prepare_system_off(void)
{
	/* Send shutdown opcode to HPSE and OESP_SB */
	tegra_psc_notify_shutdown_entry();

	/* Clear TZDRAM */
	tegra_clear_tzdram();

	/* System power off */
	tegra_bpmp_ipc_system_shutdown(TEGRA_SYSTEM_OFF);
	PUBLISH_PROGRESS_CODE(PROGRESS_PREPARE_SYS_OFF_DONE);

	wfi();

	/* wait for the system to power down */
	for (;;) {
		;
	}
}

/*******************************************************************************
 * Platform handler to reset the system
 ******************************************************************************/
int32_t tegra_soc_prepare_system_reset(void)
{
	/* Clear TZDRAM */
	tegra_clear_tzdram();

	/* System reboot */
	tegra_bpmp_ipc_system_shutdown(TEGRA_SYSTEM_RESET);
	PUBLISH_PROGRESS_CODE(PROGRESS_PREPARE_SYS_RESET_DONE);

	return PSCI_E_SUCCESS;
}
