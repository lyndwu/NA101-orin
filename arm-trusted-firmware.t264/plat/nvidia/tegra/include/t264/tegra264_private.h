/*
 * Copyright (c) 2022-2025, NVIDIA CORPORATION. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef __TEGRA264_PRIVATE_H__
#define __TEGRA264_PRIVATE_H__

unsigned int t264_get_socket_count(void);
void t264_program_wake_timer(void);
void t264_disable_wake_timer(void);
void t264_restore_arch_timers(void);
void tegra264_check_dram_integrity(void);

#if DRAM_PATROLLING_SUPPORT
void tegra264_hss_patrol_scrubbing_init(void);
void tegra264_fsi_modify_hss_access(bool grant_access);
void tegra264_fsi_notify_hss_ready(uint32_t base, uint32_t request);
void tegra264_fsi_wait_for_ack(uint32_t base, uint32_t request);
#endif

bool tegra264_is_cluster_present(uint32_t socket, uint32_t cluster_id);
uint32_t tegra264_get_core_count(uint32_t);

/* Interface for waiting HSS status ready */
int32_t tegra264_hss_wait_until_is_ready(void);

#if ENABLE_TEGRA_TRNG_POOL

/*******************************************************************************
 * Struct to store 128-bit TRNG values
 ******************************************************************************/
typedef struct tegra264_trng {
	uint64_t val0;
	uint64_t val1;
} tegra264_trng_t;

int32_t tegra264_initialize_trng_pool(void);
int32_t tegra264_get_next_trng(tegra264_trng_t *rng_val);

#endif

/*******************************************************************************
 * extended PPI ID for the NV wake timer
 ******************************************************************************/
#define TEGRA_TIMER_PPI_PRIVATE		U(1058)

#if ENABLE_TEGRA_RIST
/*******************************************************************************
 * RIST related Interrupts
 ******************************************************************************/
#define TEGRA264_RIST_TRIGGER_IRQ_0	U(78)
#define TEGRA264_RIST_TRIGGER_IRQ_1	U(79)
#define TEGRA264_RIST_COMPLETE_IRQ_0	U(80)
#define TEGRA264_RIST_COMPLETE_IRQ_1	U(81)

int32_t plat_rist_setup(uint64_t tvt_addr, uint64_t tvt_sz, uint64_t evt_buf,
			uint64_t flags);
void plat_rist_irq_handler(uint32_t irq_num);
void plat_rist_get_status(uint64_t cpu);
int32_t plat_rist_trigger(uint64_t tid);
void plat_rist_manifest_parse(const void *fdt, int offset, const char *name);
#endif

/*******************************************************************************
 * PPI IDs for RAS interrupts
 ******************************************************************************/
#define TEGRA264_RAS_PPI_ERI		U(16)
#define TEGRA264_RAS_PPI_FHI		U(17)

/*******************************************************************************
 * SPI IDs for SMMU RAS interrupts
 ******************************************************************************/
#define TEGRA264_RAS_SPI_SMMU0		U(59)
#define TEGRA264_RAS_SPI_SMMU1		U(50)
#define TEGRA264_RAS_SPI_SMMU2		U(39)
#define TEGRA264_RAS_SPI_SMMU3		U(263)
#define TEGRA264_RAS_SPI_SMMU4		U(68)

#endif /* __TEGRA264_PRIVATE_H__ */
