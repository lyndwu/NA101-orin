/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 * list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 * contributors may be used to endorse or promote products derived from
 * this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * SECURITY: TPM Dispatcher TA Header
 *
 * This TA implements Solution B from the NVIDIA Jetson Discrete TPM
 * Integration design document - a dedicated TPM Dispatcher TA that
 * routes TPM commands to either fTPM or DTPM.
 *
 * Routing Policy:
 * - On first command, try DTPM first
 * - If DTPM succeeds, route all subsequent commands to DTPM
 * - If DTPM fails, fall back to fTPM and route all subsequent commands to fTPM
 * - Once the routing path is selected, it never changes until reboot
 */

#ifndef TPM_DISPATCHER_TA_H
#define TPM_DISPATCHER_TA_H

/*
 * TPM Dispatcher TA UUID: {bc50d971-d4c9-42c4-82cb-343fb7f37896}
 *
 * IMPORTANT: This uses the SAME UUID as the original fTPM TA.
 * This allows the TPM Dispatcher to be a drop-in replacement for fTPM
 * without requiring any changes to the Non-Secure World (UEFI/Linux).
 *
 * The Dispatcher internally routes TPM commands to either:
 * - DTPM (discrete TPM via SPI) - preferred if available
 * - fTPM (firmware TPM) - fallback if DTPM not available
 */
#define TPM_DISPATCHER_TA_UUID \
    { 0xbc50d971, 0xd4c9, 0x42c4, \
        { 0x82, 0xcb, 0x34, 0x3f, 0xb7, 0xf3, 0x78, 0x96 } }

/*
 * Internal fTPM TA UUID: {a5a64171-c3b9-4c4d-92ca-5e8b5a8f1d7e}
 * This is a NEW internal UUID for the fTPM TA backend.
 * The original fTPM TA should be rebuilt with this UUID when using
 * the TPM Dispatcher architecture.
 */
#define FTPM_INTERNAL_TA_UUID \
    { 0xa5a64171, 0xc3b9, 0x4c4d, \
        { 0x92, 0xca, 0x5e, 0x8b, 0x5a, 0x8f, 0x1d, 0x7e } }

/*
 * DTPM PTA UUID: {e2d8b7a4-9c3f-4b1e-8d6a-f5e7c9b2a1d0}
 * This is the UUID of the Discrete TPM PTA.
 *
 * NOTE: This UUID is also defined in jetson_dtpm_pta.h. Both definitions must
 * remain synchronized. The canonical definition is in jetson_dtpm_pta.h
 * (located in optee_os/core/pta/tegra/dtpm/include/).
 * This duplicate is kept here for header independence (CA doesn't need
 * to include PTA-internal headers).
 */
#define DTPM_PTA_UUID \
    { 0xe2d8b7a4, 0x9c3f, 0x4b1e, \
        { 0x8d, 0x6a, 0xf5, 0xe7, 0xc9, 0xb2, 0xa1, 0xd0 } }

/*
 * TPM Dispatcher TA Command IDs
 *
 * IMPORTANT: Commands 0x0000-0x00FF are reserved for fTPM-compatible interface.
 * The Dispatcher must handle these exactly like fTPM TA to be a drop-in replacement.
 * Dispatcher-specific commands start at 0x1000 to avoid conflicts.
 */

/**
 * TPM_DISPATCHER_CMD_SUBMIT - Submit TPM command (fTPM-compatible)
 *
 * This is the primary command for TPM operations. The dispatcher
 * routes the command to the active backend (fTPM or DTPM).
 *
 * Command ID matches TA_FTPM_SUBMIT_COMMAND (0x0000) for compatibility.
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
 */
#define TPM_DISPATCHER_CMD_SUBMIT       0x0000U

/**
 * TPM_DISPATCHER_CMD_EMULATE_PPI - Emulate Physical Presence Interface (fTPM-compatible)
 *
 * Command ID matches TA_FTPM_EMULATE_PPI (0x0001) for compatibility.
 * This command is forwarded to the fTPM backend for PPI emulation.
 *
 * NOTE: PPI emulation is only supported by fTPM. If DTPM is the active
 * backend, this command will return TEE_ERROR_NOT_SUPPORTED as discrete
 * TPMs typically have their own physical presence mechanism.
 *
 * [in]  param[0].memref.buffer = PPI command buffer
 * [in]  param[0].memref.size   = PPI command size
 * [out] param[1].memref.buffer = PPI response buffer
 * [out] param[1].memref.size   = PPI response size
 *
 * Returns:
 *   TEE_SUCCESS             - Command executed successfully
 *   TEE_ERROR_BAD_PARAMETERS - Invalid parameters
 *   TEE_ERROR_NOT_SUPPORTED  - PPI not supported (DTPM backend active)
 */
#define TPM_DISPATCHER_CMD_EMULATE_PPI  0x0001U

/*
 * Dispatcher-specific commands (0x1000+)
 * These commands are specific to the TPM Dispatcher and are not part
 * of the standard fTPM TA interface.
 */

/**
 * TPM_DISPATCHER_CMD_GET_INFO - Get dispatcher and backend info
 *
 * [out] param[0].value.a = Active backend (0=none, 1=fTPM, 2=DTPM)
 * [out] param[0].value.b = Backend locked flag (0=no, 1=yes)
 * [out] param[1].value.a = Vendor ID (if DTPM active)
 * [out] param[1].value.b = Device ID (if DTPM active)
 *
 * Returns:
 *   TEE_SUCCESS           - Info retrieved successfully
 */
#define TPM_DISPATCHER_CMD_GET_INFO     0x1000U

/**
 * TPM_DISPATCHER_CMD_FORCE_BACKEND - Force specific backend (debug only)
 *
 * [in] param[0].value.a = Backend to force (1=fTPM, 2=DTPM)
 *
 * Returns:
 *   TEE_SUCCESS           - Backend forced
 *   TEE_ERROR_NOT_SUPPORTED - Backend not available
 *
 * NOTE: This command is only available in debug builds.
 */
#define TPM_DISPATCHER_CMD_FORCE_BACKEND 0x1001U

/*
 * Backend type definitions
 */
#define TPM_BACKEND_NONE    0U
#define TPM_BACKEND_FTPM    1U
#define TPM_BACKEND_DTPM    2U

/*
 * Buffer size limits
 */
#define TPM_MAX_COMMAND_SIZE    4096U
#define TPM_MAX_RESPONSE_SIZE   4096U

#endif /* TPM_DISPATCHER_TA_H */
