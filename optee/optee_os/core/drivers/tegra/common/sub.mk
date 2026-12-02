# SPDX-License-Identifier: BSD-2-Clause
#
# SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
#

incdirs-y += include
global-incdirs-y += include

# Subdirectories
subdirs-$(CFG_TEGRA_DTPM_PTA) += dtpm

srcs-y += tegra_driver_common.c
srcs-$(CFG_TEGRA_FUSE) += tegra_driver_fuse.c
srcs-$(CFG_TEGRA_SE_RNG1) += tegra_driver_rng1.c
srcs-$(CFG_TEGRA_SE) += tegra_driver_se.c
srcs-y += tegra_driver_srv_intf.c
srcs-y += tegra_driver_clear_keyslots.c
srcs-$(CFG_TEGRA_DTPM_PTA) += tegra_driver_bpmp.c
srcs-$(CFG_TEGRA_DTPM_PTA) += tegra_driver_spi.c

cflags-tegra_driver_spi.c-y += -Wno-unused-parameter
