/*
 * Copyright (c) 2023, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include <asm_macros.S>
#include <console_macros.S>
#include <tegra_def.h>
#include <errno.h>

#define TEGRA_TX_CMD_RESET		U(0x1)
#define TEGRA_TX_INTR_CLR		U(0x0)
#define TEGRA_TX_ENB_ENB		U(0x1)
#define TEGRA_TX_STATUS_FULL		U(0x2)
#define TEGRA_TX_CMD_FLUSH		U(0x10)
#define CONSOLE_TIMEOUT			0xC000		/* 50 ms */

	/*
	 * This driver is based on the  skeleton console driver and is used for
	 * Tegra platforms with UTC. Console drivers in Trusted Firmware
	 * can be instantiated multiple times. Each instance is described by a
	 * separate console_t structure which must be registered with the common
	 * console framework via console_register(). Console drivers should
	 * define a console_utc_register() function that initializes a new
	 * console_t structure passed in from the caller and registers it after
	 * initializing the console hardware. Drivers may define their own
	 * structures extending console_t to store private driver information.
	 * Console drivers *MUST* ensure that the console callbacks they
	 * implement only change registers allowed in the clobber lists defined
	 * in this file. (Note that in addition to the explicit clobber lists,
	 * any function may always clobber the intra-procedure-call registers
	 * X16 and X17, but may never depend on them retaining their values
	 * across any function call.)
	 */

	.globl	console_utc_register
	.globl	console_utc_putc
	.globl	console_utc_getc
	.globl	console_utc_flush

.macro console_utc_is_ready
	/* Load FIFO STATUS register */
	mov_imm x1, TEGRA_UTC_TX_CLIENT_FIFO_STATUS
1:	ldr	w2, [x1]

	/* Save current timer val */
	mrs	x16, cntps_tval_el1

	/* Check FIFO STATUS Register FULL bit */
	and	w2, w2, #TEGRA_TX_STATUS_FULL

	/* Loop till FULL bit is cleared */
	cbz	w2, 2f

	/* Check timer again for timeout */
	mrs	x2, cntps_tval_el1
	sub	x16, x2, x16
	cmp	x16, #CONSOLE_TIMEOUT
	b.lt	1b
	b	putc_error
2:
.endm

	/* -----------------------------------------------
	 * int console_utc_register(console_t *console,
	 * 	...additional parameters as desired...)
	 * Function to initialize and register the console.
	 * The caller needs to pass an empty console_t
	 * structure in which *MUST* be allocated in
	 * persistent memory (e.g. a global or static local
	 * variable, *NOT* on the stack).
	 * In : x0 - pointer to empty console_t structure
	 *      x1 through x7: additional parameters as desired
	 * Out: x0 - 1 on success, -EINVAL on error
	 * Clobber list : x0, x1, x2
	 * -----------------------------------------------
	 */
func console_utc_register
	/* Check the client base address */
	cbz	x0, register_fail

	/* Check if UTC is already enabled */
	mov_imm	x1, TEGRA_UTC_COMMON_ENABLE
	ldr	x1, [x1]
	cbz	x1, register_fail

	/* Perform soft reset to start with a clean slate */
	mov_imm	x1, TEGRA_UTC_TX_CLIENT_COMMAND
	mov	w2, #TEGRA_TX_CMD_RESET
	str	w2, [x1]

	/* drain any existing interrupts */
	mov_imm x1, TEGRA_UTC_TX_CLIENT_INTR_MASK
	mov	w2, #TEGRA_TX_INTR_CLR
	str	w2, [x1]

	/* enable the tx */
	mov_imm x1, TEGRA_UTC_TX_CLIENT_ENABLE
	mov	w2, #TEGRA_TX_ENB_ENB
	str	w2, [x1]

	/*
	 * Macro to finish up registration and return (needs valid x0 + x30).
	 */
	finish_console_register utc putc=1, getc=0, flush=1

	/* Jump here if hardware init fails or parameters are invalid. */
register_fail:
	mov	w0, #-EINVAL
	ret
endfunc console_utc_register

	/* --------------------------------------------------------
	 * int console_utc_putc(int c, console_t *console)
	 * Function to output a character over the console. It
	 * returns the character printed on success or -1 on error.
	 * In : w0 - character to be printed
	 *      x1 - pointer to console_t struct (unused)
	 * Out: w0 - printed character on success, < 0 on error.
	 * Clobber list : x0, x1, x2, x16
	 * --------------------------------------------------------
	 */

func console_utc_putc
	console_utc_is_ready

	/* check for '\n' */
	cmp	w0, #0xA
	b.ne	not_eol

	/* prepend '\n' with '\r' */
	mov_imm	w2, 0xD
	mov_imm x1, TEGRA_UTC_TX_CLIENT_DATA
	str	w2, [x1]

	console_utc_is_ready
not_eol:

	/* Write w0 to TX DATA register */
	mov_imm x1, TEGRA_UTC_TX_CLIENT_DATA
	str	w0, [x1]
	ret

	/* Jump here if output fails for any reason. */
putc_error:
	mov	w0, #-ETIMEDOUT
	ret
endfunc console_utc_putc

	/* ---------------------------------------------
	 * int console_utc_getc(console_t *console)
	 * Function to get a character from the console.
	 * Even though console_getc() is blocking, this
	 * callback has to be non-blocking and always
	 * return immediately to allow polling multiple
	 * drivers concurrently.
	 * Returns the character grabbed on success,
	 * ERROR_NO_PENDING_CHAR if no character was
	 * available at this time, or any value
	 * between -2 and -127 if there was an error.
	 * In : x0 - pointer to console_t struct
	 * Out: w0 - character on success,
	 *           ERROR_NO_PENDING_CHAR if no char,
	 *           < -1 on error
	 * Clobber list : x0
	 * ---------------------------------------------
	 */
func console_utc_getc
	/* unsupported return error */
	mov	w0, #-ENOTSUP
	ret
endfunc console_utc_getc

	/* ---------------------------------------------
	 * void console_utc_flush(console_t *console)
	 * Function to force a write of all buffered
	 * data that hasn't been output.
	 * In : x0 - pointer to console_t struct (unused)
	 * Out: void
	 * Clobber list : x1, x2
	 * ---------------------------------------------
	 */
func console_utc_flush
	mov_imm	x1, TEGRA_UTC_TX_CLIENT_COMMAND
	/* Set the FLUSH bit in TX COMMAND REGISTER */
	mov	w2, #TEGRA_TX_CMD_FLUSH
	str	w2, [x1]

	/*
	 * TODO: add the wait after VDK BUG 3984311 #119 has been fixed
	 * Wait for FLUSH bit to clear, indicating flush is complete
	 */
	ret
endfunc console_utc_flush
