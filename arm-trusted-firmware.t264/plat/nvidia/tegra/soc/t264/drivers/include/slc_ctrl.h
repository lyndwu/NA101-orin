/*
 * Copyright (c) 2024-2025, NVIDIA Corporation. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef SLC_CTRL_H
#define SLC_CTRL_H

/* The timeout value for waiting status bit */
#define TIMEOUT_CHECK_SCF_STAT_US				U(0x3FFFFFF)

/* The register bit and shift for slc flush */
#define CTAG_WAY_EN_SHIFT					U(3)
#define FLUSH_NS_SHIFT						U(2)
#define FLUSH_ALL_ADDR_SHIFT					U(1)

#define CTAG_WAY_EN_ALL						U(0xffff)
#define FLUSH_NS						U(0)
#define FLUSH_ALL_ADDR						U(1)
#define CMO_CMD_CLEANINV					U(1)

/* Number of memory channels */
#define TEGRA_MC_MAX_CHANNELS_PER_SOCKET			U(16)

/* SCC Registers for SLC flush cmd/ctrl/status */
#define SCC_CREG_FLUSH1_CMD					U(0)
#define SCC_CREG_FLUSH1_CTRL					U(8)
#define SCC_CREG_FLUSH1_STAT					U(0x10)
#define SCC_CREG_STRIDE						U(0x100000)

#define SCF_SLICE_ID_MAX		TEGRA_MC_MAX_CHANNELS_PER_SOCKET
#define MCF_CHANNEL_ENABLE_MASK		U(0xFFFF)

#define SCC_CREG_SLICE_STRIDE		(MSN0_SLICE1_SCC_CREG_PWR_CTRL - \
					MSN0_SLICE0_SCC_CREG_PWR_CTRL)

/* Interface for SLC flush operation */
void tegra264_flush_slc(void);
bool tegra264_is_slc_slice_present(uint32_t socket, uint32_t slice);

#endif /* SLC_CTRL_H */
