/*
 * Copyright (c) 2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef TEGRA_MEMAUTH_H
#define TEGRA_MEMAUTH_H

/* Max number of DRAM range passed from MB2 */
#define PLAT_DRAM_RANGE_MAX					U(1280)

/* Set MIU count for FPGA/SI platform */
#define TEGRA264_FPGA_MIU_COUNT					U(1)
#define TEGRA264_SI_MIU_COUNT					U(8)

/* HASH register numbers in MSS for each MIU */
#define NUM_HASH_REGS_PER_MIU					U(16)

/* Min FIFO free count before starting the next operation */
#define HSS_MIN_FIFO_FREE_COUNT					U(3)

/* Max DRAM Auth Digest entries */
#define MAX_NS_DRAM_AUTH_DIGEST_ENTRIES			(TEGRA264_SI_MIU_COUNT * \
					 		NUM_HASH_REGS_PER_MIU)

/* Max TZDRAM Auth Digest entries */
#define MAX_TZDRAM_DIGEST_ENTRIES				U(16)

/*
 * Structure to store 64KB aligned DRAM page range
 *
 * start: Start page number
 * end: End page number
 */
struct dram_range_64k {
	uint32_t start;
	uint32_t end;
};

/*******************************************************************************
 * Structure to store DRAM authentication parameters
 *
 * num_ranges: Number of valid DRAM ranges for authentication
 * range: Array of DRAM range structures
 ******************************************************************************/
struct dram_auth_params_descriptor {
	uint32_t num_ranges;
	/* No.of DRAM auth carveout entries present at the start of reordered list */
	uint32_t num_dram_auth_carveout_entries;
	struct dram_range_64k range[PLAT_DRAM_RANGE_MAX];
};

struct dram_regions_descriptor {
	uint32_t ns_dram_auth_hash[MAX_NS_DRAM_AUTH_DIGEST_ENTRIES];
	uint32_t dram_integrity_data_offset;
	uint32_t tzdram_hash_suspend[MAX_TZDRAM_DIGEST_ENTRIES];
	uint32_t tzdram_hash_resume[MAX_TZDRAM_DIGEST_ENTRIES];
};

#endif /* TEGRA_MEMAUTH_H */
