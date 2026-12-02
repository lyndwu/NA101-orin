/*
 * Copyright (c) 2019-2021, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef TZVAULTD_PRIVATE_H
#define TZVAULTD_PRIVATE_H


/*******************************************************************************
 * These macros identify the internal state of the payload dispatcher.
 ******************************************************************************/
#define TZVAULTD_INITIALIZING		U(0xAA)
#define TZVAULTD_INIT_COMPLETE		U(0x55)

/*******************************************************************************
 * Constants that allow assembler code to preserve callee-saved registers of the
 * C runtime context while performing a security state switch.
 ******************************************************************************/
#define TZVAULTD_C_RT_CTX_X19		U(0x0)
#define TZVAULTD_C_RT_CTX_X20		U(0x8)
#define TZVAULTD_C_RT_CTX_X21		U(0x10)
#define TZVAULTD_C_RT_CTX_X22		U(0x18)
#define TZVAULTD_C_RT_CTX_X23		U(0x20)
#define TZVAULTD_C_RT_CTX_X24		U(0x28)
#define TZVAULTD_C_RT_CTX_X25		U(0x30)
#define TZVAULTD_C_RT_CTX_X26		U(0x38)
#define TZVAULTD_C_RT_CTX_X27		U(0x40)
#define TZVAULTD_C_RT_CTX_X28		U(0x48)
#define TZVAULTD_C_RT_CTX_X29		U(0x50)
#define TZVAULTD_C_RT_CTX_X30		U(0x58)
#define TZVAULTD_C_RT_CTX_SIZE		U(0x60)
#define TZVAULTD_C_RT_CTX_ENTRIES	(TZVAULTD_C_RT_CTX_SIZE >> DWORD_SHIFT)

#ifndef __ASSEMBLER__

#include <lib/utils_def.h>
#include <lib/cassert.h>
#include <stdint.h>

/*******************************************************************************
 * Structure which helps the SPD to maintain the cpu state of the SP.
 * 'state'          - collection of flags to track SP state e.g. on/off
 * 'mpidr'          - mpidr to associate a context with a cpu
 * 'c_rt_ctx'       - stack address to restore C runtime context from after
 *                    returning from a synchronous entry into the SP.
 * 'cpu_ctx'        - space to maintain SP architectural state
 ******************************************************************************/
typedef struct tzvault_context {
	uint32_t state;
	uint32_t cpu_idx;
	uint64_t c_rt_ctx;
	cpu_context_t cpu_ctx;
} tzvault_context_t;

/*******************************************************************************
 * Function & Data prototypes
 ******************************************************************************/
int32_t tzvaultd_init(void);
void tzvaultd_init_fiq_handlers(void);
uint64_t tzvaultd_enter_sp(uint64_t *c_rt_ctx);
void tzvaultd_exit_sp(uint64_t c_rt_ctx, uint64_t ret);
int32_t tzvaultd_setup(void);
bool tzvaultd_is_boot_cpu(uint32_t cpu_index);
uint64_t tzvaultd_smc_handler(uint32_t smc_fid,
			 uint64_t x1,
			 uint64_t x2,
			 uint64_t x3,
			 uint64_t x4,
			 void *cookie,
			 void *handle,
			 uint64_t flags);

#endif /*__ASSEMBLER__*/

#endif /* TZVAULTD_PRIVATE_H */
