/*
 * Copyright (c) 2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <common/bl_common.h>
#include <common/debug.h>
#include <drivers/delay_timer.h>
#include <errno.h>
#include <lib/mmio.h>
#include <lib/libc/endian.h>
#include <se.h>
#include <tegra_def.h>
#include <tegra_platform.h>

#define	TEGRA_SE_DEBUG_ENABLE		0

/* Define debug macros to control output */
#if TEGRA_SE_DEBUG_ENABLE
#define TEGRA_SE_INFO(...)		INFO(__VA_ARGS__)
#else
#define TEGRA_SE_INFO(...)		((void)0)
#endif

/*******************************************************************************
 * Get register name based on offset
 *
 * Parameters:
 *   offset: Register offset from base address
 * Return:
 *   Pointer to register name string
 ******************************************************************************/
#if TEGRA_SE_DEBUG_ENABLE
static const char *tegra_se_get_reg_name(uint32_t offset)
{
	switch (offset) {
	case INT_STATUS_0:
		return "INT_STATUS_0";
	case STREAM_ID_0:
		return "STREAM_ID_0";
	case SHA_CONFIG_0:
		return "SHA_CONFIG_0";
	case SHA_TASK_CONFIG_0:
		return "SHA_TASK_CONFIG_0";
	case SHA_IN_ADDR_0:
		return "SHA_IN_ADDR_0";
	case SHA_IN_ADDR_HI_0:
		return "SHA_IN_ADDR_HI_0";
	case SHA_IN_ADDR_HI2_0:
		return "SHA_IN_ADDR_HI2_0";
	case SHA_OUT_ADDR_0:
		return "SHA_OUT_ADDR_0";
	case SHA_OUT_ADDR_HI_0:
		return "SHA_OUT_ADDR_HI_0";
	case SHA_OUT_ADDR_HI2_0:
		return "SHA_OUT_ADDR_HI2_0";
	case SHA_MSG_LENGTH_0:
		return "SHA_MSG_LENGTH_0";
	case SHA_MSG_LENGTH_1:
		return "SHA_MSG_LENGTH_1";
	case SHA_MSG_LENGTH_2:
		return "SHA_MSG_LENGTH_2";
	case SHA_MSG_LENGTH_3:
		return "SHA_MSG_LENGTH_3";
	case SHA_MSG_LEFT_0:
		return "SHA_MSG_LEFT_0";
	case SHA_MSG_LEFT_1:
		return "SHA_MSG_LEFT_1";
	case SHA_MSG_LEFT_2:
		return "SHA_MSG_LEFT_2";
	case SHA_MSG_LEFT_3:
		return "SHA_MSG_LEFT_3";
	case SHA_OPERATION_0:
		return "SHA_OPERATION_0";
	case SHA_STATUS_0:
		return "SHA_STATUS_0";
	case SHA_ERR_STATUS_0:
		return "SHA_ERR_STATUS_0";
	case SE0_SHA_HASH_RESULT_0:
		return "SE0_SHA_HASH_RESULT_0";
	default:
		return "UNKNOWN_REG";
	}
}
#endif

/*******************************************************************************
 * Reads a 32-bit value from a memory-mapped register.
 * With the offset of the register which is located in the MSS HSS
 * channel 0 base address.
 ******************************************************************************/
static inline uint32_t tegra_se_read_32(uint32_t offset)
{
	uint32_t ret = mmio_read_32(TEGRA_SEU1_SE0_BASE + offset);
	TEGRA_SE_INFO("[R] %s (0x%x) = 0x%x\n",
			tegra_se_get_reg_name(offset), (uint32_t)(TEGRA_SEU1_SE0_BASE + offset), (uint32_t)(ret));
	return ret;
}

/*******************************************************************************
 * Writes a 32-bit value to a memory-mapped register.
 * With the offset of the register which is located in the MSS HSS
 * channel 0 base address.
 ******************************************************************************/
static inline void tegra_se_write_32(uint32_t offset, uint32_t val)
{
	TEGRA_SE_INFO("[W] %s (0x%x) = 0x%x\n",
			tegra_se_get_reg_name(offset), (uint32_t)(TEGRA_SEU1_SE0_BASE + offset), val);
	mmio_write_32(TEGRA_SEU1_SE0_BASE + offset, val);
}

/*******************************************************************************
 * Wait for TZSE status register to be cleared (0)
 *
 * Parameters:
 *   stat_reg: Status register offset to check
 * Return:
 *   0: Success
 *   -ETIMEDOUT: Timeout waiting for status to clear
 ******************************************************************************/
static inline int32_t tegra_se_wait_for_status_clear(uint32_t reg)
{
	uint32_t timeout = TIMEOUT_CHECK_TZSE_STAT_US;
	uint32_t stat = 0U;

	stat = tegra_se_read_32(reg);
	while ((timeout != 0U) && (stat != 0U )) {
		stat = tegra_se_read_32(reg);
		udelay(1);
		timeout--;
	};

	if (timeout == 0U) {
		return -ETIMEDOUT;
	}

	return 0;
}

/*******************************************************************************
 * Start SHA operation and wait for completion
 *
 * Parameters:
 *   None
 * Return:
 *   0: Success
 *   -ETIMEDOUT: Timeout waiting for operation to complete
 ******************************************************************************/
static int32_t tegra_se_start_sha512(bool is_the_last_chunk)
{
	tegra_se_write_32(SHA_OPERATION_0, SE_SHA_OP_START |
		(is_the_last_chunk ? SE_SHA_LASTBUF_TRUE : SE_SHA_LASTBUF_FALSE));

	if (tegra_se_wait_for_status_clear(SHA_STATUS_0) != 0) {
		return -ETIMEDOUT;
	}

	if (tegra_se_wait_for_status_clear(INT_STATUS_0) != 0) {
		return -ETIMEDOUT;
	}

	if (tegra_se_wait_for_status_clear(SHA_ERR_STATUS_0) != 0) {
		return -ETIMEDOUT;
	}

	return 0;
}

/*******************************************************************************
 * Initialize SE engine for SHA512 operation
 *
 * Parameters:
 *   start_addr: Start address of memory region to hash
 *   size_in_bytes: Size of memory region to hash in bytes
 * Return:
 *   0: Success
 *   -ETIMEDOUT: Timeout waiting for hardware operation
 ******************************************************************************/
int32_t tegra_se_init_se_engine(uint64_t start_addr, uint32_t size_in_bytes)
{
	uint32_t chunk_size_in_bytes = CHUNK_SIZE_IN_BYTES_TZDRAM;
	uint32_t start_addr_hi, start_addr_lo;

	/* If size is less than chunk size, use size as chunk size */
	if (size_in_bytes < CHUNK_SIZE_IN_BYTES_TZDRAM) {
		chunk_size_in_bytes = size_in_bytes;
	}

	/* Decompose the start address into high and low parts */
	start_addr_hi = (uint32_t)(start_addr >> 32);
	start_addr_lo = (uint32_t)(start_addr & UINT32_MAX);

	TEGRA_SE_INFO("%s, start addr hi (0x%x) | lo (0x%x)\n",
			__func__, start_addr_hi, start_addr_lo);
	TEGRA_SE_INFO("Input Size = 0x%x\n", size_in_bytes);
	TEGRA_SE_INFO("Chunk size in bytes = %u\n", chunk_size_in_bytes);

	/* Wait for HW to idle state before starting operations */
	if (tegra_se_wait_for_status_clear(SHA_ERR_STATUS_0) != 0) {
		return -ETIMEDOUT;
	}

	/*
	 * In put buffer address
	 * In address = IN_ADDR_0 [31:0] + HI_0[31:24] + HI2_0[31:8]
	 */
	tegra_se_write_32(SHA_IN_ADDR_0, start_addr_lo);
	tegra_se_write_32(SHA_IN_ADDR_HI_0, chunk_size_in_bytes |
			((start_addr_hi & SHA512_ADDR_HI_8MSB_40B_MASK)
			<< SHA512_ADDR_HI_8MSB_40B_SHIFT));
	tegra_se_write_32(SHA_IN_ADDR_HI2_0,
			(start_addr_hi & SHA512_ADDR_HI_24MSB_64B_MASK));

	return 0;
}

/*******************************************************************************
 * Calculate SHA512 hash for TZSRAM memory region using hardware security engine
 *
 * Parameters:
 *   start_addr: Start address of TZSRAM region to hash
 *   size_in_bytes: Size of memory region to hash in bytes
 * Return:
 *   0: Success
 *   -ETIMEDOUT: Timeout waiting for hardware operation
 ******************************************************************************/
void tegra_se_calc_tzsram_hash(uint64_t start_addr, uint64_t size_in_bytes)
{
	uint64_t size_in_bits = size_in_bytes << 3;

	/*
	 * Always check the tzsram size is smaller than chunk size or this
	 * function need to support multi-chunks hash operation
	 */
	assert(size_in_bytes <= CHUNK_SIZE_IN_BYTES);

	/* Set the STREAM_ID to Bypass SMMU protections to access TZSRAM */
	tegra_se_write_32(STREAM_ID_0, TEGRA_SEU1_STREAM_ID_0_BYPASS_SMMU);
	TEGRA_SE_INFO("STREAM_ID_0 = 0x%x\n", tegra_se_read_32(STREAM_ID_0));

	/* Initialize SE engine */
	tegra_se_init_se_engine(start_addr, size_in_bytes);

	/* Configure message length, use total size in bits */
	tegra_se_write_32(SHA_MSG_LENGTH_0, (size_in_bits & UINT32_MAX));
	tegra_se_write_32(SHA_MSG_LENGTH_1, ((size_in_bits >> 32) & UINT32_MAX));
	tegra_se_write_32(SHA_MSG_LENGTH_2, 0x0);
	tegra_se_write_32(SHA_MSG_LENGTH_3, 0x0);

	tegra_se_write_32(SHA_MSG_LEFT_0, (size_in_bits & UINT32_MAX));
	tegra_se_write_32(SHA_MSG_LEFT_1, ((size_in_bits >> 32) & UINT32_MAX));
	tegra_se_write_32(SHA_MSG_LEFT_2, 0x0);
	tegra_se_write_32(SHA_MSG_LEFT_3, 0x0);

	/* For the first chunk need to set hw-init hash engine */
	tegra_se_write_32(SHA_TASK_CONFIG_0, SE_SHA_HW_INIT_HASH_ENABLE);

	tegra_se_write_32(SHA_CONFIG_0,
			SE_CONFIG_DST_HASH_REG |
			SE_CONFIG_ENC_ALG_SHA |
			SE_CONFIG_ENC_MODE_SHA512);

	assert(tegra_se_wait_for_status_clear(SHA_ERR_STATUS_0) == 0);
}

/*******************************************************************************
 * Calculate SHA512 digest for given memory region
 *
 * Parameters:
 *   start_addr: Start address of memory region to hash
 *   size: Size of memory region to hash in bytes
 *   hash_ptr: Pointer to store resulting SHA512 hash (required for TZDRAM)
 * Return:
 *   0: Success
 *   -ETIMEDOUT: Timeout waiting for hardware operation
 *   -EINVAL: Invalid input parameters
 ******************************************************************************/
int32_t tegra_se_calc_tzdram_hash(uint64_t start_addr,
					uint64_t size_in_bytes,
					uint64_t *hash_ptr)
{
	int32_t ret;
	uint64_t size_in_bits, input_addr;
	uint32_t num_chunks;
	uint32_t out_addr_hi, out_addr_lo;
	bool is_the_last_chunk = false;

	/* Validate input size is not too large */
	if ((size_in_bytes) > (UINT64_MAX >> 3)) {
		TEGRA_SE_INFO("size_in_bytes is too large\n");
		return -EINVAL;
	}

	/* Validate base address */
	if (check_uptr_overflow(start_addr, size_in_bytes)) {
		TEGRA_SE_INFO("start_addr is too large\n");
		return -EINVAL;
	}

	/* Check if output buffer is null */
	if (hash_ptr == NULL) {
		TEGRA_SE_INFO("hash_ptr is NULL\n");
		return -EINVAL;
	}

	/* Decompose the output address into high and low parts */
	out_addr_hi = (uint32_t)((uintptr_t)hash_ptr >> 32);
	out_addr_lo = (uint32_t)((uintptr_t)hash_ptr & UINT32_MAX);

	/* Convert bytes to bits and set initial chunk size */
	size_in_bits = size_in_bytes << 3;

	/* Calculate chunks needed */
	num_chunks = (size_in_bytes + CHUNK_SIZE_IN_BYTES_TZDRAM - 1) / CHUNK_SIZE_IN_BYTES_TZDRAM;

	/* Set the STREAM_ID to Bypass SMMU protections to access TZSRAM */
	tegra_se_write_32(STREAM_ID_0, TEGRA_SEU1_STREAM_ID_0_BYPASS_SMMU);
	TEGRA_SE_INFO("STREAM_ID_0 = 0x%x\n", tegra_se_read_32(STREAM_ID_0));

	/* TZSRAM : single chunk, TZDRAM : multi-chunks as HW size limitations */
	for (uint32_t chunk_num = 0; chunk_num < num_chunks; chunk_num++) {
		TEGRA_SE_INFO(" ****** chunk (%u / %u) ******\n", chunk_num, num_chunks);

		/* Set the input address for the current chunk */
		input_addr = start_addr + (chunk_num * CHUNK_SIZE_IN_BYTES_TZDRAM);

		/* Configure SE engine with the input address and chunk size */
		tegra_se_init_se_engine(input_addr, CHUNK_SIZE_IN_BYTES_TZDRAM);

		if (chunk_num == 0) {
			/* Set the output address */
			tegra_se_write_32(SHA_OUT_ADDR_0, out_addr_lo);
			tegra_se_write_32(SHA_OUT_ADDR_HI_0, SHA512_OUT_BUF_SIZE |
					((out_addr_hi & SHA512_ADDR_HI_8MSB_40B_MASK)
					<< SHA512_ADDR_HI_8MSB_40B_SHIFT));
			tegra_se_write_32(SHA_OUT_ADDR_HI2_0,
					(out_addr_hi & SHA512_ADDR_HI_24MSB_64B_MASK));

			/* For the first chunk need to set hw-init hash engine */
			tegra_se_write_32(SHA_TASK_CONFIG_0, SE_SHA_HW_INIT_HASH_ENABLE);

			/* Configure message length, use total size in bits */
			tegra_se_write_32(SHA_MSG_LENGTH_0, (size_in_bits & UINT32_MAX));
			tegra_se_write_32(SHA_MSG_LENGTH_1, ((size_in_bits >> 32) & UINT32_MAX));
			tegra_se_write_32(SHA_MSG_LENGTH_2, 0x0);
			tegra_se_write_32(SHA_MSG_LENGTH_3, 0x0);

			tegra_se_write_32(SHA_MSG_LEFT_0, (size_in_bits & UINT32_MAX));
			tegra_se_write_32(SHA_MSG_LEFT_1, ((size_in_bits >> 32) & UINT32_MAX));
			tegra_se_write_32(SHA_MSG_LEFT_2, 0x0);
			tegra_se_write_32(SHA_MSG_LEFT_3, 0x0);
		} else {
			/* Following chunks disable the hw-init hash engine */
			tegra_se_write_32(SHA_TASK_CONFIG_0, SE_SHA_HW_INIT_HASH_DISABLE);
		}

		/* The last chunk */
		if (chunk_num == (num_chunks - 1)) {
			/* Configure how many messages remaining in the task */
			assert(size_in_bits >= ((chunk_num * CHUNK_SIZE_IN_BYTES_TZDRAM) << 3));
			size_in_bits = size_in_bits - ((chunk_num * CHUNK_SIZE_IN_BYTES_TZDRAM) << 3);
			tegra_se_write_32(SHA_MSG_LEFT_0, (size_in_bits & UINT32_MAX));
			tegra_se_write_32(SHA_MSG_LEFT_1, ((size_in_bits >> 32) & UINT32_MAX));
			tegra_se_write_32(SHA_MSG_LEFT_2, 0x0);
			tegra_se_write_32(SHA_MSG_LEFT_3, 0x0);

			tegra_se_write_32(SHA_OUT_ADDR_0, out_addr_lo);
			tegra_se_write_32(SHA_OUT_ADDR_HI_0, SHA512_OUT_BUF_SIZE |
					((out_addr_hi & SHA512_ADDR_HI_8MSB_40B_MASK)
					<< SHA512_ADDR_HI_8MSB_40B_SHIFT));
			tegra_se_write_32(SHA_OUT_ADDR_HI2_0,
					(out_addr_hi & SHA512_ADDR_HI_24MSB_64B_MASK));

			is_the_last_chunk = true;

			/*
			 * Configure SE engine for the last chunk
			 * Use memory as output destination
			 */
			tegra_se_write_32(SHA_CONFIG_0,
				SE_CONFIG_DST_MEMORY | /* Use memory as output destination */
				SE_CONFIG_ENC_ALG_SHA |
				SE_CONFIG_ENC_MODE_SHA512);
		} else {
			/*
			 * Configure SE engine for the non-last chunks
			 * Use hash register as output destination
			 */
			tegra_se_write_32(SHA_CONFIG_0,
					SE_CONFIG_DST_HASH_REG |
					SE_CONFIG_ENC_ALG_SHA |
					SE_CONFIG_ENC_MODE_SHA512);
		}

		if (tegra_se_wait_for_status_clear(SHA_ERR_STATUS_0) != 0) {
			return -ETIMEDOUT;
		}

		/* Start SHA512 operation */
		ret = tegra_se_start_sha512(is_the_last_chunk);
		if (ret != 0) {
			return ret;
		}

		if (tegra_se_wait_for_status_clear(SHA_ERR_STATUS_0) != 0) {
			return -ETIMEDOUT;
		}
	}

	/* Flush the cache to ensure the hash results are visible */
	flush_dcache_range((uintptr_t)hash_ptr, SHA512_OUT_BUF_SIZE);

	return 0;
}
