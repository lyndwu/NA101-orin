/*
 * Copyright (c) 2024, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <errno.h>
#include <rist_ctrl.h>

#define RIST_TID_TABLE_MAGIC		U(0x5A)

/**
 * @brief TID start packet
 *
 * start packet is at the start of the TID table
 */
static tid_start_packet_t *start_packet;

/**
 * @brief TID Slice array
 *
 * start packet contains a variable sized slices field which is 12 bytes
 * per ftti. The number of ftti is specified by total_ftti_windows field in the
 * start packet.
 */
static tid_per_slice_t *slice_arr;

/**
 * @brief OEM settings packet
 *
 * finally the start packet contains the oem packet
 */
static tid_oem_packet_t *oem_packet;

/**
 * @brief Array of TID packets
 * at the end of start packet there are fixed sized tid packets where the
 * number of packets is specified by the total_tids field in the start packet
 */
static tid_packet_t *tid_packet_arr;

/** @brief boolean to track tid table initialization */
static bool tid_table_init_done = false;

#if RIST_TID_DEBUG
/**
 * @brief dump out the TID tables for debug purposes
 */
static void rist_tid_table_dump(void)
{
	NOTICE("start packet contents: header:0x%x\nhash_packet_addr_lsb:0x%x\n"
		"hash_packet_addr_msb:0x%x\nhash_packet_size:0x%x\n"
		"hash_cache_start_index:0x%x\nhash_cache_end_index:0x%x\n"
		"total_tids:0x%x\ntotal_ftti_windows:0x%x\n",
			start_packet->header, start_packet->hash_packet_addr_lsb,
			start_packet->hash_packet_addr_msb,
			start_packet->hash_packet_size,
			start_packet->hash_cache_start_index,
			start_packet->hash_cache_end_index,
			start_packet->total_tids,
			start_packet->total_ftti_windows);

	for (uint32_t i = 0; i < start_packet->total_ftti_windows; i++) {
		tid_per_slice_t *slice = slice_arr + i;
		NOTICE("slice[%d] :", i);
		for (uint32_t j = 0; j < 12; j++) {
			NOTICE("%d ", slice->tid_arr[j]);
		}
		NOTICE("\n");
	}

	for (uint32_t i = 0; i < start_packet->total_tids; i++) {
		NOTICE("0x%d 0%lx 0x%x 0x%x 0x%x 0x%x 0x%x 0x%x 0x%x 0x%x\n",
			tid_packet_arr[i].tid_packet_num,
			tid_packet_arr[i].core_mpidr,
			tid_packet_arr[i].test_slice,
			tid_packet_arr[i].test_id,
			tid_packet_arr[i].tid_start_addr_lsb,
			tid_packet_arr[i].tid_start_addr_msb,
			tid_packet_arr[i].fault_model,
			tid_packet_arr[i].clock_src,
			tid_packet_arr[i].ram_clear,
			tid_packet_arr[i].test_slice_invalid);
	}

	NOTICE("oem_packet: 0x%x 0x%x\n", oem_packet->fault_model,
			oem_packet->ram_clear);
}
#endif

/**
 * @brief parse the tid table from TZDRAM
 *
 * If TID table initialization fails, RIST shouldn't be allowed and a RIST RAS
 * security error should be raised.
 * The pointer to TID table is passed via the manifest and is stored in the
 * platform params during boot. This function mmaps the data store the offsets
 * to start_packet, tid_packet and oem_packet once per boot/resume cycle.
 * This mmap should be done only once during setup phase so that the offsets
 * can be used during runtime for calculating the offsets into the test data.
 *
 * @param[in] tid_table_addr	pointer to the TID table address in TZDRAM
 *
 * @return 0 if valid table was found
 * @return -EAUTH if no table was found at address specified in TZDRAM
 * @return -ENOENT if tid_table_addr is missing from platform params
 */
int32_t rist_tid_table_init(uintptr_t tid_table_addr)
{
	int32_t ret;

	if (tid_table_init_done) {
		return 0;
	}

	if (tid_table_addr == 0) {
		return -ENOENT;
	}

	VERBOSE("Reading tid_table from:0x%lx\n", tid_table_addr);

	ret = mmap_add_dynamic_region(tid_table_addr,
				      tid_table_addr, PAGE_SIZE,
				      MT_DEVICE | MT_RW | MT_SECURE);

	if (ret != 0) {
		ERROR("Failed to allocate memory for tid table rc:%d\n", ret);
		return -ENOMEM;
	}

	start_packet = (tid_start_packet_t *)(tid_table_addr);
	slice_arr = (tid_per_slice_t *)(tid_table_addr +
			sizeof(tid_start_packet_t));
	oem_packet = (tid_oem_packet_t *)((uintptr_t)slice_arr +
			(sizeof(tid_per_slice_t) *
			start_packet->total_ftti_windows));
	tid_packet_arr = (tid_packet_t *)((uintptr_t)oem_packet +
			sizeof(tid_oem_packet_t));

	if (start_packet->header == RIST_TID_TABLE_MAGIC) {
		tid_table_init_done = true;
#if RIST_TID_DEBUG
		rist_tid_table_dump();
#endif
		ret = 0;
	} else {
		mmap_remove_dynamic_region(tid_table_addr, PAGE_SIZE);
		ret = -EAUTH;
	}

	return ret;
}

/**
 * @brief check if the selected test type is allowed by the OEM packet
 *
 * The OEM packet acts as a gatekeeper to what test types are allowed to run on
 * the system, check the fault model type of the TID and make sure it matches
 * what is present in the OEM packet. Since the TID is selected by the user
 * this check prevents an invalid TID from running on the system.
 *
 * @param[in] tid_test_type		Fault model type of the selected TID
 */
static bool rist_tid_is_test_type_allowed(uint32_t tid_test_type)
{
	bool ret;
	switch (oem_packet->fault_model) {
	case FM_STUCK_AT_ONLY:
		ret = (tid_test_type == FM_STUCK_AT_ONLY);
		break;
	case FM_AT_SPEED_ONLY:
		ret = (tid_test_type == FM_AT_SPEED_ONLY);
		break;
	case FM_STUCK_AT_AND_AT_SPEED:
		ret = (tid_test_type == FM_AT_SPEED_ONLY ||
		       tid_test_type == FM_STUCK_AT_ONLY);
		break;
	case FM_INVALID_OEM_ENTRY:
		ret = false;
		break;
	default:
		ret = false;
		break;
	}

	return ret;
}

/**
 * @brief find the TID packet corresponding to the specified test_id
 *
 * Each TID packet has a test_id field which is used by this function to
 * determine if the packet matches the requested test id. The Test ID
 * themselves are expected to be unique. The TID packet contains additional
 * hw configuration parameters that are used for programming the HW, return
 * the entire TID packet to the caller so that they can extract the required
 * information.

 * @param [in] test_id	Test ID of the test vector that is going to be run
 * @return pointer to tid_packet_t if a valid TID packet is found, NULL
 * otherwise
 */
tid_packet_t *rist_tid_get_tid_packet(uint16_t test_id, uint32_t clk_src)
{
	tid_packet_t *tid_packet = NULL;

	if (!tid_table_init_done) {
		return NULL;
	}

	for (uint32_t i = 0; i < start_packet->total_tids; i++) {
		tid_packet = &tid_packet_arr[i];
		if (tid_packet->test_id == test_id) {
			break;
		}
	}

	if (tid_packet == NULL) {
		return NULL;
	}

	/* verify test slice is valid */
	if (tid_packet->test_slice_invalid != 0U) {
		ERROR("RIST: Requested TID:%d maps to invalid slice\n", test_id);
		return NULL;
	}

	/* verify requested TID is allowed by OEM settings */
	if (!rist_tid_is_test_type_allowed(tid_packet->fault_model) ||
		 tid_packet->ram_clear != oem_packet->ram_clear) {
		ERROR("RIST: requested TID:%d not permitted\n", test_id);
		ERROR("RIST: OEM settings - fault_mode:%d, ram_clear:%d\n",
			oem_packet->fault_model, oem_packet->ram_clear);
		return NULL;
	}

	plat_rist_params_t *params = plat_rist_get_params();
	/* verify requested TID matches the selected mode during RIST_SETUP */
	if (tid_packet->clock_src != clk_src) {
		if (params->debug_mode && params->allow_clk_switch) {
			VERBOSE("RIST: bypassing clock check\n");
		} else {
			ERROR("RIST: Requested TID:%d doesn't match selected mode\n",
				test_id);
			ERROR("RIST: TID clk_src:%d, ram_clear:%d\n",
				tid_packet->clock_src, tid_packet->ram_clear);
			ERROR("RIST: Selected clk_src:%d\n", clk_src);
			return NULL;
		}
	}

	return tid_packet;
}

/**
 * @brief find the start packet in the TID table data
 *
 * The variable sized TID start packet contains information about the hashes
 * which is required for programming the controller. Return the entire start
 * packet to the caller so that they can extract the required information.
 *
 * @return pointer to tid_start_packet_t if a valid TID table is present in
 * memory, NULL otherwise.
 */
tid_start_packet_t *rist_tid_get_start_packet(void)
{
	return ((tid_table_init_done) ? start_packet : NULL);
}
