# SPDX-License-Identifier: BSD-2-Clause
#
# SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

#
# DTPM (Discrete TPM) PTA Build Configuration
#
# This PTA provides access to discrete TPM hardware via SPI.
# Enable with CFG_TEGRA_DTPM_PTA=y
#
# Dependencies:
# - TPM TIS SPI layer: optee_os/core/drivers/tegra/common/dtpm/
# - Tegra SPI driver: optee_os/core/drivers/tegra/common/tegra_driver_spi.c
#

# Local include directory for jetson_dtpm_pta.h and tpm2_protocol.h.
# These headers are consumed only within this PTA; external TAs (e.g. the TPM
# Dispatcher TA) carry their own copies in their own include/ directories.
incdirs-y += include

# DTPM PTA source
srcs-y += jetson_dtpm_pta.c

# Compiler flags
cflags-jetson_dtpm_pta.c-y += -Wno-unused-parameter

# Configuration options
# CFG_DTPM_SKIP_DT_VALIDATION: Skip Device Tree validation (for testing only)
# WARNING: Only use during initial hardware bring-up when DT is not yet configured!
# CFG_TEGRA_DTPM_REPLAY_EVENT_LOG: Replay OP-TEE's TPM event log into dTPM.
# WARNING: Keep disabled when firmware already extends the physical TPM, or PCRs
# will not match the Linux-visible event log.
ifeq ($(CFG_DTPM_SKIP_DT_VALIDATION),y)
$(warning WARNING: Device Tree validation SKIPPED - NOT FOR PRODUCTION!)
cppflags-y += -DCFG_DTPM_SKIP_DT_VALIDATION
endif

# Debug configuration
ifeq ($(CFG_TA_DEBUG),y)
cppflags-y += -DCFG_DTPM_DEBUG
cppflags-y += -DTRACE_LEVEL=$(CFG_TEE_TA_LOG_LEVEL)
endif
