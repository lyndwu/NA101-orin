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
 * TPM2 Protocol Definitions
 *
 * This header contains pure TPM2 protocol constants as defined in the
 * TCG TPM 2.0 Library Specification. These definitions are framework-agnostic
 * and can be shared between:
 *   - OP-TEE Trusted Applications (TA)
 *   - OP-TEE Pseudo Trusted Applications (PTA)
 *   - Linux userspace applications (CA)
 *
 * IMPORTANT: This file has a copy in optee_os/core/pta/tegra/dtpm/include/
 * for the PTA build. Both copies must be kept synchronized.
 *
 * References:
 *   - TCG TPM 2.0 Library Specification, Part 2: Structures
 *   - TCG TPM 2.0 Library Specification, Part 3: Commands
 */

#ifndef TPM2_PROTOCOL_H
#define TPM2_PROTOCOL_H

#include <stdint.h>

/* ============================================================================
 * TPM2 Header Structure
 * ============================================================================
 *
 * All TPM2 commands and responses share a common 10-byte header:
 *
 *   Offset  Size  Field
 *   ------  ----  -----
 *   0       2     tag           (TPM_ST_*, big-endian)
 *   2       4     commandSize   (total bytes including header, big-endian)
 *   6       4     commandCode   (TPM_CC_* for commands, TPM_RC_* for responses)
 *
 * All multi-byte fields are big-endian (network byte order).
 */

/* Header field offsets */
#define TPM2_HDR_TAG_OFFSET         0U
#define TPM2_HDR_SIZE_OFFSET        2U
#define TPM2_HDR_CODE_OFFSET        6U      /* commandCode or responseCode */

/* Total header size (minimum valid command/response size) */
#define TPM2_HDR_SIZE               10U

/* ============================================================================
 * Big-Endian Extraction Macros
 * ============================================================================
 *
 * TPM uses big-endian byte order for all multi-byte fields.
 * These macros extract values from a byte buffer.
 */

#define TPM2_BE16(buf) \
    ((uint16_t)(((uint16_t)((const uint8_t *)(buf))[0] << 8) | \
                ((const uint8_t *)(buf))[1]))

#define TPM2_BE32(buf) \
    ((uint32_t)(((uint32_t)((const uint8_t *)(buf))[0] << 24) | \
                ((uint32_t)((const uint8_t *)(buf))[1] << 16) | \
                ((uint32_t)((const uint8_t *)(buf))[2] << 8)  | \
                ((const uint8_t *)(buf))[3]))

/* ============================================================================
 * TPM2 Tags (TPM_ST)
 * ============================================================================ */

#define TPM2_ST_NO_SESSIONS         0x8001U
#define TPM2_ST_SESSIONS            0x8002U

/* ============================================================================
 * TPM2 Command Codes (TPM_CC)
 * ============================================================================ */

#define TPM2_CC_STARTUP             0x00000144U
#define TPM2_CC_SHUTDOWN            0x00000145U
#define TPM2_CC_SELF_TEST           0x00000143U
#define TPM2_CC_GET_RANDOM          0x0000017BU
#define TPM2_CC_GET_CAPABILITY      0x0000017AU
#define TPM2_CC_PCR_READ            0x0000017EU
#define TPM2_CC_PCR_EXTEND          0x00000182U

/* ============================================================================
 * TPM2 Return Codes (TPM_RC)
 * ============================================================================ */

#define TPM2_RC_SUCCESS             0x00000000U
#define TPM2_RC_INITIALIZE          0x00000100U  /* TPM not initialized */
#define TPM2_RC_FAILURE             0x00000101U  /* Commands not accepted */
#define TPM2_RC_TESTING             0x0000090AU  /* Self-test in progress */

/* ============================================================================
 * TPM2 Startup Types (TPM_SU)
 * ============================================================================ */

#define TPM2_SU_CLEAR               0x0000U
#define TPM2_SU_STATE               0x0001U

/* ============================================================================
 * TPM2 Capabilities (TPM_CAP)
 * ============================================================================ */

#define TPM2_CAP_TPM_PROPERTIES     0x00000006U

/* ============================================================================
 * TPM2 Properties (TPM_PT)
 * ============================================================================ */

#define TPM2_PT_MANUFACTURER        0x00000105U

/* ============================================================================
 * TPM2 Algorithm IDs (TPM_ALG_ID)
 * ============================================================================ */

#define TPM2_ALG_SHA256             0x000BU

/* ============================================================================
 * TPM Vendor IDs (PCI-SIG assigned)
 * ============================================================================
 *
 * These are the PCI vendor IDs used by TPM manufacturers.
 * The vendor ID is read from the TPM's TIS interface (TPM_DID_VID register).
 */

#define TPM_VID_INFINEON            0x15D1U     /* Infineon Technologies AG */
#define TPM_VID_STM                 0x104AU     /* STMicroelectronics */
#define TPM_VID_ATMEL               0x1114U     /* Atmel Corporation */
#define TPM_VID_NUVOTON             0x1050U     /* Nuvoton Technology */

/* ============================================================================
 * TPM2 Command Structure Sizes
 * ============================================================================
 *
 * Each TPM2 command has a fixed size = header(10) + command-specific params.
 */

/* TPM2_Startup: header(10) + startupType(2) */
#define TPM2_CMD_STARTUP_SIZE       (TPM2_HDR_SIZE + 2U)

/* TPM2_SelfTest: header(10) + fullTest(1) */
#define TPM2_CMD_SELFTEST_SIZE      (TPM2_HDR_SIZE + 1U)

/* TPM2_GetRandom: header(10) + bytesRequested(2) */
#define TPM2_CMD_GETRANDOM_SIZE     (TPM2_HDR_SIZE + 2U)

/* TPM2_GetCapability: header(10) + capability(4) + property(4) + propertyCount(4) */
#define TPM2_CMD_GETCAP_SIZE        (TPM2_HDR_SIZE + 12U)

/* TPM2_PCR_Read: header(10) + TPML_PCR_SELECTION(count(4) + hash(2) + sizeofSelect(1) + pcrSelect(3)) */
#define TPM2_CMD_PCR_READ_SIZE      (TPM2_HDR_SIZE + 10U)

/* ============================================================================
 * TPM2 Response Structure Offsets
 * ============================================================================ */

/* TPM2_GetRandom response: header + randomBytesSize(2) + randomBytes */
#define TPM2_RSP_GETRANDOM_SIZE_OFFSET  10U     /* Offset to randomBytesSize */
#define TPM2_RSP_GETRANDOM_DATA_OFFSET  12U     /* Offset to randomBytes */
#define TPM2_RSP_GETRANDOM_MIN_SIZE     12U     /* Minimum valid response */

/* TPM2_GetCapability response (TPM_PROPERTIES) */
#define TPM2_RSP_GETCAP_VALUE_OFFSET    23U     /* First property value offset */
#define TPM2_RSP_GETCAP_MIN_SIZE        27U     /* Minimum valid response */

/* ============================================================================
 * Buffer Size Limits
 * ============================================================================ */

#define TPM2_MAX_COMMAND_SIZE       4096U
#define TPM2_MAX_RESPONSE_SIZE      4096U

/* SHA256 digest size */
#define TPM2_SHA256_DIGEST_SIZE     32U

/* ============================================================================
 * PCR Constants
 * ============================================================================ */

#define TPM2_PCR_SELECT_SIZE        3U          /* Bytes in PCR select bitmap */
#define TPM2_MAX_PCRS               24U         /* Maximum PCR index */

#endif /* TPM2_PROTOCOL_H */
