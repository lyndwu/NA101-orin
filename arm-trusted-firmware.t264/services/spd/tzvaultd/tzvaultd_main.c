/*
 * Copyright (c) 2019-2023, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/*******************************************************************************
 * This is the Secure Payload Dispatcher (SPD). The dispatcher is meant to be a
 * plug-in component to the Secure Monitor, registered as a runtime service. The
 * SPD is expected to be a functional extension of the Secure Payload (SP) that
 * executes in Secure EL1. The Secure Monitor will delegate all SMCs targeting
 * the Trusted OS/Applications range to the dispatcher. The SPD will either
 * handle the request locally or delegate it to the Secure Payload. It is also
 * responsible for initialising and maintaining communication with the SP.
 ******************************************************************************/
#include <arch_helpers.h>
#include <arch/aarch64/arch_features.h>
#include <assert.h>
#include <bl31/bl31.h>
#include <lib/el3_runtime/context_mgmt.h>
#include <common/debug.h>
#include <errno.h>
#include <plat/common/platform.h>
#include <common/runtime_svc.h>
#include <lib/smccc.h>
#include <tzvault.h>
#include "tzvaultd_private.h"

/* IW context validation */
CASSERT(sizeof(struct context_per_world) <= TZVAULT_NS_CTX_SIZE,
                assert_valid_per_world_context_size);

CASSERT(sizeof(struct context_per_world) <= TZVAULT_S_CTX_SIZE,
                assert_valid_per_world_context_size);

/* IW nonsecure context */
CASSERT(TZVAULT_NS_CTX_OFFSET == __builtin_offsetof(struct global_context_nonsecure, non_secure), \
		assert_tzvault_ns_ctx_offset_mismatch);

CASSERT(TZVAULT_NS_MPIDR_MAP_OFFSET == __builtin_offsetof(struct global_context_nonsecure, mpidr_map), \
		assert_tzvault_ns_mpidr_map_offset_mismatch);

CASSERT(TZVAULT_NS_IW_SHMEM_PA_OFFSET == __builtin_offsetof(struct global_context_nonsecure, iw_shmem_pa), \
		assert_tzvault_iw_shmem_pa_offset_mismatch);


CASSERT(((sizeof(uint64_t) * TZVAULT_IW_MAX_CPUS) <= TZVAULT_NS_MPIDR_MAP_SIZE), \
		assert_valid_tzvault_ns_mpidr_map_size_mismatch);

CASSERT((TZVAULT_NS_CTX_SIZE + TZVAULT_NS_MPIDR_MAP_SIZE + \
	 TZVAULT_NS_IW_SHMEM_PA_SIZE) <= TZVAULT_NS_MAX_GLOBAL_CTX_SIZE,
	assert_valid_tzvault_per_nonsecure_world_context_size);

/* IW secure context */
CASSERT(TZVAULT_S_CTX_OFFSET == __builtin_offsetof(struct global_context_secure, secure), \
                assert_tzvault_s_ctx_offset_mismatch);

CASSERT(TZVAULT_S_CTX_SIZE <= TZVAULT_S_MAX_GLOBAL_CTX_SIZE, \
        assert_valid_tzvault_per_secure_world_context_size);

/* TZVAULT UID: RFC-4122 version 4 compliant */
DEFINE_SVC_UUID2(tzvault_uuid,
		 U(0xcc358ecd), U(0xf46c), U(0xa24d), U(0x80), U(0x98),
		 U(0xea), U(0x14), U(0xe8), U(0x6f), U(0x91), U(0x81));

/*******************************************************************************
 * Secure Payload state
 ******************************************************************************/
static tzvault_context_t tzvault_ctx;

/*******************************************************************************
 * A secure payload could be running in either S-EL1 or S-EL2. Following APIs
 * save/restore the registers for the appropriate exeception levels based on
 * the HW capabilities.
 ******************************************************************************/
static void tzvaultd_sp_ctxt_save(void)
{
	if (is_armv8_4_sel2_present()) {
		cm_el2_sysregs_context_save(SECURE);
	} else {
		cm_el1_sysregs_context_save(SECURE);
	}
}

static void tzvault_sp_ctxt_restore(void)
{
	if (is_armv8_4_sel2_present()) {
		cm_el2_sysregs_context_restore(SECURE);
	} else {
		cm_el1_sysregs_context_restore(SECURE);
	}
}

/*******************************************************************************
 * A switch to the secure world is always triggered from the NS-EL2, but when
 * the SP is running in S-EL1, EL3 needs to ensure S-EL1 registers are not
 * leaked to NS world after the world switch and therefore restores the NS-EL1
 * registers before doing the switch. The save/restore of NS-EL1 registers is
 * however not needed in the case when S-EL2 is supported as S-EL2 is supposed
 * to take care of preventing the leak of S-EL1 registers.
 ******************************************************************************/
static void tzvaultd_ns_ctxt_save(void)
{
	if (is_armv8_4_sel2_present()) {
		cm_el2_sysregs_context_save(NON_SECURE);
	} else {
		cm_el1_sysregs_context_save(NON_SECURE);
	}
}

static void tzvaultd_ns_ctxt_restore(void)
{
	if (is_armv8_4_sel2_present()) {
		cm_el2_sysregs_context_restore(NON_SECURE);
	} else {
		cm_el1_sysregs_context_restore(NON_SECURE);
	}
}
/*******************************************************************************
 * Given a secure payload entrypoint, register width, cpu id & pointer to a
 * context data structure, this function will create a secure context ready for
 * programming an entry into the secure payload.
 ******************************************************************************/
static void tzvaultd_init_tzvault_ep_state(struct entry_point_info *tzvault_ep,
		uint32_t rw, uint64_t pc, tzvault_context_t *ctx)
{
	uint32_t ep_attr, spsr;

	/* Passing a NULL context is a critical programming error */
	assert(ctx != NULL);
	assert(tzvault_ep != NULL);
	assert(pc != 0U);

	/* Associate this context with the current cpu */
	cm_set_context(&ctx->cpu_ctx, SECURE);
	ctx->state = TZVAULTD_INITIALIZING;

	/* init SPSR */
	spsr = SPSR_64(MODE_EL2, MODE_SP_ELX, DISABLE_ALL_EXCEPTIONS);

	/* initialise an entrypoint to set up the CPU context */
	ep_attr = SECURE;
	if ((read_sctlr_el3() & SCTLR_EE_BIT) != 0U) {
		ep_attr |= EP_EE_BIG;
	}
	SET_PARAM_HEAD((tzvault_ep), (PARAM_EP), (VERSION_1), (ep_attr));

	/*
	 * Do not trap Secure EL1 accesses to the Counter-timer Physical
	 * Secure timer registers to EL3
	 */
	EP_SET_ST(tzvault_ep->h.attr, EP_ST_ENABLE);

	/* secure payload entrypoint and SPSR info */
	tzvault_ep->pc = pc;
	tzvault_ep->spsr = spsr;
}

/*******************************************************************************
 * This function takes a TZVAULT context pointer and:
 * 1. Applies the S-EL1 system register context from ctx->cpu_ctx.
 * 2. Saves the current C runtime state (callee saved registers) on the stack
 *    frame and saves a reference to this state.
 * 3. Calls el3_exit() so that the EL3 system and general purpose registers
 *    from the ctx->cpu_ctx are used to enter the secure payload image.
 ******************************************************************************/
static uint64_t tzvaultd_synchronous_sp_entry(tzvault_context_t *ctx)
{
	uint64_t rc;

	/* Passing a NULL context is a critical programming error */
	assert(ctx != NULL);

	/* Apply the Secure EL1 system register context and switch to it */
	assert(cm_get_context(SECURE) == &ctx->cpu_ctx);

	tzvault_sp_ctxt_restore();

	cm_set_next_eret_context(SECURE);

	rc = tzvaultd_enter_sp(&ctx->c_rt_ctx);
#if DEBUG
	ctx->c_rt_ctx = 0;
#endif

	return rc;
}

/*******************************************************************************
 * This function takes a TZVAULT context pointer and:
 * 1. Saves the S-EL1/S-EL2 system register context to ctx->cpu_ctx.
 * 2. Restores the current C runtime state (callee saved registers) from the
 *    stack frame using reference to this state saved in tzvaultd_enter_sp().
 * 3. It does not need to save any general purpose or EL3 system register state
 *    as the generic smc entry routine should have saved those.
 ******************************************************************************/
static void tzvaultd_synchronous_sp_exit(tzvault_context_t *ctx)
{
	/* Passing a NULL context is a critical programming error */
	assert(ctx != NULL);

	/* Save the Secure EL1 system register context */
	assert(cm_get_context(SECURE) == &ctx->cpu_ctx);

	tzvaultd_sp_ctxt_save();

	assert(ctx->c_rt_ctx != 0U);
	tzvaultd_exit_sp(ctx->c_rt_ctx, 0U);

	/* Should never reach here */
	panic();
}

/*******************************************************************************
 * This function passes control to the Secure Payload image (BL32) for the first
 * time on the primary cpu after a cold boot. It assumes that a valid secure
 * context has already been created by tzvaultd_setup() which can be directly
 * used. This function performs a synchronous entry into the Secure payload.
 * The SP passes control back to this routine through a SMC.
 ******************************************************************************/
int32_t tzvaultd_init(void)
{
	entry_point_info_t *tzvault_entry_point;
	uint64_t err;

	INFO("%s: entry\n", __func__);

	/*
	 * Get information about the Secure Payload (BL32) image. Its
	 * absence is a critical failure.
	 */
	tzvault_entry_point = bl31_plat_get_next_image_ep_info(SECURE);
	assert(tzvault_entry_point != NULL);

	/*
	 * Create a context for the secure world
	 */
	cm_init_my_context(tzvault_entry_point);

#if TZVAULTD_OTHER_WORLD_FIQ_HANDLING
	/* Initialize other world interrupt handling */
	tzvaultd_init_fiq_handlers();
#endif

	/*
	 * Arrange for an entry into the test secure payload.
	 */
	err = tzvaultd_synchronous_sp_entry(&tzvault_ctx);
	if (err != 0U) {
		return 0;
	}

	/* success */
	tzvault_ctx.state = TZVAULTD_INIT_COMPLETE;

	INFO("%s: exit\n", __func__);
	return 1;
}

/*******************************************************************************
 * Secure Payload Dispatcher setup. The SPD finds out the SP entrypoint and type
 * (aarch32/aarch64) if not already known and initialises the context for entry
 * into the SP for its initialisation.
 ******************************************************************************/
int32_t tzvaultd_setup(void)
{
	entry_point_info_t *tzvault_ep_info;

	INFO("%s: enter\n", __func__);

	/* store boot CPU index for future reference */
	tzvault_ctx.cpu_idx = plat_my_core_pos();

	/*
	 * Get information about the Secure Payload (BL32) image. Its
	 * absence is a critical failure.
	 */
	tzvault_ep_info = bl31_plat_get_next_image_ep_info(SECURE);
	if (tzvault_ep_info == NULL) {
		WARN("No SP provided. Booting device without SP"
			" initialization. SMC`s destined for SP"
			" will return SMC_UNK\n");
		return 1;
	}

	/*
	 * If there's no valid entry point for SP, we return a non-zero value
	 * signalling failure initializing the service. We bail out without
	 * registering any handlers
	 */
	if (tzvault_ep_info->pc == 0U) {
		return 1;
	}

	/*
	 * Inspect the SP image's SPSR and determine it's execution state
	 * i.e whether AArch32 or AArch64.
	 */
	tzvaultd_init_tzvault_ep_state(tzvault_ep_info,
		(tzvault_ep_info->spsr >> MODE_RW_SHIFT) & MODE_RW_MASK,
		 tzvault_ep_info->pc,
		 &tzvault_ctx);

	/*
	 * All tzvault SPD initialization done. Now register our init function
	 * with BL31 for deferred invocation
	 */
	bl31_register_bl32_init(&tzvaultd_init);

	INFO("%s: exit\n", __func__);

	return 0;
}

static void tzvault_yield_cpu_to_ns(void *handle, uint32_t smc_fid,
		uint64_t x1, uint64_t x2, uint64_t x3)
{
	cpu_context_t *ns_cpu_context;
	gp_regs_t *cpu_gp_regs;

	/*
	 * This is a fresh request from the secure client.
	 * The parameters are in x1 and x2. Figure out which
	 * registers need to be preserved, save the secure
	 * state and send the request to the non-secure payload.
	 */
	assert(handle == cm_get_context(SECURE));

	/*
	 * Save the secure world context
	 */
	tzvaultd_sp_ctxt_save();

	/* Get a reference to the non-secure context */
	ns_cpu_context = cm_get_context(NON_SECURE);
	assert(ns_cpu_context != NULL);

	/*
	 * We are done stashing the non-secure context. Ask the
	 * secure payload to do the work now.
	 */
	tzvaultd_ns_ctxt_restore();
	cm_set_next_eret_context(NON_SECURE);

	/*
	 * Return parameters from TZVault to  the non-secure world
	 */
	cpu_gp_regs = get_gpregs_ctx(ns_cpu_context);
	write_ctx_reg(cpu_gp_regs, CTX_GPREG_X0, smc_fid);
	write_ctx_reg(cpu_gp_regs, CTX_GPREG_X1, x1);
	write_ctx_reg(cpu_gp_regs, CTX_GPREG_X2, x2);
	write_ctx_reg(cpu_gp_regs, CTX_GPREG_X3, x3);
}

static void tzvault_yield_cpu_to_sp(void *handle, uint32_t smc_fid,
		uint64_t x1, uint64_t x2, uint64_t x3)
{
	gp_regs_t *cpu_gp_regs;


	/*
	 * This is a fresh request from the non-secure client.
	 * The parameters are in x1 and x2. Figure out which
	 * registers need to be preserved, save the non-secure
	 * state and send the request to the secure payload.
	 */
	assert(handle == cm_get_context(NON_SECURE));

	/*
	 * Save the non-secure world context
	 */
	tzvaultd_ns_ctxt_save();

	/*
	 * Verify if there is a valid context to use.
	 */
	assert(&tzvault_ctx.cpu_ctx == cm_get_context(SECURE));

	/*
	 * We are done stashing the non-secure context. Ask the
	 * secure payload to do the work now.
	 */
	tzvault_sp_ctxt_restore();
	cm_set_next_eret_context(SECURE);

	/*
	 * TZVAULT is a 64-bit Trusted OS and so expects the SMC
	 * arguments via X0-X3.
	 */
	cpu_gp_regs = get_gpregs_ctx(&tzvault_ctx.cpu_ctx);
	write_ctx_reg(cpu_gp_regs, CTX_GPREG_X0, smc_fid);
	write_ctx_reg(cpu_gp_regs, CTX_GPREG_X1, x1);
	write_ctx_reg(cpu_gp_regs, CTX_GPREG_X2, x2);
	write_ctx_reg(cpu_gp_regs, CTX_GPREG_X3, x3);
}

/*******************************************************************************
 * This function verifies if the Logical CPU index passed has permission to
 * host Secure world.
 ******************************************************************************/
bool tzvaultd_is_boot_cpu(uint32_t cpu_idx)
{
	return (tzvault_ctx.cpu_idx == cpu_idx);
}

/*******************************************************************************
 * This function is responsible for handling all SMCs in the Trusted OS/App
 * range from the non-secure state as defined in the SMC Calling Convention
 * Document. It is also responsible for communicating with the Secure payload
 * to delegate work and return results back to the non-secure state. Lastly it
 * will also return any information that the secure payload needs to do the
 * work assigned to it.
 ******************************************************************************/
uint64_t tzvaultd_smc_handler(uint32_t smc_fid,
			 uint64_t x1,
			 uint64_t x2,
			 uint64_t x3,
			 uint64_t x4,
			 void *cookie,
			 void *handle,
			 uint64_t flags)
{
	bool ns;
	gp_regs_t *cpu_gp_regs;

	/* Passing a NULL context is a critical programming error */
	assert(handle != NULL);

	VERBOSE("%s: 0x%x\n", __func__, smc_fid);

	/*
	 * The YIELD SMC and UID SMC are the only ones supported by the
	 * boot CPU
	 */
	if (!tzvaultd_is_boot_cpu(plat_my_core_pos())) {
		SMC_RET1(handle, SMC_UNK);
	}

	/* Determine which security state this SMC originated from */
	ns = is_caller_non_secure(flags);

	switch (smc_fid) {
	case TZVAULT_UID:

		/* This FID is expected from the NS world  */
		if (!ns) {
			return SMC_UNK;
		}

		/* provide the UUID for the service to the client */
		SMC_UUID_RET(handle, tzvault_uuid);
		break;

	case TZVAULT_YIELD:

		/* During cold boot the NS context is not ready, so continue */
		if (!ns && (tzvault_ctx.state == TZVAULTD_INITIALIZING)) {
			tzvaultd_synchronous_sp_exit(&tzvault_ctx);
		}

		/* the service is not ready. bail out! */
		if (tzvault_ctx.state != TZVAULTD_INIT_COMPLETE) {
			return SMC_UNK;
		}

		/* Yield control to the other world */
		if (ns) {
			tzvault_yield_cpu_to_sp(handle, smc_fid, x1, x2, x3);
		} else {
			tzvault_yield_cpu_to_ns(handle, smc_fid, x1, x2, x3);
		}

		break;

	default:
		cpu_gp_regs = get_gpregs_ctx(handle);
		write_ctx_reg(cpu_gp_regs, CTX_GPREG_X0, SMC_UNK);
		break;
	}

	return SMC_OK;
}

/* Define a SPD runtime service descriptor for yielding SMC calls */
DECLARE_RT_SVC(
	tzvaultd_tos_std,

	(OEN_TOS_START),
	(OEN_TOS_END),
	(uint8_t)(SMC_TYPE_YIELD),
	(tzvaultd_setup),
	(tzvaultd_smc_handler)
);

/* Define a SPD runtime service descriptor for fast SMC calls */
DECLARE_RT_SVC(
	tzvaultd_tos_fast,

	(OEN_TOS_START),
	(OEN_TOS_END),
	(uint8_t)(SMC_TYPE_FAST),
	(NULL),
	(tzvaultd_smc_handler)
);
