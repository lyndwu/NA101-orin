/*
 * Copyright (c) 2024, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

/* Header file containing all RIST Controller related defines and APIs */

#ifndef __PLAT_RIST_CTRL_H__
#define __PLAT_RIST_CTRL_H__

#include <assert.h>
#include <lib/mmio.h>
#include <lib/xlat_tables/xlat_tables_v2.h>
#include <tegra_platform.h>
#include <tegra_private.h>
#include <tegra_def.h>

#define RIST_CTRL_ID_0				U(0)
#define RIST_CTRL_ID_1				U(1)
#define RIST_CTRL_ID_CNT			U(2)

/*
 * The list of CPUs belonging to each controller are expressed as a range
 * [*CPU_START, *CPU_END] following defines specify the range for each
 * controller.
 */
#define RIST_CTRL_0_AFF2_START			U(0x8)
#define RIST_CTRL_0_AFF2_END			U(0xd)
#define RIST_CTRL_1_AFF2_START			U(0x0)
#define RIST_CTRL_1_AFF2_END			U(0x7)

/* Core clock sources */
#define RIST_CORE_CLOCK_NAFLL			U(0x1)
#define RIST_CORE_CLOCK_PLLX			U(0x2)

/* RIST TID Fault Model types */
#define FM_INVALID_OEM_ENTRY			U(0x0)
#define FM_STUCK_AT_ONLY			U(0x1)
#define FM_AT_SPEED_ONLY			U(0x2)
#define FM_STUCK_AT_AND_AT_SPEED		U(0x3)

/* RIST error codes starts after values from errno.h end and leaving a gap */
#define RIST_ERR_BAD_CLK_RATE			U(0x100)

/* RIST sequencer status HW codes */
#define RIST_SEQ_STATUS_PASS			U(0x1)
/* RIST sequencer SW state */
#define RIST_SEQ_STATUS_INVALID			U(0xff)

/* Temporary Timeout values to be specified by SSG after bringup */
#define RIST_SEQ_SHUTDOWN_TIMEOUT_VAL_LSB	U(0x608F3D00)
#define RIST_SEQ_SHUTDOWN_TIMEOUT_VAL_MSB	U(0)
#define RIST_SEQ_EMMCCTRL_TIMEOUT_VAL		U(0x1312D00)
#define RIST_SEQ_MSC_TIMEOUT_VAL		U(0x1312D00)
#define RIST_SEQ_LBISTTOP_TIMEOUT_VAL		U(0x1312D00)

/* shifts and masks for bit fields */

#define RIST_IXDB_AWPROT_MASK			U(0x7)
#define RIST_IXDB_AWPROT_SHIFT			U(5)

#define RIST_SSN_SCANOUT_VAL_SHIFT		U(10)
#define RIST_SSN_SCANOUT_VAL_MASK		U(0x1F)
#define RIST_SSN_SCANOUT_MASK_SHIFT		U(9)
#define RIST_SSN_SCANOUT_MASK_MASK		U(0x1)
#define RIST_SSN_SCANOUT_ENB_SHIFT		U(8)
#define RIST_SSN_SCANOUT_ENB_MASK		U(0x1)

#define RIST_SSN_SCANIN_VAL_SHIFT		U(3)
#define RIST_SSN_SCANIN_VAL_MASK		U(0x1F)
#define RIST_SSN_SCANIN_MASK_SHIFT		U(2)
#define RIST_SSN_SCANIN_MASK_MASK		U(0x1)
#define RIST_SSN_SCANIN_ENB_SHIFT		U(1)
#define RIST_SSN_SCANIN_ENB_MASK		U(0x1)

#define RIST_SSN_ROOT_LA_CLAMP_SHIFT		U(0)
#define RIST_SSN_ROOT_LA_CLAMP_MASK		U(0x1)

#define RIST_HASH_PACKET_ENABLE_SHIFT		U(1)
#define RIST_HASH_PACKET_ENABLE_MASK		U(0x3F)
#define RIST_HASH_CACHE_MISS_SHIFT		U(13)
#define RIST_HASH_CACHE_MISS_MASK		U(0x3F)

#define RIST_SKIP_TEST_EXECUTION_SHIFT		U(7)
#define RIST_SKIP_TEST_EXECUTION_MASK		U(0x3F)

#define RIST_CLOCK_DISABLE_MASK			U(0x1)
#define RIST_SEQ_FAST_CLOCK_DISABLE_SHIFT	U(6)
#define RIST_MTC_FAST_CLOCK_DISABLE_SHIFT	U(7)
#define RIST_MTC_SLOW_CLOCK_DISABLE_SHIFT	U(8)
#define RIST_JTAG_SLOW_CLOCK_DISABLE_SHIFT	U(9)
#define RIST_MSC_FAST_CLOCK_DISABLE_SHIFT	U(10)
#define RIST_MSC_SEC_CLOCK_DISABLE_SHIFT	U(11)

#define RIST_IXDB_CLK_CONFIG_EN_MASK		U(0x1)
#define RIST_IXDB_CLK_CONFIG_EN_SHIFT		U(0)

#define RIST_MCC_RESULT_WB_SHIFT		U(0)
#define RIST_MCC_RESULT_WB_MASK			U(0x3F)

#define RIST_SEQ_STATUS_SHIFT			U(1)
#define RIST_SEQ_STATUS_MASK			U(0x3)

#define RIST_CLOCK_EN_CLR_SHIFT			U(4)
#define RIST_CLOCK_EN_CLR_MASK			U(0x1)
#define RIST_TRIGGER_IRQ_CLR_SHIFT		U(1)
#define RIST_TRIGGER_IRQ_CLR_MASK		U(0x1)

#define RIST_CONNECTOR_MODE_SHIFT		U(0)
#define RIST_CONNECTOR_MODE_MASK		U(0x1)
#define RIST_CONNECTOR_RESET_SHIFT		U(1)
#define RIST_CONNECTOR_RESET_MASK		U(0x1)

#define RIST_CARVEOUT_LOCK_MASK			ULL(0x1)
#define RIST_CARVEOUT_LOCK_SHIFT		ULL(63)
#define RIST_CARVEOUT_MASK_VAL			GENMASK(47, 12)
#define RIST_CARVEOUT_TOM_EN_MASK		ULL(0x1)
#define RIST_CARVEOUT_TOM_EN_SHIFT		ULL(62)

#define RIST_CLK_MUX_CORE_SEL0_SHIFT		U(0)
#define RIST_CLK_MUX_CORE_SEL1_SHIFT		U(1)
#define RIST_CLK_MUX_CORE_SEL_MASK		U(0x1)
#define RIST_CLK_MUX_CORE_SEL_PLLX_VAL		U(0x1)
#define RIST_CLK_MUX_CORE_SEL_NAFLL_VAL		U(0x0)

/*
 * enum rist_ctrl_states_t
 * @brief HW controller and platform states
 *
 * Valid transitions for per controller state:
 * RIST_CTRL_RESET --> RIST_CTRL_DIAG_START --> RIST_CTRL_DIAG_PASS/FAIL -->
 * RIST_CTRL_READY --> RIST_CTRL_TRIGGER_START --> RIST_CTRL_TRIGGER_DONE -->
 * RIST_CTRL_READY
 *
 * Valid transitions for platform state:
 * RIST_CTRL_RESET --> RIST_CTRL_DIAG_START --> RIST_CTRL_DIAG_PASS/FAIL -->
 * RIST_CTRL_READY
 * The transition from DIAG_START to DIAG_PASS only happens when all
 * controllers on the socket have finished diagnostic initialization
 * successfully.
 *
 * The transition from DIAG_PASS to CTRL_READY happens only after the diag
 * state has been queried by the client.
 */
typedef enum rist_ctrl_states {
	/** reset state, seen after coldboot and SC7 */
	RIST_CTRL_RESET = 0,
	/** diagnostic initialization has started, seen only once after reset */
	RIST_CTRL_DIAG_START,
	/**
	 * diagnostic initialization has passed, platform and controller
	 * allowed to accept new requests
	 */
	RIST_CTRL_DIAG_PASS,
	/**
	 * diagnostic initialization has passed, platform and controller
	 * **not allowed** to accept **any** new requests. RIST cannot be run
	 * on the platform
	 */
	RIST_CTRL_DIAG_FAIL,
	/**
	 * controller/platform are ready to receive requests. End state for
	 * platform state variable
	 */
	RIST_CTRL_READY,
	/** controller started RIST on a core */
	RIST_CTRL_TRIGGER_START,
	/** controller completed RIST on a core */
	RIST_CTRL_TRIGGER_DONE
} rist_ctrl_states_t;

/**
 * struct rist_ctrl_info_t
 * @brief Holds all HW controller related info
 *
 * Top level structure for holding all HW controller related info, not to be
 * shared outside of RIST related modules.
 */
typedef struct rist_ctrl_info {
	/** per controller state */
	rist_ctrl_states_t per_ctrl_state[RIST_CTRL_ID_CNT];
	/** global state for tracking the RIST state of entire platform */
	rist_ctrl_states_t plat_state;
	/**
	 * status of hw controller after TRIGGER operation, resets after
	 * status has been read by the client once.
	 */
	uint64_t per_ctrl_status[RIST_CTRL_ID_CNT];
	/** per core current clock source */
	uint32_t per_cpu_clk_src[PLATFORM_CORE_COUNT];
} rist_ctrl_info_t;

/**
 * struct tid_start_packet_t
 * @brief Structure to hold the RIST TID table start packet
 *
 * The actual start packet contains a variable sized field called
 * "tid_per_slice". This structure contains the contents of the start packet
 * minus the variable sized "tid_per_slice".
 */
typedef struct __attribute__((packed)) tid_start_packet {
	/** expected pattern 0x5a */
	uint8_t header;
	/** start address of list of hashes lsb */
	uint32_t hash_packet_addr_lsb;
	/** start address of list of hashes msb */
	uint32_t hash_packet_addr_msb;
	/** size of list of hashes */
	uint32_t hash_packet_size;
	/** start of subset of hashes to be cached in hw */
	uint32_t hash_cache_start_index;
	/** end of subset of hashes to be cached in hw */
	uint32_t hash_cache_end_index;
	/**
	 * Total number of TID packets, even though its 1byte max number of
	 * supported TIDs on T264 is 96 which is calculated based on the width
	 * of tid_per_slice.
	 */
	uint8_t total_tids;
	/** Num of FTTI windows determines the size of "tid_per_slice" array */
	uint8_t total_ftti_windows;
} tid_start_packet_t;

/**
 * struct tid_per_slice_t
 * @brief list of TIDs to be run per FTTI
 *
 * This is the variable part of the start packet and is being stored in a
 * separate struct to make offset calculation easier. This field is not meant
 * to be used by EL3, but since the same table gets flashed into the lower EL
 * memory, EL3 will have to live with its existence.
 *
 * Note that the maximum number of TIDs that can be in this list is 96, so even
 * though the "total_tids" field is 1byte which means it could theoretically
 * support 256 TIDs, this array determines the actual number of TIDs that will
 * be used.
 */
typedef struct __attribute__((packed)) tid_per_slice {
	uint8_t tid_arr[12];
} tid_per_slice_t;

/**
 * struct tid_oem_packet_t
 * @brief OEM defined part of the TID table
 *
 * This structure contains the fault model and ram clear options selected by
 * the OEM. Each TID also specifies these fields and SW must make sure it
 * selects the right TIDs based on the OEM fields.
 */
typedef struct __attribute__((packed)) tid_oem_packet {
	/** fault model - stuck at or at speed */
	uint8_t fault_model;
	/** RAM clear configuration */
	uint8_t ram_clear;
} tid_oem_packet_t;

/** struct tid_packet_t
 * @brief Fixed size per TID packet
 *
 * This reprenents the per TID packet in the TID table, the number of such
 * packets is determined by "total_tids" field in the start packet.
 */
typedef struct __attribute__((packed)) tid_packet {
	/** TID packet number */
	uint8_t tid_packet_num;
	/** physical core on which the TID is expected to run */
	uint64_t core_mpidr;
	/** test slice number - unused by EL3 */
	uint8_t test_slice;
	/** test identifier number - issued by client */
	uint16_t test_id;
	/** start address of the header for the TID lsb */
	uint32_t tid_start_addr_lsb;
	/** start address of the header for the TID msb */
	uint32_t tid_start_addr_msb;
	/** fault model - stuck at or at speed */
	uint8_t fault_model;
	/** clock source PLL or NAFLL */
	uint8_t clock_src;
	/** RAM clear configuration */
	uint8_t ram_clear;
	/** Test slice is valid -- unused by EL3 */
	uint8_t test_slice_invalid;
} tid_packet_t;

/**
 * struct plat_rist_params_t
 * @brief Holds all the platform level configuration data parsed from the
 * manifest and received in RIST_SETUP SMC
 */
typedef struct plat_rist_params {
	/** per socket TVT table address and size */
	uint64_t tvt_addr[PLATFORM_SOCKET_COUNT];
	uint64_t tvt_size[PLATFORM_SOCKET_COUNT];
	/** per socket TID table address */
	uintptr_t tid_table_addr[PLATFORM_SOCKET_COUNT];
	uintptr_t event_buffer[PLATFORM_SOCKET_COUNT];
	/** pll select */
	uint32_t clock_src;
	/** debug mode */
	bool debug_mode;
	/** rma mode */
	bool rma_mode;
	/* use engineering key for auth */
	bool use_engg_key;
	/* disable BCA auth on images */
	bool bca_disable;
	/* mask interrupts via RIST_SEQ_INTERRUPT_MASK_COND register */
	uint32_t intr_mask;
	/** Mask ODC error via RIST_SEQ_MTC_CONFIG register */
	uint32_t odc_err_mask_enb;
	/** Mask ECC error via RIST_SEQ_MTC_CONFIG register */
	uint32_t ecc_err_mask_enb;
	/** Mask BRESP error in RIST_IXDB_PLM3_INT_MASK register */
	uint32_t bresp_err_mask_enb;
	/** Mask RRESP error in RIST_IXDB_PLM3_INT_MASK register */
	uint32_t rresp_err_mask_enb;
	/** Mask DMA_FT error in RIST_IXDB_PLM3_INT_MASK register */
	uint32_t dma_ft_err_mask_enb;
	/** Stop PLM3 AXI timer via RIST_IXDB_PLM3_TIMER_STOP register */
	uint32_t plm3_timer_stop;
	/* enable result status WB */
	bool results_wb_enb;
	/* override clock source checks to allow dynamic PLLX <-> NAFLL switch */
	bool allow_clk_switch;
} plat_rist_params_t;

/**
 * @brief Holds the timestamps for all the RIST events
 */
#define RIST_EVENT_SDI_START		U(0)
#define RIST_EVENT_SDI_END		U(1)
#define RIST_EVENT_TRIGGER_START	U(2)
#define RIST_EVENT_TRIGGER_END		U(3)
#define RIST_EVENT_COUNT		(RIST_EVENT_TRIGGER_END + 1U)

/*
 * Wrappers for writing to RIST controller interfaces - Maths Sequencer, IXDB
 * and CREG.
 */

/**
 * @brief Write to IXDB MMIO register
 *
 * @param [in] ctrl	RIST HW Controller ID
 * @param [in] reg	IXDB register offset
 * @param [in] val	Value to be written to the register
 */
static inline void rist_ixdb_write_32(uint32_t id, uintptr_t reg,
					   uint32_t val)
{
	if (id < RIST_CTRL_ID_CNT) {
		uint64_t base = (id == RIST_CTRL_ID_0) ? RIST_IXDB_0_BASE :
							 RIST_IXDB_1_BASE;
		if (tegra_platform_is_fpga() && (base == RIST_IXDB_1_BASE)) {
			VERBOSE("Skip IXDB1 Write on FPGA\n");
		} else {
			mmio_write_32((base + reg), val);
		}
	} else {
		ERROR("Invalid controller ID\n");
	}

	return;
}

/**
 * @brief Read IXDB MMIO register
 *
 * @param [in] ctrl	RIST HW Controller ID
 * @param [in] reg	IXDB register offset
 *
 * @return Value read from the register
 */
static inline uint32_t rist_ixdb_read_32(uint32_t id, uintptr_t reg)
{
	uint32_t val = 0;

	if (id < RIST_CTRL_ID_CNT) {
		uint64_t base = (id == RIST_CTRL_ID_0) ? RIST_IXDB_0_BASE :
							 RIST_IXDB_1_BASE;
		if (tegra_platform_is_fpga() && (base == RIST_IXDB_1_BASE)) {
			VERBOSE("Skip IXDB1 read on FPGA\n");
		} else {
			val = mmio_read_32(base + reg);
		}
	} else {
		ERROR("Invalid controller ID\n");
	}

	return val;
}

/**
 * @brief Write to Maths Sequencer MMIO register
 *
 * @param [in] ctrl	RIST HW Controller ID
 * @param [in] reg	Maths Sequencer register offset
 * @param [in] val	Value to be written to the register
 */
static inline void rist_seq_write_32(uint32_t id, uintptr_t reg,
				       uint32_t val)
{
	if (id < RIST_CTRL_ID_CNT) {
		uint64_t base = (id == RIST_CTRL_ID_0) ? RIST_SEQ_0_BASE :
							 RIST_SEQ_1_BASE;
		if (tegra_platform_is_fpga() && (base == RIST_SEQ_1_BASE)) {
			VERBOSE("Skip SEQ1 Write on FPGA\n");
		} else {
			mmio_write_32((base + reg), val);
		}
	} else {
		ERROR("Invalid controller ID\n");
	}

	return;
}

/**
 * @brief Read Maths Sequencer MMIO register
 *
 * @param [in] ctrl	RIST HW Controller ID
 * @param [in] reg	Maths Sequencer register offset
 *
 * @return Value read from the register
 */
static inline uint32_t rist_seq_read_32(uint32_t id, uintptr_t reg)
{
	uint32_t val = 0;

	if (id < RIST_CTRL_ID_CNT) {
		uint64_t base = (id == RIST_CTRL_ID_0) ? RIST_SEQ_0_BASE :
							 RIST_SEQ_1_BASE;
		if (tegra_platform_is_fpga() && (base == RIST_SEQ_1_BASE)) {
			VERBOSE("Skip IXDB1 read on FPGA\n");
		} else {
			val = mmio_read_32(base + reg);
		}
	} else {
		ERROR("Invalid controller ID\n");
	}

	return val;
}

/**
 * @brief Wrapper for reading specified CREG register
 *
 * @param [in] reg	CREG register address to be read
 *
 * @return Value read from the register
 */
static inline uint64_t rist_creg_read_64(uintptr_t reg)
{
	return mmio_read_64(reg);
}

/**
 * @brief Wrapper for Writing to a CREG register
 *
 * @param [in] reg	CREG register address
 * @param [in] val	Value to be written to the register
 */
static inline void rist_creg_write_64(uintptr_t reg, uint64_t val)
{
	mmio_write_64(reg, val);
}

/* RIST HW controller interfaces */
int32_t rist_ctrl_setup(uint64_t tvt_addr, uint64_t tvt_size,
			uintptr_t tid_table_addr);
void rist_ctrl_irq_handler(uint32_t irq_num);
int32_t rist_ctrl_get_status(uint64_t cpu, uint64_t *ist_status);
int32_t rist_ctrl_trigger(uint64_t tid, uint32_t clock_src);
int32_t rist_tid_table_init(uintptr_t tid_table_addr);
tid_start_packet_t *rist_tid_get_start_packet(void);
tid_packet_t *rist_tid_get_tid_packet(uint16_t test_id, uint32_t clock_src);
plat_rist_params_t *plat_rist_get_params(void);
void plat_rist_log_event(uint32_t id, uint32_t event);
#endif /* __PLAT_RIST_CTRL_H__ */
