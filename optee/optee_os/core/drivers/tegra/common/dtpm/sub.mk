# SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA Corporation & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: BSD-2-Clause
#
# TPM TIS (Trusted Platform Module Interface Specification) over SPI
#
# This module implements the TCG PC Client Platform TPM Profile (PTP) for SPI,
# providing the protocol layer between the DTPM PTA and the Tegra SPI driver.
#
# This sub.mk is only included when CFG_TEGRA_DTPM_PTA=y
#

# tpm_tis_spi.h is included by the DTPM PTA (core/pta/tegra/dtpm/) which
# lives in a different sub-tree, so it must be a global include.
incdirs-y += include
global-incdirs-y += include

# TPM TIS SPI source
srcs-y += tpm_tis_spi.c

# Compiler flags
cflags-tpm_tis_spi.c-y += -Wno-unused-parameter
