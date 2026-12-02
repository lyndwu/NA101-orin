/*
 * Copyright (c) 2019-2024, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef TZVAULT_H
#define TZVAULT_H

/*
 * Generate function IDs for the Trusted OS/Apps
 */
#define TZVAULT_TOS_YIELD_FID(fid)	((fid) | 0x72000000U | (0U << 31U))

/*
 * Trusted OS specific function IDs
 */
#define TZVAULT_YIELD			TZVAULT_TOS_YIELD_FID(0x1U)

/*
 * Standard Trusted OS Function IDs that fall under Trusted OS call range
 * according to SMC calling convention
 */
#define TZVAULT_UID			(0xFF00FF01U) /* Implementation UID */

/*
 * Interworld communication related constants
 */
#define TZVAULT_IW_MAX_PRIORITIES	(4U)
#define TZVAULT_IW_MAX_LPIS		(1024U)
#define TZVAULT_IW_MAX_IRQS		(8192U + TZVAULT_IW_MAX_LPIS)
#define TZVAULT_IW_MAX_IRQ_PER_WORD	(64U)
#define TZVAULT_IW_MAX_IRQ_WORDS	(TZVAULT_IW_MAX_IRQS / TZVAULT_IW_MAX_IRQ_PER_WORD)
#define TZVAULT_IW_MAX_LPI_WORDS	(TZVAULT_IW_MAX_LPIS / TZVAULT_IW_MAX_IRQ_PER_WORD)
#define TZVAULT_IW_MAX_CPUS		(32U)
#define TZVAULT_IW_ALIGNMENT		(0x10000U)

typedef enum {
	/* No active GICR access in current world. */
	GICR_ACCESS_STATE_INACTIVE = 0U,
	/* @brief GICR access in progress for current world. */
	GICR_ACCESS_STATE_ACTIVE = 1U,
	/* @brief GICR access prohibited for current world. */
	GICR_ACCESS_STATE_INVALID = 2U
} gicr_access_state_t;

struct irq_context {
	/* Other world notification SPI map at each supported priority level */
	uint16_t priority_to_spi_map[TZVAULT_IW_MAX_PRIORITIES];
	/* Current world notification PPI map at each supported priority level */
	uint16_t priority_to_ppi_map[TZVAULT_IW_MAX_PRIORITIES];
	/* Other world Interrupt Bitmap to indicate pending IRQ at current priority */
	uint64_t irq_pending_bitmap[TZVAULT_IW_MAX_PRIORITIES][TZVAULT_IW_MAX_IRQ_WORDS];
	/* Current world Interrupt Bitmap to indicate pending LPI at current priority */
	uint64_t lpi_pending_bitmap[TZVAULT_IW_MAX_PRIORITIES][TZVAULT_IW_MAX_LPI_WORDS];
	/* Priority map, maximum priority supported by GIC is 256 */
	uint8_t priority_map[TZVAULT_IW_MAX_PRIORITIES];
};

struct ist_context {
	uint16_t pending_sgis;
	volatile gicr_access_state_t gicr_flag;
};

/* 64KB aligned NS/S world context for a given CPU */
struct context_per_world {
	struct irq_context irq[TZVAULT_IW_MAX_CPUS];
	struct ist_context ist[TZVAULT_IW_MAX_CPUS];
	volatile uint64_t irouter_cache[TZVAULT_IW_MAX_IRQS];
};

/* global context struct */
struct global_context_nonsecure {
	/* Updated by both ATF and NS-EL2 at init-time and run-time */
	struct context_per_world non_secure __attribute__((aligned(TZVAULT_IW_ALIGNMENT)));
	/*
	 * Updated by ATF, read-only for HV. Floorsweept entries would be
	 * marked as UINT64_MAX.
	 */
	uint64_t mpidr_map[TZVAULT_IW_MAX_CPUS] __attribute__((aligned(TZVAULT_IW_ALIGNMENT)));
	/* Updated by S-EL1, read by NS-EL2 */
	const uint64_t iw_shmem_pa __attribute__((aligned(TZVAULT_IW_ALIGNMENT)));
};

struct global_context_secure {
	/* Updated by both ATF and S-EL1 at init-time and run-time. */
        struct context_per_world secure __attribute__((aligned(TZVAULT_IW_ALIGNMENT)));
};

/* Macros to describe nonsecure context sizes */
#define TZVAULT_NS_MAX_GLOBAL_CTX_SIZE	(0x400000U) /* 4MB */
#define TZVAULT_NS_CTX_SIZE		(TZVAULT_IW_ALIGNMENT * 4) /* 256KB */
#define TZVAULT_NS_MPIDR_MAP_SIZE	TZVAULT_IW_ALIGNMENT
#define TZVAULT_NS_IW_SHMEM_PA_SIZE	TZVAULT_IW_ALIGNMENT

/* Macros to describe secure context sizes */
#define TZVAULT_S_MAX_GLOBAL_CTX_SIZE	(0x100000U) /* 1MB */
#define TZVAULT_S_CTX_SIZE		(TZVAULT_IW_ALIGNMENT * 4U) /* 256KB */

/* Macros to describe nonsecure offsets */
#define TZVAULT_NS_CTX_OFFSET		(0U)
#define TZVAULT_NS_MPIDR_MAP_OFFSET	(TZVAULT_NS_CTX_OFFSET + TZVAULT_NS_CTX_SIZE)
#define TZVAULT_NS_IW_SHMEM_PA_OFFSET	(TZVAULT_NS_MPIDR_MAP_OFFSET + TZVAULT_NS_MPIDR_MAP_SIZE)
#define TZVAULT_NS_IST_TIMESTAMP_OFFSET (TZVAULT_NS_IW_SHMEM_PA_OFFSET + TZVAULT_NS_IW_SHMEM_PA_SIZE)

/* Macros to describe secure offsets */
#define TZVAULT_S_CTX_OFFSET		(0U)

#if defined TZVAULTD_OTHER_WORLD_FIQ_HANDLING
/*
 * Helper function to indicate that the context previously created in the shared
 * memory should be reused.
 */
void tzvaultd_reuse_shmem_context(unsigned int flag);
#endif

#endif /* TZVAULT_H */
