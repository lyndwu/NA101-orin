/*
 * Copyright (c) 2022-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <arch_helpers.h>
#include <common/fdt_wrappers.h>
#include <errno.h>
#include <lib/mmio.h>
#include <lib/libfdt/libfdt.h>
#include <lib/xlat_tables/xlat_tables_defs.h>
#include <lib/xlat_tables/xlat_tables_v2.h>
#include <memctrl_v2.h>
#include <platform_def.h>
#include <slc_ctrl.h>
#include <tegra_sivc.h>
#include <tegra264_private.h>
#include <tegra_def.h>
#include <tegra_platform.h>
#include <tegra_private.h>
#include <unified_logging.h>

#define MC_GSC_ID_START			U(1)
#define MC_GSC_ID_END			U(31)
#define MC_GSC_LITE_ID_START		U(32)
#define MC_GSC_LITE_ID_END		U(42)
#define MC_GSC_MAX_COUNT		U(42)

/* MMCRAB register fields */
#define MMCRAB64_LOCK_BIT		BIT(63)

/* max number of allowed GSC configs in manifest */
#define PLAT_MAX_GSC_CFG_CNT		U(8)

/* defines for indexing into the mmcrab_regs property */
#define MMCRAB_BOM			U(0)
#define MMCRAB_TOM			U(1)
#define MMCRAB_MASK			U(2)
/* max size of the mmcrab_regs property */
#define MMCRAB_REG_CNT			U(3)

/* defines for indexing into the mc_base_regs property */
#define MC_HI				U(0)
#define MC_LO				U(1)
#define MC_SZ				U(2)
/* max size of the mc_regs property */
#define MC_REG_CNT			U(3)

/* defines for indexing into the mc_cfg_regs property */
#define MC_CFG_0			U(0)
#define MC_CFG_1			U(1)
/* max size of the mc_cfg_regs property */
#define MC_CFG_REG_CNT			U(2)

/* max size of the mc_access_regs and mc_force_internal_access_properties */
#define MC_ACCESS_REGS_CNT		U(15)

#define SCC_GSC_CARVEOUT_MAX_RW_OFFSET	(SCC_GSC_CARVEOUT_RW_BASE + \
					 SCC_GSC_CARVEOUT_REG_MASK + \
					 (SCC_GSC_CARVEOUT_REG_STRIDE * MC_GSC_MAX_COUNT) + \
					 (SCC_SLICE_STRIDE * SCF_SLICE_ID_MAX))

#define SCC_GSC_CARVEOUT_MAX_WO_OFFSET	(SCC_GSC_CARVEOUT_WO_BASE + \
					 SCC_GSC_CARVEOUT_REG_MASK + \
					 (SCC_GSC_CARVEOUT_REG_STRIDE * MC_GSC_MAX_COUNT))

struct gsc_boot_config {
	bool valid;
	uint32_t gsc_phy_id;
	uint32_t socket_id;
	uint64_t mmcrab_regs[MMCRAB_REG_CNT];
	uint32_t mc_base_regs[MC_REG_CNT];
	uint32_t mc_cfg_regs[MC_CFG_REG_CNT];
	uint32_t mc_access_regs[MC_ACCESS_REGS_CNT];
	uint32_t mc_force_access_regs[MC_ACCESS_REGS_CNT];
};
static struct gsc_boot_config gsc_cfg[PLAT_MAX_GSC_CFG_CNT];

/**
 * @brief Determine the offset of GSC register
 *
 * @param[in] id    GSC id, id = 0..30 (GSC1 - GSC31)
 * @param[in] reg   Register name
 * @return Offset to GSC carveout register
 */
#define GSC_REG_DEF(id, reg)		(MC_GSC_##reg + (MC_GSC_STRIDE * id))

/**
 * @brief Determine the offset of GSC LITE register
 *
 * @param[in] id    GSC LITE id, id = 0..10 (GSC LITE32 - GSC LITE42)
 * @param[in] reg   Register name
 * @return Offset to GSC LITE carveout register
 */
#define GSC_LITE_REG_DEF(id, reg)	(MC_GSC_LITE_##reg + (MC_GSC_LITE_STRIDE * id))

/**
 * @brief Compute offset to public mmcrab cregs of GSC carveout per slice
 *
 * @param[in] reg   Register name, reg = BOM/TOM/MASK
 * @param[in] o     GSC id, o = 0..41
 * @param[in] n     Slice id, n = 0..15
 * @return Offset to public mmcrab cregs of GSC carveout per slice
 */
#define SCC_GSC_CARVEOUT_RW_ADDR(reg, o, n) ( \
		(SCC_GSC_CARVEOUT_RW_BASE) +          \
		(SCC_GSC_CARVEOUT_REG_##reg) +        \
		(SCC_GSC_CARVEOUT_REG_STRIDE * o) +   \
		(SCC_SLICE_STRIDE * n))

/**
 * @brief Compute offset to global public mmcrab cregs of GSC carveout
 *
 * @param[in] reg   Register name, reg = BOM/TOM/MASK
 * @param[in] o     GSC id, o = 0..41
 * @return Offset to global public mmcrab cregs of GSC carveout
 */
#define SCC_GSC_CARVEOUT_WO_ADDR(reg, o) ( \
		(SCC_GSC_CARVEOUT_WO_BASE) +       \
		(SCC_GSC_CARVEOUT_REG_##reg) +     \
		(SCC_GSC_CARVEOUT_REG_STRIDE * o))

/*******************************************************************************
 * Handler to return the pointer to the MC's context struct
 ******************************************************************************/
mc_regs_t *plat_memctrl_get_sys_suspend_ctx(void)
{
	return NULL;
}

/*******************************************************************************
 * Handler to restore platform specific settings to the memory controller
 ******************************************************************************/
void plat_memctrl_restore(void)
{
	; /* do nothing */
}

/*******************************************************************************
 * Handler to program platform specific settings to the memory controller
 ******************************************************************************/
void plat_memctrl_setup(void)
{
	; /* do nothing */
}

/*******************************************************************************
 * Handler to program the scratch registers with TZDRAM settings for the
 * resume firmware
 ******************************************************************************/
void plat_memctrl_tzdram_setup(uint64_t phys_base, uint64_t size_in_bytes)
{
	; /* do nothing */
}

/**
 * @brief helper routine for reading the mmcrab register for a given socket
 * @param [in] socket	socket id
 * @param [in] offset	register offset
 * @return value read from the register offset
 */
static uint64_t mmcrab_read_64(uint32_t socket, uint64_t offset)
{
	assert(socket < (uint32_t)PLATFORM_SOCKET_COUNT);
	assert(offset <= SCC_GSC_CARVEOUT_MAX_RW_OFFSET);

	uint64_t reg = TEGRA_CCPLEX_PUBLIC_MMCRAB_BASE + offset +
			TEGRA_REMOTE_CHIP_MEM_OFFSET(socket);

	return mmio_read_64(reg);
}

/**
 * @brief helper routine for writing to mmcrab register for a given socket
 * @param [in] socket	socket id
 * @param [in] offset	register offset
 * @param [in] val	value to be written
 */
static void mmcrab_write_64(uint32_t socket, uint64_t offset, uint64_t val)
{
	assert(socket < (uint32_t)PLATFORM_SOCKET_COUNT);
	assert(offset <= SCC_GSC_CARVEOUT_MAX_WO_OFFSET);

	uint64_t reg = TEGRA_CCPLEX_PUBLIC_MMCRAB_BASE + offset +
			TEGRA_REMOTE_CHIP_MEM_OFFSET(socket);
	mmio_write_64(reg, val);
}

/**
 * @brief helper routine for reading the mcf register for a given socket
 * @param [in] socket	socket id
 * @param [in] offset	register offset
 * @return value read from the register offset
 */
static uint32_t mcf_read_32(uint32_t socket, uint32_t offset)
{
	assert(socket < (uint32_t)PLATFORM_SOCKET_COUNT);
	assert(offset <= (TEGRA_MC_LIMIT - TEGRA_MC_BASE));

	uint64_t reg = TEGRA_MC_BASE + offset +
			TEGRA_REMOTE_CHIP_MEM_OFFSET(socket);

	return mmio_read_32(reg);
}

/**
 * @brief helper routine for writing to mcf register for a given socket
 * @param [in] socket	socket id
 * @param [in] offset	register offset
 * @param [in] val	value to be written
 */
static void mcf_write_32(uint32_t socket, uint32_t offset, uint32_t val)
{
	assert(socket < (uint32_t)PLATFORM_SOCKET_COUNT);
	assert(offset <= (TEGRA_MC_LIMIT - TEGRA_MC_BASE));

	uint64_t reg = TEGRA_MC_BASE + offset +
			TEGRA_REMOTE_CHIP_MEM_OFFSET(socket);
	mmio_write_32(reg, val);
}

/**
 * @brief Program the SCF settings for a given carveout
 *
 * This function does a global broadcast to program the GSC carveout settings
 * in all the SLC slices.
 *
 * @param [in] cfg	Pointer to a given carveout in the gsc_cfg array
 */
static void plat_memctrl_prog_scf(struct gsc_boot_config *cfg)
{
	uint32_t gsc_phy_id = cfg->gsc_phy_id;
	assert((gsc_phy_id >= MC_GSC_ID_START) &&
	       (gsc_phy_id <= MC_GSC_MAX_COUNT));

	/* GSC ID in manifest is 1-indexed, subtract by 1 to get right SCF ID */
	const uint32_t gsc = gsc_phy_id - MC_GSC_ID_START;
	assert(gsc < MC_GSC_MAX_COUNT);

	/*
	 * First clear the TOM fields as they contain an enable bit which
	 * will go into effect as soon as the bom/mask settings are updated.
	 */
	mmcrab_write_64(cfg->socket_id, SCC_GSC_CARVEOUT_WO_ADDR(TOM, gsc),
			0ULL);

	/* set the public mmcrab register for the gsc */
	mmcrab_write_64(cfg->socket_id, SCC_GSC_CARVEOUT_WO_ADDR(BOM, gsc),
			cfg->mmcrab_regs[MMCRAB_BOM]);
	mmcrab_write_64(cfg->socket_id, SCC_GSC_CARVEOUT_WO_ADDR(MASK, gsc),
			cfg->mmcrab_regs[MMCRAB_MASK]);
	mmcrab_write_64(cfg->socket_id, SCC_GSC_CARVEOUT_WO_ADDR(TOM, gsc),
			cfg->mmcrab_regs[MMCRAB_TOM]);
}

/**
 * @brief program the "full" GSC (ID 1 - 31) carveouts
 *
 * Program the GSC full registers using the register values provided in the
 * manifest.
 *
 * @param [in]	cfg	Pointer to a given carveout in the gsc_cfg array
 */
static void plat_memctrl_prog_mcf_gsc_full(struct gsc_boot_config *cfg)
{
	const uint32_t s = cfg->socket_id;

	uint32_t gsc_phy_id = cfg->gsc_phy_id;
	assert((gsc_phy_id >= MC_GSC_ID_START) &&
	       (gsc_phy_id <= MC_GSC_ID_END));

	/*
	* Even though the MCF id is also 1-indexed, the macros for calculating
	* offsets expect a 0-indexed id, so subtract 1 to get the right ID.
	*/
	const uint32_t gsc = gsc_phy_id - MC_GSC_ID_START;
	assert(gsc <= (MC_GSC_ID_END - MC_GSC_ID_START));

	/*
	 * First clear the size field as they contain an enable bit which
	 * will go into effect as soon as other settings are updated.
	 */
	mcf_write_32(s, GSC_REG_DEF(gsc, SIZE_128KB), 0U);

	mcf_write_32(s, GSC_REG_DEF(gsc, BOM_HI), cfg->mc_base_regs[MC_HI]);
	mcf_write_32(s, GSC_REG_DEF(gsc, BOM), cfg->mc_base_regs[MC_LO]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CFG1), cfg->mc_cfg_regs[MC_CFG_1]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS0),
			cfg->mc_access_regs[0]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS1),
			cfg->mc_access_regs[1]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS2),
			cfg->mc_access_regs[2]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS3),
			cfg->mc_access_regs[3]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS4),
			cfg->mc_access_regs[4]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS5),
			cfg->mc_access_regs[5]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS6),
			cfg->mc_access_regs[6]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS7),
			cfg->mc_access_regs[7]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS8),
			cfg->mc_access_regs[8]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS9),
			cfg->mc_access_regs[9]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS10),
			cfg->mc_access_regs[10]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS11),
			cfg->mc_access_regs[11]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS12),
			cfg->mc_access_regs[12]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS13),
			cfg->mc_access_regs[13]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_ACCESS14),
			cfg->mc_access_regs[14]);

	/* only GSC full (ID 1 - 31) registers have the FORCE_INTERNAL regs */
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS0),
			cfg->mc_force_access_regs[0]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS1),
			cfg->mc_force_access_regs[1]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS2),
			cfg->mc_force_access_regs[2]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS3),
			cfg->mc_force_access_regs[3]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS4),
			cfg->mc_force_access_regs[4]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS5),
			cfg->mc_force_access_regs[5]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS6),
			cfg->mc_force_access_regs[6]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS7),
			cfg->mc_force_access_regs[7]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS8),
			cfg->mc_force_access_regs[8]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS9),
			cfg->mc_force_access_regs[9]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS10),
			cfg->mc_force_access_regs[10]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS11),
			cfg->mc_force_access_regs[11]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS12),
			cfg->mc_force_access_regs[12]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS13),
			cfg->mc_force_access_regs[13]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CLIENT_FORCE_INTERNAL_ACCESS14),
			cfg->mc_force_access_regs[14]);

	/* this has the lock bit and must be done at the end */
	mcf_write_32(s, GSC_REG_DEF(gsc, SIZE_128KB), cfg->mc_base_regs[MC_SZ]);
	mcf_write_32(s, GSC_REG_DEF(gsc, CFG0), cfg->mc_cfg_regs[MC_CFG_0]);
}

/**
 * @brief program the "lite" GSC carveouts (ID 32 - 42)
 *
 * API to program the GSC registers for "lite" carveouts which don't have the
 * FORCE_INTERNAL_ACCESS registers.
 *
 * @param [in]	cfg	Pointe to a given carveout in the gsc_cfg array
 */
static void plat_memctrl_prog_mcf_gsc_lite(struct gsc_boot_config *cfg)
{
	const uint32_t s = cfg->socket_id;

	uint32_t gsc_phy_id = cfg->gsc_phy_id;
	assert((gsc_phy_id >= MC_GSC_LITE_ID_START) &&
	       (gsc_phy_id <= MC_GSC_LITE_ID_END));

	/* GSC_REG* macros expect a 0-indexed ID, gsc_phy_id is 1-indexed */
	const uint32_t gsc = gsc_phy_id - MC_GSC_LITE_ID_START;
	assert(gsc <= (MC_GSC_LITE_ID_END - MC_GSC_LITE_ID_START));

	/*
	 * First clear the size fields as they contain an enable bit which
	 * will go into effect as soon as the bom/tom or other settings are
	 * modified
	 */
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, SIZE_128KB), 0U);

	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, BOM_HI), cfg->mc_base_regs[MC_HI]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, BOM), cfg->mc_base_regs[MC_LO]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CFG1), cfg->mc_cfg_regs[MC_CFG_1]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS0),
			cfg->mc_access_regs[0]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS1),
			cfg->mc_access_regs[1]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS2),
			cfg->mc_access_regs[2]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS3),
			cfg->mc_access_regs[3]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS4),
			cfg->mc_access_regs[4]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS5),
			cfg->mc_access_regs[5]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS6),
			cfg->mc_access_regs[6]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS7),
			cfg->mc_access_regs[7]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS8),
			cfg->mc_access_regs[8]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS9),
			cfg->mc_access_regs[9]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS10),
			cfg->mc_access_regs[10]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS11),
			cfg->mc_access_regs[11]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS12),
			cfg->mc_access_regs[12]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS13),
			cfg->mc_access_regs[13]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CLIENT_ACCESS14),
			cfg->mc_access_regs[14]);

	/* this has the lock bit and must be done at the end */
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, SIZE_128KB),
			cfg->mc_base_regs[MC_SZ]);
	mcf_write_32(s, GSC_LITE_REG_DEF(gsc, CFG0),
			cfg->mc_cfg_regs[MC_CFG_0]);
}

/**
 * @brief Program the MCF settings for a given carveout
 * @param [in] cfg	Pointer to a given carveout in the gsc_cfg array
 */
static void plat_memctrl_prog_mcf(struct gsc_boot_config *cfg)
{
	if (cfg->gsc_phy_id <= MC_GSC_ID_END) {
		plat_memctrl_prog_mcf_gsc_full(cfg);
	} else if (cfg->gsc_phy_id <= MC_GSC_LITE_ID_END) {
		plat_memctrl_prog_mcf_gsc_lite(cfg);
	} else {
		/* gsc_phy_id should never be invalid */
		PUBLISH_ERROR_CODE_AND_ASSERT(ERROR_IVALID_GSC_PHY_ID, true);
	}
}

/**
 * @brief Check if the GSC is locked in the MCF
 *
 * This function checks if the GSC config in the MCF is locked or not.
 *
 * @param [in]	idx	index into gsc_cfg array
 * @return true if the GSC is unlocked and TZ access is enabled, false
 * otherwise
 */
static bool plat_memctrl_mcf_is_gsc_locked(uint32_t idx)
{
	uint32_t gsc_phy_id = gsc_cfg[idx].gsc_phy_id;
	assert((gsc_phy_id >= MC_GSC_ID_START) &&
	       (gsc_phy_id <= MC_GSC_MAX_COUNT));

	/* GSC_REG* macros expect a 0-indexed ID, gsc_phy_id is 1-indexed */
	const uint32_t gsc = (gsc_phy_id <= MC_GSC_ID_END) ?
				(gsc_phy_id - MC_GSC_ID_START) :
				(gsc_phy_id - MC_GSC_LITE_ID_START);
	assert(gsc < MC_GSC_MAX_COUNT);

	const uint32_t reg = (gsc_phy_id <= MC_GSC_ID_END) ?
				GSC_REG_DEF(gsc, CFG0) :
				GSC_LITE_REG_DEF(gsc, CFG0);
	const uint32_t val = mcf_read_32(gsc_cfg[idx].socket_id, reg);

	return (((val & MC_GSC_ENABLE_LOCK_BIT) != 0U) &&
	    ((val & MC_GSC_ENABLE_TZ_LOCK_BIT) == 0U));
}

/**
 * @brief Check if the GSC is locked in the SCF
 *
 * @param [in]	idx	index into gsc_cfg array
 * @param [in]	slice	valid slice id
 *
 * @return true if the BOM, TOM and MASK registers are unlocked, false otherwise
 */
static bool plat_memctrl_scf_is_gsc_locked(uint32_t idx, uint32_t slice)
{
	uint32_t gsc_phy_id = gsc_cfg[idx].gsc_phy_id;
	assert((gsc_phy_id >= MC_GSC_ID_START) &&
	       (gsc_phy_id <= MC_GSC_MAX_COUNT));

	/* SCF carveout IDs are 0-indexed, gsc_phy_id is 1-indexed */
	const uint32_t gsc = gsc_phy_id - MC_GSC_ID_START;
	assert(gsc < MC_GSC_MAX_COUNT);

	uint64_t bom = mmcrab_read_64(gsc_cfg[idx].socket_id,
			SCC_GSC_CARVEOUT_RW_ADDR(BOM, gsc, slice));
	uint64_t tom = mmcrab_read_64(gsc_cfg[idx].socket_id,
			SCC_GSC_CARVEOUT_RW_ADDR(TOM, gsc, slice));
	uint64_t mask = mmcrab_read_64(gsc_cfg[idx].socket_id,
			SCC_GSC_CARVEOUT_RW_ADDR(MASK, gsc, slice));

	return (((bom & MMCRAB64_LOCK_BIT) != 0) ||
		((tom & MMCRAB64_LOCK_BIT) != 0) ||
		((mask & MMCRAB64_LOCK_BIT) != 0));
}

/*
 * @brief return the first valid slice id for the socket and platform.
 *
 * System Level Cache is divided into multiple SLC slices all of which
 * contain information about all the carveouts in the system. The information
 * about which slices are actually present and not floorswept resides in the
 * fuses. Knowing a valid slice id allows SW to do a global broadcast for
 * the MMCRAB registers. This function parses the fuses and returns the first
 * valid slice ID for a given socket.
 */
static int32_t plat_memctrl_get_first_slice(uint32_t socket)
{
	assert(socket < (uint32_t)PLATFORM_SOCKET_COUNT);

	for (uint32_t slice = 0U; slice < SCF_SLICE_ID_MAX; slice++) {
		if (tegra264_is_slc_slice_present(socket, slice)) {
			return (int32_t)slice;
		}
	}

	return -ENOENT;
}

/**
 * @brief Unmap the SLC region needed to access the given gsc carveout
 * @param [in]	idx	index into gsc_cfg array
 * @param [in]	slice	slice id of the gsc
 * @return 0 if memory unmap is sucessful, error otherwise
 */
static int32_t plat_memctrl_unmap_regions(uint32_t idx, uint32_t slice)
{
	assert(slice < SCF_SLICE_ID_MAX);

	uint32_t socket_count = t264_get_socket_count();
	int32_t ret = -EINVAL;

	for (uint32_t i = 0; i < socket_count; i++) {
		uintptr_t addr = TEGRA_REMOTE_CHIP_MEM_OFFSET(i) +
				 TEGRA_CCPLEX_PUBLIC_MMCRAB_BASE +
				 SCC_GSC_CARVEOUT_RW_BASE +
				 SCC_SLICE_STRIDE * slice;

		addr &= ~PAGE_SIZE_MASK;
		ret = mmap_remove_dynamic_region(addr, PAGE_SIZE_4KB);
		if (ret != 0) {
			ERROR("mmap_remove_region for GSC co%d failed err:%d\n",
				idx, ret);
			break;
		}
		addr = TEGRA_REMOTE_CHIP_MEM_OFFSET(i) +
			TEGRA_CCPLEX_PUBLIC_MMCRAB_BASE +
			SCC_GSC_CARVEOUT_WO_BASE;
		addr &= ~PAGE_SIZE_MASK;
		ret = mmap_remove_dynamic_region(addr, PAGE_SIZE_4KB);
		if (ret != 0) {
			ERROR("mmap_remove_region for GSC co%d failed err:%d\n",
				idx, ret);
			break;
		}
	}

	return ret;
}

/**
 * @brief Memory map the SLC regions needed to access the given gsc carveout
 * @param [in]	idx	index into gsc_cfg array
 * @param [in]	slice	slice id of the gsc
 * @return 0 if memory map is sucessful, error otherwise
 */
static int32_t plat_memctrl_mmap_regions(uint32_t idx, uint32_t slice)
{
	uint32_t socket_count = t264_get_socket_count();
	int32_t ret = -EINVAL;

	assert(slice < SCF_SLICE_ID_MAX);
	assert(socket_count <= (uint32_t)PLATFORM_SOCKET_COUNT);

	for (uint32_t i = 0; i < socket_count; i++) {
		uintptr_t addr = TEGRA_REMOTE_CHIP_MEM_OFFSET(i) +
				 TEGRA_CCPLEX_PUBLIC_MMCRAB_BASE +
				 SCC_GSC_CARVEOUT_RW_BASE +
				 SCC_SLICE_STRIDE * slice;

		addr &= ~PAGE_SIZE_MASK;
		ret = mmap_add_dynamic_region(addr, addr, PAGE_SIZE_4KB,
					      MT_DEVICE | MT_RW | MT_SECURE);
		if (ret != 0) {
			ERROR("mmap_add_dynamic_region for GSC co%d failed err:%d\n",
				idx, ret);
			break;
		}

		addr = TEGRA_REMOTE_CHIP_MEM_OFFSET(i) +
			TEGRA_CCPLEX_PUBLIC_MMCRAB_BASE +
			SCC_GSC_CARVEOUT_WO_BASE;
		addr &= ~PAGE_SIZE_MASK;
		ret = mmap_add_dynamic_region(addr, addr, PAGE_SIZE_4KB,
					      MT_DEVICE | MT_RW | MT_SECURE);
		if (ret != 0) {
			ERROR("mmap_add_region for GSC co%d failed err:%d\n",
				idx, ret);
			break;
		}
	}

	return ret;
}

/**
 * @brief Program GSC carveout settings in MCF and SCF
 *
 * Program the MCF and SCF settings for all the carveouts present in the
 * manifest after validating the manifest data. Carveout programming is
 * skipped and error is logged if the carveout is in locked state.
 *
 * @param [in] none
 * @return [in] none
 */
void plat_memctrl_program_gsc(void)
{
	int32_t ret;
	uint32_t slice;

	for (uint32_t i = 0; i < PLAT_MAX_GSC_CFG_CNT; i++) {
		if (gsc_cfg[i].valid) {
			const uint64_t mmu_enabled = read_sctlr_el3() &
							SCTLR_M_BIT;
			ret = plat_memctrl_get_first_slice(gsc_cfg[i].socket_id);
			if (ret < 0) {
				ERROR("GSC co:%d no slc slice found\n",
					gsc_cfg[i].gsc_phy_id);
				continue;
			}
			slice = (uint32_t)ret;

			if (mmu_enabled != 0U) {
				ret = plat_memctrl_mmap_regions(i, slice);
				if (ret != 0) {
					break;
				}
			}

			if (!plat_memctrl_scf_is_gsc_locked(i, slice) &&
			    !plat_memctrl_mcf_is_gsc_locked(i)) {
				plat_memctrl_prog_mcf(&gsc_cfg[i]);
				plat_memctrl_prog_scf(&gsc_cfg[i]);
			} else {
				ERROR("GSC co:%d locked\n", gsc_cfg[i].gsc_phy_id);
			}

			if (mmu_enabled != 0U) {
				ret = plat_memctrl_unmap_regions(i, slice);
				if (ret != 0) {
					break;
				}
			}
		}
	}
	PUBLISH_PROGRESS_CODE(PROGRESS_MEMCTRL_PROGRAM_GSC_DONE);
}

/**
 * @brief wrapper function fdt to ready a uint32 array
 * @param [in] prop	pointer to the fdt prop
 * @param [in] cells	size of fdt property
 * @param [out] arr	pointer to converted uint32 array
 * @return none
 */
static void plat_memctrl_fdt_read_uint32_array(const fdt32_t *prop,
					       uint32_t cells,
					       uint32_t *arr,
					       uint32_t arr_len)
{
	/* cells is in bytes, check if arr is big enough for prop */
	assert((cells / 4U) == arr_len);
	for (uint32_t i = 0U; i < arr_len; i++) {
		arr[i] = fdt32_to_cpu(prop[i]);
	}
}

/**
 * @brief wrapper function fdt to ready a uint64 array
 * @param [in] prop	pointer to the fdt prop
 * @param [in] cells	size of fdt property in bytes
 * @param [out] arr	pointer to converted uint64 array
 * @param [in] arr_len	lenght of uint64 array
 * @return none
 */
static void plat_memctrl_fdt_read_uint64_array(const fdt32_t *prop,
					       uint32_t cells,
					       uint64_t *arr,
					       uint32_t arr_len)
{
	/* cells is in bytes, check if arr is big enough for prop */
	assert((cells / 8U) == arr_len);
	for (uint32_t i = 0U; i < arr_len; i++) {
		uint32_t prop_idx = i * 2U;
		arr[i] = ((uint64_t)fdt32_to_cpu(prop[prop_idx]) << 32U) |
					fdt32_to_cpu(prop[prop_idx + 1U]);
	}
}

/**
 * @brief parse manifest at the gsc@X knob and save the params in gsc_cfg
 * @param [in] fdt	pointer to the fdt blob
 * @param [in] node	gsc@X node offset
 * @param [in] idx	index into gsc_cfg
 * @return none
 */
static void plat_memctrl_gsc_config_parse(const void *fdt, int32_t child,
					  uint32_t idx)
{
	int32_t ret = 0;
	uint32_t valid = 0;

	assert(idx < PLAT_MAX_GSC_CFG_CNT);

	/* first check if the valid property is set */
	ret = fdt_read_uint32(fdt, child, "valid", &valid);
	if (ret != 0 || valid != 1U) {
		gsc_cfg[idx].valid = false;
		return;
	}

	int32_t offset = 0;
	fdt_for_each_property_offset(offset, fdt, child) {
		const char* name = NULL;
		int32_t len = 0;
		const fdt32_t *prop = (const fdt32_t *)fdt_getprop_by_offset(fdt,
						offset, &name, &len);
		assert((prop != NULL) && (len > 0));
		if (strncmp(name, "gsc_id", strlen("gsc_id")) == 0) {
			gsc_cfg[idx].gsc_phy_id = fdt32_to_cpu(prop[0]);
		} else if (strncmp(name, "socket_num",
				strlen("socket_num")) == 0) {
			gsc_cfg[idx].socket_id = fdt32_to_cpu(prop[0]);
		} else if (strncmp(name, "mmcrab_regs",
				strlen("mmcrab_regs")) == 0) {
			plat_memctrl_fdt_read_uint64_array(prop, (uint32_t)len,
				gsc_cfg[idx].mmcrab_regs,
				MMCRAB_REG_CNT);
		} else if (strncmp(name, "mc_base_regs",
				strlen("mc_base_regs")) == 0) {
			plat_memctrl_fdt_read_uint32_array(prop, (uint32_t)len,
				gsc_cfg[idx].mc_base_regs, MC_REG_CNT);
		} else if (strncmp(name, "mc_cfg_regs",
				strlen("mc_cfg_regs")) == 0) {
			plat_memctrl_fdt_read_uint32_array(prop, (uint32_t)len,
				gsc_cfg[idx].mc_cfg_regs, MC_CFG_REG_CNT);
		} else if (strncmp(name, "mc_access_regs",
				strlen("mc_access_regs")) == 0) {
			plat_memctrl_fdt_read_uint32_array(prop, (uint32_t)len,
				gsc_cfg[idx].mc_access_regs, MC_ACCESS_REGS_CNT);
		} else if (strncmp(name, "mc_force_internal_access_regs",
				strlen("mc_force_internal_access_regs"))
				== 0) {
			plat_memctrl_fdt_read_uint32_array(prop, (uint32_t)len,
				gsc_cfg[idx].mc_force_access_regs,
				MC_ACCESS_REGS_CNT);
		} else {
			/* do nothing */
		}
	}

	if ((gsc_cfg[idx].socket_id < t264_get_socket_count()) &&
		(gsc_cfg[idx].gsc_phy_id >= MC_GSC_ID_START) &&
		(gsc_cfg[idx].gsc_phy_id <= MC_GSC_LITE_ID_END)) {
		gsc_cfg[idx].valid = true;
	} else {
		/* valid flag is set but fails sanity checks */
		ERROR("found invalid config:%d\n", idx);
		gsc_cfg[idx].valid = false;
	}
}

/**
 * @brief parse manifest at the mem-ctrl knob and save the params in gsc_cfg
 * @param [in] fdt	pointer to the fdt blob
 * @param [in] node	mem_ctrl node offset
 * @return 0 if success, -EINVAL otherwise
 */
int32_t plat_memctrl_manifest_parse(const void *fdt, int32_t node)
{
	/* find the gsc-config subnode */
	int32_t parent = fdt_subnode_offset(fdt, node, "gsc-config");
	int32_t child;
	int32_t ret = 0;

	/* traverse the gsc-config subnode to find all gsc nodes */
	if (parent >= 0) {
		uint32_t gsc_cnt = 0;

		fdt_for_each_subnode(child, fdt, parent) {
			int len = 0;
			if (gsc_cnt >= PLAT_MAX_GSC_CFG_CNT) {
				ERROR("Max allowed CO count exceeded\n");
				break;
			}

			const char* name = fdt_get_name(fdt, child, &len);
			if (name != NULL && len > 0) {
				if (strncmp(name, "gsc@", 4) == 0) {
					/* parse the gsc */
					plat_memctrl_gsc_config_parse(fdt,
							child, gsc_cnt);
					gsc_cnt++;
				}
			}
		}
	}

	return ret;
}

/**
 * @brief get the mc_base_regs for getting low/high base address.
 * @param [in] gsc_id	the gsd_id for query
 * @param [out] lo	mc_base_regs for lower bits of base address
 * @param [out] hi	mc_base_regs for higher bits of base address
 * @return 0 if found matched gsc_id, -ENOENT if there is no such gsc_id
 */
int32_t plat_memctrl_get_mc_base_regs(const uint32_t gsc_id, uint32_t *lo, uint32_t *hi)
{
	assert((gsc_id >= MC_GSC_ID_START) && (gsc_id <= MC_GSC_MAX_COUNT));

	for (uint32_t i = 0; i < PLAT_MAX_GSC_CFG_CNT; i++) {
		if (gsc_cfg[i].valid && (gsc_cfg[i].gsc_phy_id == gsc_id)) {
			*lo = gsc_cfg[i].mc_base_regs[1];
			*hi = gsc_cfg[i].mc_base_regs[0];
			return 0;
		}
	}

	return -ENOENT;
}
