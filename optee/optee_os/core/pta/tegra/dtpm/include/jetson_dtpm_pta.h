// SPDX-License-Identifier: BSD-2-Clause
/*
 * SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 */

/*
 * SECURITY: Jetson DTPM PTA Header - Discrete TPM Pseudo Trusted Application
 * - Defines UUID and command interface for DTPM PTA
 * - Used by TPM Dispatcher TA and test clients
 * - Semi-public header: exported via global-incdirs for external modules
 */

#ifndef INCLUDED_JETSON_DTPM_PTA_H
#define INCLUDED_JETSON_DTPM_PTA_H

#include "tpm2_protocol.h"

/*
 * DTPM PTA Version
 *
 * Version history:
 * - 1.0.0: Initial release with DTPM support for Jetson Thor (T264)
 *          - SPI-based TPM TIS protocol implementation
 *          - Whitelist-based SPI/CS validation
 *          - Device Tree configuration validation
 *          - Audit logging for security events
 */
#define DTPM_PTA_VERSION_MAJOR      1U
#define DTPM_PTA_VERSION_MINOR      0U
#define DTPM_PTA_VERSION_PATCH      0U

/* Combined version as single 32-bit value: 0xMMmmPPPP */
#define DTPM_PTA_VERSION \
    (((DTPM_PTA_VERSION_MAJOR) << 24) | \
     ((DTPM_PTA_VERSION_MINOR) << 16) | \
     (DTPM_PTA_VERSION_PATCH))

/*
 * DTPM PTA UUID: {e2d8b7a4-9c3f-4b1e-8d6a-f5e7c9b2a1d0}
 *
 * This is a unique UUID for the Discrete TPM PTA.
 * Solution B from design doc - dedicated TPM Dispatcher with separate UUID.
 */
#define DTPM_PTA_UUID \
    { 0xe2d8b7a4, 0x9c3f, 0x4b1e, \
        { 0x8d, 0x6a, 0xf5, 0xe7, 0xc9, 0xb2, 0xa1, 0xd0 } }

/*
 * DTPM PTA Command IDs
 *
 * These commands are used to communicate with the discrete TPM
 * through the PTA interface.
 */

/**
 * DTPM_PTA_CMD_SUBMIT - Submit TPM command and receive response
 *
 * [in]  param[0].memref.buffer = TPM command buffer
 * [in]  param[0].memref.size   = TPM command size
 * [out] param[1].memref.buffer = TPM response buffer
 * [out] param[1].memref.size   = TPM response size
 *
 * Returns:
 *   TEE_SUCCESS           - Command executed successfully
 *   TEE_ERROR_BAD_PARAMETERS - Invalid parameters
 *   TEE_ERROR_COMMUNICATION  - TPM communication failure
 *   TEE_ERROR_TIMEOUT        - TPM response timeout
 */
#define DTPM_PTA_CMD_SUBMIT         0x0001U

/**
 * DTPM_PTA_CMD_INIT - Initialize DTPM hardware
 *
 * [in]  param[0].value.a = SPI instance number (UINT32_MAX = use default 1)
 * [in]  param[0].value.b = Chip select (UINT32_MAX = use default 1)
 * [out] param[1].value.a = Vendor ID
 * [out] param[1].value.b = Device ID
 *
 * Note: Use UINT32_MAX as sentinel value to indicate "use default".
 *       This allows 0 to be passed as an explicit valid value.
 *
 * Returns:
 *   TEE_SUCCESS           - DTPM initialized successfully
 *   TEE_ERROR_ITEM_NOT_FOUND - DTPM not detected
 *   TEE_ERROR_NOT_SUPPORTED  - DTPM vendor not supported
 */
#define DTPM_PTA_CMD_INIT           0x0002U

/**
 * DTPM_PTA_CMD_GET_INFO - Query DTPM information and capabilities
 *
 * [out] param[0].value.a = Vendor ID
 * [out] param[0].value.b = Device ID
 * [out] param[1].value.a = Revision ID
 * [out] param[1].value.b = 1 (reserved, always set on success)
 *
 * Returns:
 *   TEE_SUCCESS           - Info retrieved, output params are valid
 *   TEE_ERROR_BAD_STATE   - DTPM not initialized, output params undefined
 */
#define DTPM_PTA_CMD_GET_INFO       0x0003U

/**
 * DTPM_PTA_CMD_SHUTDOWN - Shutdown DTPM cleanly
 *
 * No parameters
 *
 * Returns:
 *   TEE_SUCCESS           - DTPM shutdown successfully
 */
#define DTPM_PTA_CMD_SHUTDOWN       0x0004U

/**
 * DTPM_PTA_CMD_SELF_TEST - Perform TPM self-test
 *
 * [in]  param[0].value.a = Full self-test flag (0=continue, 1=full)
 * [out] param[1].value.a = Self-test result (TPM2_RC_*)
 *
 * Returns:
 *   TEE_SUCCESS           - Self-test command sent successfully
 *   TEE_ERROR_BAD_STATE   - DTPM not initialized
 */
#define DTPM_PTA_CMD_SELF_TEST      0x0005U

/**
 * DTPM_PTA_CMD_GET_RANDOM - Get random bytes from DTPM RNG
 *
 * [in]  param[0].value.a   = Number of random bytes requested (max 32)
 * [out] param[1].memref.buffer = Random bytes buffer
 * [out] param[1].memref.size   = Actual bytes returned
 *
 * Returns:
 *   TEE_SUCCESS           - Random bytes retrieved successfully
 *   TEE_ERROR_BAD_STATE   - DTPM not initialized
 */
#define DTPM_PTA_CMD_GET_RANDOM     0x0006U

/*
 * DTPM PTA Configuration
 */

/*
 * Default SPI configuration for DTPM (clock/reset are prepared through BPMP).
 * Override via CFG_TEGRA_DTPM_SPI_INSTANCE / CFG_TEGRA_DTPM_CHIP_SELECT
 * in the platform conf.mk or build command line.
 */
#ifdef CFG_TEGRA_DTPM_SPI_INSTANCE
#define DTPM_DEFAULT_SPI_INSTANCE   ((uint32_t)CFG_TEGRA_DTPM_SPI_INSTANCE)
#else
#define DTPM_DEFAULT_SPI_INSTANCE   1U      /* SPI1 on T264 */
#endif

#ifdef CFG_TEGRA_DTPM_CHIP_SELECT
#define DTPM_DEFAULT_CHIP_SELECT    ((uint32_t)CFG_TEGRA_DTPM_CHIP_SELECT)
#else
#define DTPM_DEFAULT_CHIP_SELECT    1U      /* CS1 (SLB9672 on CS1 per schematic) */
#endif

#define DTPM_DEFAULT_LOCALITY       0U      /* Locality 0 for bootloader/UEFI */

/* TPM command/response buffer limits */
#define DTPM_MAX_COMMAND_SIZE       4096U
#define DTPM_MAX_RESPONSE_SIZE      4096U

/* Command queue depth for FIFO handling */
#define DTPM_CMD_QUEUE_DEPTH        4U

#endif /* INCLUDED_JETSON_DTPM_PTA_H */
