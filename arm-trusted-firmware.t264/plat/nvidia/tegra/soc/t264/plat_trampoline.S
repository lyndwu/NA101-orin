/*
 * Copyright (c) 2025, NVIDIA CORPORATION. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch.h>
#include <asm_macros.S>
#include <plat/common/common_def.h>
#include <tegra_def.h>
#include <se.h>

	.align 4
	.globl	tegra264_digest_handler

/* TZDRAM and TZSRAM SHA512 handler routine */
func tegra264_digest_handler
	/* SHA512 assembly code */
	/* Just issue trigger tzse hardware and store digests to scratch */
	mov	x26, x21
	mov	x28, x30
	mov	x27, x19

	/* Load SHA512 configuration value */
	mov	w20, #(SE_SHA_OP_START | SE_SHA_LASTBUF_TRUE)
	/* Load SE SHA_OPERATION_0 register offset */
	mov	x0, #SHA_OPERATION_0
	/* Load TZSE base address */
	mov	x1, #(TEGRA_SEU1_SE0_BASE & 0xffffffff)
	movk	x1, #(TEGRA_SEU1_SE0_BASE >> 32), lsl#32
	/* Write SHA512 configuration to SE SHA_OPERATION_0 register */
	str	w20, [x1, x0]

	/* Set timeout counter to max value */
	mov	x21, #TIMEOUT_CHECK_TZSE_STAT_US
	/* Load TZSE SE0_SHA_STATUS register offset */
	mov	x0, #SHA_STATUS_0

status_loop:
	/* Check SHA_STATUS_0 and loop until complete or timeout */
	ldr	w19, [x0, x1]
	cbz	w19, err_status_loop
	mov	x22, #1
	bl	check_timeout
	b	status_loop

err_status_loop:
	/* Check SHA_ERR_STATUS_0 and loop until complete or timeout for next1 */
	mov	x21, #TIMEOUT_CHECK_TZSE_STAT_US
	mov	x0, #SHA_ERR_STATUS_0
	ldr	w19, [x0, x1]
	cbz	w19, int_status_loop
	mov	x22, #2
	bl	check_timeout
	b	err_status_loop

int_status_loop:
	/* Check INT_STATUS_0 and loop until complete or timeout for next2 */
	mov	x21, #TIMEOUT_CHECK_TZSE_STAT_US
	mov	x0, #INT_STATUS_0
	ldr	w19, [x0, x1]
	cbz	w19, success
	mov	x22, #3
	bl	check_timeout
	b	int_status_loop

check_timeout:
	sub	x21, x21, #1
	cbnz	x21, return_to_caller
	b	timeout_error

return_to_caller:
	/* Return to caller to continue checking status/error/interrupt */
 	cmp	x22, #1
	b.eq	status_loop
	cmp	x22, #2
	b.eq	err_status_loop
	cmp	x22, #3
	b.eq	int_status_loop

success:
	mov 	x0, #SE0_SHA_HASH_RESULT_0	// TZSE SE0_SHA_HASH_RESULT_0
	/* Load TZSE base address */
	mov	x1, #(TEGRA_SEU1_SE0_BASE & 0xffffffff)
	movk	x1, #(TEGRA_SEU1_SE0_BASE >> 32), lsl#32
	/* Load SCRATCH_REG address */
	movz	x7, #SCRATCH_AOTZRAM_HASH_RESULT_0 // SCRATCH_REG offset for hash
	movk	x7, #(TEGRA_SCRATCH_BASE >> 16), lsl #16
	mov	x2, #0				// i = 0
	mov	x3, #16				// SHA512 = 16 * 4 byte result registers
	mov	x4, #SE_SHA_HASH_RESULT_STRIDE	// x4 = SE_SHA_HASH_RESULT_STRIDE

loop_str_to_scratch:
	add	x5, x0, x2, lsl #2	// x5 = SHA_HASH_RESULT0 + (i * 4)
	add	x5, x5, #4		// x5 = SHA_HASH_RESULT0 + (i * 4) + 4

	ldr	w6, [x5, x1]		// read SHA_HASH_RESULT[i+1] to w6
	rev	w6, w6			// Reverse bytes in w6 for endian
	add	x8, x7, x2, lsl #2	// x8 = SCRATCH + (i * 4)
	str	w6, [x8]		// write w6 to SCRATCH + (i * 4)

	mul	x5, x2, x4		// x5 = (i * 0x4)
	add	x5, x0, x5		// x5 = SHA_HASH_RESULT0 + (i * 4)

	ldr	w6, [x5, x1]		// read SHA_HASH_RESULT[i] to w6
	rev	w6, w6			// Reverse bytes in w6 for endian
	add	x8, x8, #4		// x8 = SCRATCH + (i * 4) + 4
	str	w6, [x8]		// write w6 to SCRATCH + (i * 4) + 4

	add	x2, x2, #2		// i += 2
	cmp	x2, x3
	b.lt	loop_str_to_scratch	// i < 16, jump back to loop

	/* Enter SC7 mode by executing WFI instruction */
	wfi

timeout_error:
	b	do_panic

endfunc tegra264_digest_handler

	.align 4
__tegra264_digest_handler_end:
	.globl plat_get_digest_handler_size
	.globl plat_get_digest_handler_base

/* return size of the digest handler */
func plat_get_digest_handler_size
	adr	x0, __tegra264_digest_handler_end
	adr	x1, tegra264_digest_handler
	sub	x0, x0, x1
	ret
endfunc plat_get_digest_handler_size

/* return the start address of the digest handler */
func plat_get_digest_handler_base
	adr	x0, tegra264_digest_handler
	ret
endfunc plat_get_digest_handler_base
