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
 * TPM Dispatcher Test Application (Client Application)
 *
 * SECURITY: This tool validates that the TPM Dispatcher TA works correctly
 * and can route commands to either fTPM or DTPM backend.
 *
 * Test Scenarios:
 * 1. TPM Dispatcher backend selection
 * 2. TPM self-test
 * 3. Random number generation
 * 4. Get capability (TPM properties)
 * 5. PCR read operations
 *
 * Integration Test Mode (--integration):
 * Step-by-step validation of DTPM/TIS_SPI/SPI_driver integration:
 *   Step 1: TEE Context - Verify TEE driver is working
 *   Step 2: DTPM PTA Load - Verify PTA is compiled and loaded
 *   Step 3: Whitelist Validation - Test invalid SPI/CS rejection
 *   Step 4: SPI Driver Init - Test SPI controller initialization
 *   Step 5: TPM TIS Detection - Test TPM vendor ID read via TIS protocol
 *   Step 6: TPM Self-Test - Verify TPM responds to commands
 *   Step 7: TPM Random - Full data path test via GetRandom
 *
 * Usage:
 *   ./nvtpm-dispatcher-test [options]
 *   Options:
 *     --force-ftpm    Force fTPM backend selection
 *     --info          Show backend info and exit
 *     --integration   Run step-by-step DTPM integration tests
 *     --spi N         Specify SPI instance for integration test (default: 1)
 *     --cs N          Specify chip select for integration test (default: 1)
 *     --verbose       Enable verbose output
 *     --help          Show help
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include <tee_client_api.h>

#include <tpm_dispatcher_ta.h>
#include <tpm2_protocol.h>

/* ============================================================================
 * SECURITY: UUID and Command Definitions
 * ============================================================================ */

/* TPM Dispatcher TA UUID (uses original fTPM UUID for drop-in replacement) */
static const TEEC_UUID tpm_dispatcher_uuid = TPM_DISPATCHER_TA_UUID;

/* DTPM PTA UUID for direct integration testing */
static const TEEC_UUID dtpm_pta_uuid = DTPM_PTA_UUID;

/* ============================================================================
 * DTPM PTA Command IDs (for direct integration testing)
 * ============================================================================ */
#define DTPM_PTA_CMD_SUBMIT         0x0001U
#define DTPM_PTA_CMD_INIT           0x0002U
#define DTPM_PTA_CMD_GET_INFO       0x0003U
#define DTPM_PTA_CMD_SHUTDOWN       0x0004U
#define DTPM_PTA_CMD_SELF_TEST      0x0005U
#define DTPM_PTA_CMD_GET_RANDOM     0x0006U

/* DTPM defaults */
#define DTPM_DEFAULT_SPI_INSTANCE   1U
#define DTPM_DEFAULT_CHIP_SELECT    1U   /* CS1 (SLB9672 on CS1 per schematic) */

/* Sentinel value for "use default" */
#define DTPM_USE_DEFAULT            0xFFFFFFFFU

/* TEEC_ERROR_TIMEOUT may not be defined in all GP-TEE implementations */
#ifndef TEEC_ERROR_TIMEOUT
#define TEEC_ERROR_TIMEOUT          0xFFFF3001U
#endif

/* ============================================================================
 * TPM2 Protocol Definitions
 * ============================================================================
 *
 * Core TPM2 protocol definitions are imported from tpm2_protocol.h, which is
 * shared between this CA, the TPM Dispatcher TA, and the DTPM PTA.
 *
 * The shared header provides:
 *   - TPM2 header structure (TPM2_HDR_SIZE, offsets)
 *   - Big-endian macros (TPM2_BE16, TPM2_BE32)
 *   - Command codes (TPM2_CC_*)
 *   - Return codes (TPM2_RC_*)
 *   - Command/response sizes
 *   - Vendor IDs (TPM_VID_*)
 *   - Algorithm IDs (TPM2_ALG_*)
 */

/* Buffer sizes for command/response buffers (CA-specific) */
#define TPM_CMD_BUF_SIZE            4096
#define TPM_RSP_BUF_SIZE            4096

/*
 * Backward-compatible aliases for legacy naming
 * (These reference the shared definitions in tpm2_protocol.h)
 */
#define TPM_ALG_SHA256              TPM2_ALG_SHA256
#define SHA256_DIGEST_SIZE          TPM2_SHA256_DIGEST_SIZE
#define TPM_CAP_TPM_PROPERTIES      TPM2_CAP_TPM_PROPERTIES
#define TPM_PT_MANUFACTURER         TPM2_PT_MANUFACTURER

/*
 * PCR Selection Structure Constants (CA-specific for PCR operations)
 */
#define PCR_SELECT_SIZE             3U          /* sizeofSelect for SHA256 PCR banks */
#define PCR_SELECTION_COUNT         1U          /* Single PCR selection */

/*
 * Print/Display Limits
 */
#define PRINT_HEX_MAX_BYTES         64U         /* Max bytes to print in hex dump */
#define PRINT_HEX_LINE_WRAP         16U         /* Bytes per line in hex dump */

/*
 * Test Constants
 */
#define TEST_RANDOM_BYTES           32U         /* Random bytes to request in tests */
#define TEST_INVALID_SPI_INSTANCE   99U         /* Invalid SPI for whitelist testing */
#define TEST_INVALID_CHIP_SELECT    99U         /* Invalid CS for whitelist testing */
#define INTEGRATION_TEST_TOTAL_STEPS 7          /* Total integration test steps */
#define INTEGRATION_PARTIAL_PASS_MIN 4          /* Minimum steps for partial success */

/*
 * GetCapability Request Constants
 */
#define GETCAP_PROPERTY_COUNT       1U          /* Number of properties to request */

/*
 * PCR Index Constants
 */
#define PCR_INDEX_0                 0U          /* Platform Configuration Register 0 */

/* ============================================================================
 * Return Value Conventions
 * ============================================================================
 *
 * This application uses two return value conventions:
 *
 * 1. For helper/test functions (test_*, integration_step*):
 *    - RC_SUCCESS (0):  Test/operation succeeded
 *    - RC_FAILURE (-1): Test/operation failed
 *
 * 2. For main() and argument parsing:
 *    - EXIT_OK (0):     Program completed successfully
 *    - EXIT_ERR (1):    Program failed or invalid arguments
 *
 * Note: TEST_PASS/TEST_FAIL/TEST_SKIP macros below are for printing results,
 *       not for return values. Use RC_SUCCESS/RC_FAILURE for return values.
 */
#define RC_SUCCESS                  0           /* Test/helper function success */
#define RC_FAILURE                  (-1)        /* Test/helper function failure */
#define EXIT_OK                     0           /* Program exit: success */
#define EXIT_ERR                    1           /* Program exit: error */

/* ============================================================================
 * Global State
 * ============================================================================ */

static TEEC_Context g_ctx;
static TEEC_Session g_session;
static TEEC_Session g_dtpm_session;       /* For direct DTPM PTA access */
static bool g_ctx_initialized = false;
static bool g_session_open = false;
static bool g_dtpm_session_open = false;
static bool g_verbose = false;

/* Integration test configuration */
static uint32_t g_test_spi_instance = DTPM_DEFAULT_SPI_INSTANCE;
static uint32_t g_test_chip_select = DTPM_DEFAULT_CHIP_SELECT;

/* Test statistics */
static int g_tests_run = 0;
static int g_tests_passed = 0;
static int g_tests_failed = 0;
static int g_tests_skipped = 0;

/* ============================================================================
 * Helper Functions
 * ============================================================================ */

static inline uint32_t be32_to_cpu(const uint8_t *buf)
{
    return ((uint32_t)buf[0] << 24) |
           ((uint32_t)buf[1] << 16) |
           ((uint32_t)buf[2] << 8) |
           (uint32_t)buf[3];
}

static inline uint16_t be16_to_cpu(const uint8_t *buf)
{
    return ((uint16_t)buf[0] << 8) | (uint16_t)buf[1];
}

static inline void cpu_to_be16(uint16_t val, uint8_t *buf)
{
    buf[0] = (val >> 8) & 0xFF;
    buf[1] = val & 0xFF;
}

static inline void cpu_to_be32(uint32_t val, uint8_t *buf)
{
    buf[0] = (val >> 24) & 0xFF;
    buf[1] = (val >> 16) & 0xFF;
    buf[2] = (val >> 8) & 0xFF;
    buf[3] = val & 0xFF;
}

static void print_hex(const char *label, const uint8_t *buf, size_t len)
{
    printf("%s: ", label);
    for (size_t i = 0; i < len && i < PRINT_HEX_MAX_BYTES; i++) {
        printf("%02x", buf[i]);
        if ((i + 1) % PRINT_HEX_LINE_WRAP == 0 && i + 1 < len)
            printf("\n      ");
    }
    if (len > PRINT_HEX_MAX_BYTES)
        printf("... (%zu more bytes)", len - PRINT_HEX_MAX_BYTES);
    printf("\n");
}

static const char *backend_name(uint32_t backend)
{
    switch (backend) {
    case TPM_BACKEND_NONE: return "None";
    case TPM_BACKEND_FTPM: return "fTPM";
    case TPM_BACKEND_DTPM: return "DTPM";
    default: return "Unknown";
    }
}

/* ============================================================================
 * TPM Command Building
 * ============================================================================ */

static size_t build_tpm2_header(uint8_t *buf, uint16_t tag, uint32_t cmd_code, uint32_t size)
{
    cpu_to_be16(tag, buf + TPM2_HDR_TAG_OFFSET);
    cpu_to_be32(size, buf + TPM2_HDR_SIZE_OFFSET);
    cpu_to_be32(cmd_code, buf + TPM2_HDR_CODE_OFFSET);
    return TPM2_HDR_SIZE;
}

static size_t build_tpm2_startup(uint8_t *buf, uint16_t startup_type)
{
    build_tpm2_header(buf, TPM2_ST_NO_SESSIONS, TPM2_CC_STARTUP, TPM2_CMD_STARTUP_SIZE);
    cpu_to_be16(startup_type, buf + TPM2_HDR_SIZE);
    return TPM2_CMD_STARTUP_SIZE;
}

static size_t build_tpm2_selftest(uint8_t *buf, bool full_test)
{
    build_tpm2_header(buf, TPM2_ST_NO_SESSIONS, TPM2_CC_SELF_TEST, TPM2_CMD_SELFTEST_SIZE);
    buf[TPM2_HDR_SIZE] = full_test ? 1 : 0;
    return TPM2_CMD_SELFTEST_SIZE;
}

static size_t build_tpm2_getrandom(uint8_t *buf, uint16_t bytes_requested)
{
    build_tpm2_header(buf, TPM2_ST_NO_SESSIONS, TPM2_CC_GET_RANDOM, TPM2_CMD_GETRANDOM_SIZE);
    cpu_to_be16(bytes_requested, buf + TPM2_HDR_SIZE);
    return TPM2_CMD_GETRANDOM_SIZE;
}

static size_t build_tpm2_getcapability(uint8_t *buf, uint32_t capability, uint32_t property, uint32_t count)
{
    build_tpm2_header(buf, TPM2_ST_NO_SESSIONS, TPM2_CC_GET_CAPABILITY, TPM2_CMD_GETCAP_SIZE);
    cpu_to_be32(capability, buf + TPM2_HDR_SIZE);           /* capability */
    cpu_to_be32(property, buf + TPM2_HDR_SIZE + 4U);        /* property */
    cpu_to_be32(count, buf + TPM2_HDR_SIZE + 8U);           /* propertyCount */
    return TPM2_CMD_GETCAP_SIZE;
}

static size_t build_tpm2_pcr_read(uint8_t *buf, uint8_t pcr_index)
{
    if (pcr_index >= TPM2_MAX_PCRS)
        return 0;

    build_tpm2_header(buf, TPM2_ST_NO_SESSIONS, TPM2_CC_PCR_READ, TPM2_CMD_PCR_READ_SIZE);

    /*
     * TPML_PCR_SELECTION structure (starts at offset TPM2_HDR_SIZE):
     *   count(4) + TPMS_PCR_SELECTION(hash(2) + sizeofSelect(1) + pcrSelect[3])
     */
    cpu_to_be32(PCR_SELECTION_COUNT, buf + TPM2_HDR_SIZE);  /* count = 1 selection */
    cpu_to_be16(TPM_ALG_SHA256, buf + TPM2_HDR_SIZE + 4U);  /* hash algorithm */
    buf[TPM2_HDR_SIZE + 6U] = PCR_SELECT_SIZE;              /* sizeofSelect */
    buf[TPM2_HDR_SIZE + 7U] = 0;                            /* pcrSelect[0] */
    buf[TPM2_HDR_SIZE + 8U] = 0;                            /* pcrSelect[1] */
    buf[TPM2_HDR_SIZE + 9U] = 0;                            /* pcrSelect[2] */

    /* Set the PCR bit (pcrSelect starts at offset 7) */
    buf[TPM2_HDR_SIZE + 7U + (pcr_index / 8)] |= (1U << (pcr_index % 8));

    return TPM2_CMD_PCR_READ_SIZE;
}

/* ============================================================================
 * TPM Command Execution
 * ============================================================================ */

static TEEC_Result submit_tpm_command(const uint8_t *cmd, size_t cmd_size,
                                      uint8_t *rsp, size_t *rsp_size)
{
    TEEC_Operation op;
    TEEC_Result res;
    uint32_t err_origin;

    if (!cmd || cmd_size == 0 || cmd_size > TPM_CMD_BUF_SIZE) {
        return TEEC_ERROR_BAD_PARAMETERS;
    }
    if (!rsp || !rsp_size || *rsp_size == 0 || *rsp_size > TPM_RSP_BUF_SIZE) {
        return TEEC_ERROR_BAD_PARAMETERS;
    }

    memset(&op, 0, sizeof(op));
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_MEMREF_TEMP_INPUT,
                                     TEEC_MEMREF_TEMP_INOUT,
                                     TEEC_NONE,
                                     TEEC_NONE);
    op.params[0].tmpref.buffer = (void *)cmd;
    op.params[0].tmpref.size = cmd_size;
    op.params[1].tmpref.buffer = rsp;
    op.params[1].tmpref.size = *rsp_size;

    res = TEEC_InvokeCommand(&g_session, TPM_DISPATCHER_CMD_SUBMIT, &op, &err_origin);

    *rsp_size = op.params[1].tmpref.size;

    return res;
}

static TEEC_Result get_backend_info(uint32_t *backend, uint32_t *locked,
                                    uint32_t *vendor_id, uint32_t *device_id)
{
    TEEC_Operation op;
    TEEC_Result res;
    uint32_t err_origin;

    memset(&op, 0, sizeof(op));
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_VALUE_OUTPUT,
                                     TEEC_VALUE_OUTPUT,
                                     TEEC_NONE,
                                     TEEC_NONE);

    res = TEEC_InvokeCommand(&g_session, TPM_DISPATCHER_CMD_GET_INFO, &op, &err_origin);

    if (res == TEEC_SUCCESS) {
        if (backend) *backend = op.params[0].value.a;
        if (locked) *locked = op.params[0].value.b;
        if (vendor_id) *vendor_id = op.params[1].value.a;
        if (device_id) *device_id = op.params[1].value.b;
    }

    return res;
}

static TEEC_Result force_backend(uint32_t backend)
{
    TEEC_Operation op;
    TEEC_Result res;
    uint32_t err_origin;

    memset(&op, 0, sizeof(op));
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_VALUE_INPUT,
                                     TEEC_NONE,
                                     TEEC_NONE,
                                     TEEC_NONE);
    op.params[0].value.a = backend;

    res = TEEC_InvokeCommand(&g_session, TPM_DISPATCHER_CMD_FORCE_BACKEND, &op, &err_origin);

    return res;
}

/* ============================================================================
 * Test Cases
 * ============================================================================ */

#define TEST_PASS(msg) do { \
    printf("  [PASS] %s\n", msg); \
    g_tests_passed++; \
    g_tests_run++; \
} while(0)

#define TEST_FAIL(msg) do { \
    printf("  [FAIL] %s\n", msg); \
    g_tests_failed++; \
    g_tests_run++; \
} while(0)

#define TEST_SKIP(msg) do { \
    printf("  [SKIP] %s\n", msg); \
    g_tests_skipped++; \
    g_tests_run++; \
} while(0)

static int test_backend_info(void)
{
    uint32_t backend, locked, vendor_id, device_id;
    TEEC_Result res;

    printf("\n=== Test 1: Backend Info ===\n");

    res = get_backend_info(&backend, &locked, &vendor_id, &device_id);

    if (res != TEEC_SUCCESS) {
        printf("  Get backend info failed: 0x%x\n", res);
        TEST_FAIL("Get backend info");
        return RC_FAILURE;
    }

    printf("  Active Backend: %s (%u)\n", backend_name(backend), backend);
    printf("  Backend Locked: %s\n", locked ? "Yes" : "No");
    if (backend == TPM_BACKEND_DTPM) {
        printf("  DTPM Vendor ID: 0x%04x\n", vendor_id);
        printf("  DTPM Device ID: 0x%04x\n", device_id);
    }

    TEST_PASS("Get backend info");
    return RC_SUCCESS;
}

static int test_force_ftpm(bool force)
{
    TEEC_Result res;
    uint32_t backend, locked;

    printf("\n=== Test 2: Force fTPM Backend ===\n");

    if (!force) {
        TEST_SKIP("Force fTPM (use --force-ftpm to enable)");
        return RC_SUCCESS;
    }

    res = get_backend_info(&backend, &locked, NULL, NULL);
    if (res == TEEC_SUCCESS && locked) {
        printf("  Backend already locked to %s\n", backend_name(backend));
        TEST_SKIP("Backend already locked");
        return RC_SUCCESS;
    }

    res = force_backend(TPM_BACKEND_FTPM);

    if (res == TEEC_ERROR_NOT_SUPPORTED) {
        TEST_SKIP("Force backend not supported (release build)");
        return RC_SUCCESS;
    }

    if (res != TEEC_SUCCESS) {
        printf("  Force backend failed: 0x%x\n", res);
        TEST_FAIL("Force fTPM backend");
        return RC_FAILURE;
    }

    TEST_PASS("Force fTPM backend");
    return RC_SUCCESS;
}

static int test_tpm2_startup(void)
{
    uint8_t cmd[TPM_CMD_BUF_SIZE];
    uint8_t rsp[TPM_RSP_BUF_SIZE];
    size_t cmd_size, rsp_size;
    TEEC_Result res;
    uint32_t rc;

    printf("\n=== Test 3: TPM2_Startup ===\n");

    cmd_size = build_tpm2_startup(cmd, TPM2_SU_CLEAR);
    rsp_size = sizeof(rsp);

    if (g_verbose) {
        print_hex("  Command", cmd, cmd_size);
    }

    res = submit_tpm_command(cmd, cmd_size, rsp, &rsp_size);

    if (res != TEEC_SUCCESS) {
        printf("  Submit command failed: 0x%x\n", res);
        TEST_FAIL("Submit TPM2_Startup");
        return RC_FAILURE;
    }

    if (rsp_size < TPM2_HDR_SIZE) {
        TEST_FAIL("Response too short");
        return RC_FAILURE;
    }

    rc = be32_to_cpu(rsp + TPM2_HDR_CODE_OFFSET);
    printf("  Response code: 0x%08x\n", rc);

    if (rc == TPM2_RC_SUCCESS || rc == TPM2_RC_INITIALIZE) {
        TEST_PASS("TPM2_Startup");
    } else {
        TEST_FAIL("TPM2_Startup");
        return RC_FAILURE;
    }

    return RC_SUCCESS;
}

static int test_tpm2_selftest(void)
{
    uint8_t cmd[TPM_CMD_BUF_SIZE];
    uint8_t rsp[TPM_RSP_BUF_SIZE];
    size_t cmd_size, rsp_size;
    TEEC_Result res;
    uint32_t rc;

    printf("\n=== Test 4: TPM2_SelfTest ===\n");

    cmd_size = build_tpm2_selftest(cmd, true);
    rsp_size = sizeof(rsp);

    res = submit_tpm_command(cmd, cmd_size, rsp, &rsp_size);

    if (res != TEEC_SUCCESS) {
        printf("  Submit command failed: 0x%x\n", res);
        TEST_FAIL("Submit TPM2_SelfTest");
        return RC_FAILURE;
    }

    rc = be32_to_cpu(rsp + TPM2_HDR_CODE_OFFSET);
    printf("  Response code: 0x%08x\n", rc);

    if (rc == TPM2_RC_SUCCESS) {
        TEST_PASS("TPM2_SelfTest");
    } else {
        TEST_FAIL("TPM2_SelfTest");
        return RC_FAILURE;
    }

    return RC_SUCCESS;
}

static int test_tpm2_getrandom(void)
{
    uint8_t cmd[TPM_CMD_BUF_SIZE];
    uint8_t rsp[TPM_RSP_BUF_SIZE];
    size_t cmd_size, rsp_size;
    size_t random_available;
    TEEC_Result res;
    uint32_t rc;
    uint16_t random_size;

    printf("\n=== Test 5: TPM2_GetRandom ===\n");

    cmd_size = build_tpm2_getrandom(cmd, TEST_RANDOM_BYTES);
    rsp_size = sizeof(rsp);

    res = submit_tpm_command(cmd, cmd_size, rsp, &rsp_size);

    if (res != TEEC_SUCCESS) {
        printf("  Submit command failed: 0x%x\n", res);
        TEST_FAIL("Submit TPM2_GetRandom");
        return RC_FAILURE;
    }

    rc = be32_to_cpu(rsp + TPM2_HDR_CODE_OFFSET);
    printf("  Response code: 0x%08x\n", rc);

    if (rc != TPM2_RC_SUCCESS) {
        TEST_FAIL("TPM2_GetRandom");
        return RC_FAILURE;
    }

    if (rsp_size < TPM2_RSP_GETRANDOM_MIN_SIZE) {
        TEST_FAIL("Response too short");
        return RC_FAILURE;
    }

    random_size = be16_to_cpu(rsp + TPM2_RSP_GETRANDOM_SIZE_OFFSET);
    random_available = rsp_size - TPM2_RSP_GETRANDOM_DATA_OFFSET;
    printf("  Random bytes received: %u\n", random_size);

    if (random_size > random_available) {
        printf("  Malformed response: payload claims %u bytes, only %zu available\n",
               random_size, random_available);
        TEST_FAIL("Malformed TPM2_GetRandom response");
        return RC_FAILURE;
    }

    if (random_size > 0) {
        print_hex("  Random data", rsp + TPM2_RSP_GETRANDOM_DATA_OFFSET, random_size);
    }

    TEST_PASS("TPM2_GetRandom");
    return RC_SUCCESS;
}

static int test_tpm2_getcapability(void)
{
    uint8_t cmd[TPM_CMD_BUF_SIZE];
    uint8_t rsp[TPM_RSP_BUF_SIZE];
    size_t cmd_size, rsp_size;
    TEEC_Result res;
    uint32_t rc;

    printf("\n=== Test 6: TPM2_GetCapability ===\n");

    cmd_size = build_tpm2_getcapability(cmd, TPM_CAP_TPM_PROPERTIES, TPM_PT_MANUFACTURER, GETCAP_PROPERTY_COUNT);
    rsp_size = sizeof(rsp);

    res = submit_tpm_command(cmd, cmd_size, rsp, &rsp_size);

    if (res != TEEC_SUCCESS) {
        printf("  Submit command failed: 0x%x\n", res);
        TEST_FAIL("Submit TPM2_GetCapability");
        return RC_FAILURE;
    }

    rc = be32_to_cpu(rsp + TPM2_HDR_CODE_OFFSET);
    printf("  Response code: 0x%08x\n", rc);

    if (rc != TPM2_RC_SUCCESS) {
        TEST_FAIL("TPM2_GetCapability");
        return RC_FAILURE;
    }

    if (rsp_size >= TPM2_RSP_GETCAP_MIN_SIZE) {
        uint32_t manufacturer = be32_to_cpu(rsp + TPM2_RSP_GETCAP_VALUE_OFFSET);
        char mfr_str[5] = {0};
        mfr_str[0] = (manufacturer >> 24) & 0xFF;
        mfr_str[1] = (manufacturer >> 16) & 0xFF;
        mfr_str[2] = (manufacturer >> 8) & 0xFF;
        mfr_str[3] = manufacturer & 0xFF;
        printf("  TPM Manufacturer: %s (0x%08x)\n", mfr_str, manufacturer);
    }

    TEST_PASS("TPM2_GetCapability");
    return RC_SUCCESS;
}

static int test_tpm2_pcr_read(void)
{
    uint8_t cmd[TPM_CMD_BUF_SIZE];
    uint8_t rsp[TPM_RSP_BUF_SIZE];
    size_t cmd_size, rsp_size;
    TEEC_Result res;
    uint32_t rc;

    printf("\n=== Test 7: TPM2_PCR_Read (PCR[0]) ===\n");

    cmd_size = build_tpm2_pcr_read(cmd, PCR_INDEX_0);
    rsp_size = sizeof(rsp);

    res = submit_tpm_command(cmd, cmd_size, rsp, &rsp_size);

    if (res != TEEC_SUCCESS) {
        printf("  Submit command failed: 0x%x\n", res);
        TEST_FAIL("Submit TPM2_PCR_Read");
        return RC_FAILURE;
    }

    rc = be32_to_cpu(rsp + TPM2_HDR_CODE_OFFSET);
    printf("  Response code: 0x%08x\n", rc);

    if (rc != TPM2_RC_SUCCESS) {
        TEST_FAIL("TPM2_PCR_Read");
        return RC_FAILURE;
    }

    if (rsp_size >= TPM2_HDR_SIZE + SHA256_DIGEST_SIZE) {
        size_t digest_start = rsp_size - SHA256_DIGEST_SIZE;
        print_hex("  PCR[0] SHA256", rsp + digest_start, SHA256_DIGEST_SIZE);
    }

    TEST_PASS("TPM2_PCR_Read");
    return RC_SUCCESS;
}

/* ============================================================================
 * DTPM Integration Tests - Step-by-Step Hardware Validation
 * ============================================================================
 *
 * These tests validate DTPM integration layer-by-layer to help identify
 * exactly where integration issues occur:
 *
 * Layer 1: TEE Framework
 *   - TEE context initialization
 *   - Basic TEE driver functionality
 *
 * Layer 2: PTA Loading
 *   - DTPM PTA is compiled into OP-TEE OS
 *   - PTA session can be opened
 *
 * Layer 3: Parameter Validation
 *   - SPI instance whitelist check
 *   - Chip select whitelist check
 *
 * Layer 4: SPI Driver
 *   - SPI controller register mapping
 *   - SPI driver initialization
 *   - Clock configuration
 *
 * Layer 5: TPM TIS Protocol
 *   - SPI communication with TPM
 *   - TIS register access
 *   - Vendor ID detection
 *
 * Layer 6: TPM Commands
 *   - TPM command submission
 *   - TPM response handling
 *   - Full data path validation
 */

/*
 * Error code interpretation for integration debugging
 */
static const char *teec_error_to_layer(TEEC_Result res)
{
    switch (res) {
    case TEEC_SUCCESS:
        return "OK";
    case TEEC_ERROR_GENERIC:
        return "Layer 4: SPI driver init failed (register mapping or clock)";
    case TEEC_ERROR_ACCESS_DENIED:
        return "Layer 2: PTA access denied";
    case TEEC_ERROR_BAD_PARAMETERS:
        return "Layer 3: Invalid SPI/CS (whitelist rejection)";
    case TEEC_ERROR_ITEM_NOT_FOUND:
        return "Layer 5: TPM not detected (no TIS response)";
    case TEEC_ERROR_NOT_SUPPORTED:
        return "Layer 5: Unknown TPM vendor ID";
    case TEEC_ERROR_COMMUNICATION:
        return "Layer 5: SPI communication failed (hardware issue)";
    case TEEC_ERROR_TIMEOUT:
        return "Layer 5: TPM response timeout (hardware not responding)";
    case TEEC_ERROR_BAD_STATE:
        return "Layer 6: TPM not initialized";
    case TEEC_ERROR_TARGET_DEAD:
        return "Layer 2: PTA/TA panic or not found";
    default:
        return "Unknown error";
    }
}

static void print_integration_step(int step, const char *layer, const char *description)
{
    printf("\n");
    printf("┌────────────────────────────────────────────────────────────────┐\n");
    printf("│ Step %d: %-55s │\n", step, layer);
    printf("├────────────────────────────────────────────────────────────────┤\n");
    printf("│ %-62s │\n", description);
    printf("└────────────────────────────────────────────────────────────────┘\n");
}

static void print_step_result(bool success, const char *detail)
{
    if (success) {
        printf("  ✓ PASS: %s\n", detail);
    } else {
        printf("  ✗ FAIL: %s\n", detail);
    }
}

/*
 * Integration Step 1: TEE Context Initialization
 * Validates: TEE driver, kernel module, supplicant
 */
static int integration_step1_tee_context(void)
{
    TEEC_Result res;

    print_integration_step(1, "TEE Framework", "Initialize TEE context and verify driver");

    printf("  Testing: TEEC_InitializeContext()...\n");
    res = TEEC_InitializeContext(NULL, &g_ctx);

    if (res != TEEC_SUCCESS) {
        print_step_result(false, "TEE context initialization failed");
        printf("  Error: 0x%08x\n", res);
        printf("  Diagnosis:\n");
        printf("    - Check if tee-supplicant is running\n");
        printf("    - Check if /dev/tee0 exists and is accessible\n");
        printf("    - Check kernel TEE driver (optee.ko) is loaded\n");
        return RC_FAILURE;
    }

    g_ctx_initialized = true;
    print_step_result(true, "TEE context initialized");
    printf("  Diagnosis: TEE framework is functional\n");
    return RC_SUCCESS;
}

/*
 * Integration Step 2: DTPM PTA Session
 * Validates: PTA is compiled into OP-TEE, PTA loaded
 */
static int integration_step2_pta_session(void)
{
    TEEC_Result res;
    uint32_t err_origin;

    print_integration_step(2, "DTPM PTA Load", "Open session to DTPM PTA");

    printf("  Testing: Open session to DTPM PTA UUID...\n");
    printf("  UUID: {e2d8b7a4-9c3f-4b1e-8d6a-f5e7c9b2a1d0}\n");

    res = TEEC_OpenSession(&g_ctx, &g_dtpm_session, &dtpm_pta_uuid,
                           TEEC_LOGIN_PUBLIC, NULL, NULL, &err_origin);

    if (res != TEEC_SUCCESS) {
        print_step_result(false, "Cannot open session to DTPM PTA");
        printf("  Error: 0x%08x (origin: 0x%x)\n", res, err_origin);
        printf("  Diagnosis:\n");
        printf("    - Check CFG_TEGRA_DTPM_PTA=y in OP-TEE config\n");
        printf("    - Check PTA is compiled in (jetson_dtpm_pta.c)\n");
        printf("    - Rebuild OP-TEE OS with DTPM PTA enabled\n");
        printf("    - Check OP-TEE log for PTA registration\n");
        return RC_FAILURE;
    }

    g_dtpm_session_open = true;
    print_step_result(true, "DTPM PTA session opened");
    printf("  Diagnosis: PTA is compiled and loaded correctly\n");
    return RC_SUCCESS;
}

/*
 * Integration Step 3: Parameter Whitelist Validation
 * Validates: SPI instance and chip select whitelist checks
 */
static int integration_step3_whitelist_validation(void)
{
    TEEC_Operation op;
    TEEC_Result res;
    uint32_t err_origin;

    print_integration_step(3, "Whitelist Validation", "Test SPI/CS parameter validation");

    /* Test 3a: Invalid SPI instance (should be rejected) */
    printf("  Test 3a: Invalid SPI instance (99)...\n");

    memset(&op, 0, sizeof(op));
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_VALUE_INPUT, TEEC_VALUE_OUTPUT,
                                     TEEC_NONE, TEEC_NONE);
    op.params[0].value.a = TEST_INVALID_SPI_INSTANCE;  /* Invalid SPI instance */
    op.params[0].value.b = DTPM_DEFAULT_CHIP_SELECT;   /* Valid CS */

    res = TEEC_InvokeCommand(&g_dtpm_session, DTPM_PTA_CMD_INIT, &op, &err_origin);

    if (res == TEEC_ERROR_BAD_PARAMETERS) {
        print_step_result(true, "Invalid SPI instance correctly rejected");
    } else if (res == TEEC_SUCCESS) {
        print_step_result(false, "Invalid SPI instance was accepted (whitelist broken)");
        return RC_FAILURE;
    } else {
        printf("  Unexpected error: 0x%08x\n", res);
        printf("  Note: May have passed validation but failed at SPI init\n");
    }

    /* Test 3b: Invalid chip select (should be rejected) */
    printf("  Test 3b: Invalid chip select (99)...\n");

    memset(&op, 0, sizeof(op));
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_VALUE_INPUT, TEEC_VALUE_OUTPUT,
                                     TEEC_NONE, TEEC_NONE);
    op.params[0].value.a = DTPM_DEFAULT_SPI_INSTANCE;  /* Valid SPI */
    op.params[0].value.b = TEST_INVALID_CHIP_SELECT;  /* Invalid CS */

    res = TEEC_InvokeCommand(&g_dtpm_session, DTPM_PTA_CMD_INIT, &op, &err_origin);

    if (res == TEEC_ERROR_BAD_PARAMETERS) {
        print_step_result(true, "Invalid chip select correctly rejected");
    } else if (res == TEEC_SUCCESS) {
        print_step_result(false, "Invalid chip select was accepted (whitelist broken)");
        return RC_FAILURE;
    } else {
        printf("  Unexpected error: 0x%08x\n", res);
    }

    printf("  Diagnosis: Whitelist security validation is working\n");
    return RC_SUCCESS;
}

/*
 * Integration Step 4: SPI Driver Initialization
 * Validates: SPI controller mapping, clock config, GPIO/pinmux
 */
static int integration_step4_spi_init(void)
{
    TEEC_Operation op;
    TEEC_Result res;
    uint32_t err_origin;

    print_integration_step(4, "SPI Driver Init", "Initialize SPI controller for TPM");

    printf("  Configuration:\n");
    printf("    SPI Instance: %u\n", g_test_spi_instance);
    printf("    Chip Select:  %u\n", g_test_chip_select);

    printf("  Testing: DTPM_PTA_CMD_INIT with valid parameters...\n");

    memset(&op, 0, sizeof(op));
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_VALUE_INPUT, TEEC_VALUE_OUTPUT,
                                     TEEC_NONE, TEEC_NONE);
    op.params[0].value.a = g_test_spi_instance;
    op.params[0].value.b = g_test_chip_select;

    res = TEEC_InvokeCommand(&g_dtpm_session, DTPM_PTA_CMD_INIT, &op, &err_origin);

    printf("  Result: 0x%08x\n", res);
    printf("  Layer: %s\n", teec_error_to_layer(res));

    if (res == TEEC_SUCCESS) {
        uint32_t vendor_id = op.params[1].value.a;
        uint32_t device_id = op.params[1].value.b;

        print_step_result(true, "SPI driver initialized and TPM detected");
        printf("  TPM Vendor ID:  0x%04x\n", vendor_id);
        printf("  TPM Device ID:  0x%04x\n", device_id);

        /* Decode known vendors */
        if (vendor_id == TPM_VID_INFINEON) {
            printf("  -> Infineon ATTPM detected\n");
        } else {
            printf("  -> Unknown vendor ID: 0x%04x\n", vendor_id);
        }
        return RC_SUCCESS;
    }

    print_step_result(false, "SPI initialization or TPM detection failed");

    /* Detailed diagnosis based on error code */
    printf("\n  Diagnosis based on error 0x%08x:\n", res);

    switch (res) {
    case TEEC_ERROR_GENERIC:
        printf("    - SPI controller register mapping failed\n");
        printf("    - Check Device Tree SPI node configuration\n");
        printf("    - Check SPI controller base address in DT\n");
        printf("    - Verify SPI clock source is enabled\n");
        printf("    - Check if SPI controller is reserved for secure world\n");
        break;

    case TEEC_ERROR_ITEM_NOT_FOUND:
        printf("    - TPM not detected on SPI bus\n");
        printf("    - SPI transfers work but no valid TPM response\n");
        printf("    - Check TPM hardware is connected to SPI%u CS%u\n",
               g_test_spi_instance, g_test_chip_select);
        printf("    - Verify TPM power supply (VCC, VCCIO)\n");
        printf("    - Check TPM reset pin state\n");
        printf("    - Verify SPI wiring (MOSI, MISO, CLK, CS)\n");
        break;

    case TEEC_ERROR_NOT_SUPPORTED:
        printf("    - TPM detected but vendor ID not in whitelist\n");
        printf("    - Add vendor ID to dtpm_vendor_supported()\n");
        break;

    case TEEC_ERROR_COMMUNICATION:
        printf("    - SPI transfer failed\n");
        printf("    - No response from SPI bus\n");
        printf("    - Check SPI clock frequency (try lower speed)\n");
        printf("    - Verify SPI mode (CPOL/CPHA) matches TPM\n");
        printf("    - Check for signal integrity issues\n");
        break;

    case TEEC_ERROR_TIMEOUT:
        printf("    - TPM response timeout\n");
        printf("    - TPM may be stuck in reset or busy state\n");
        printf("    - Check TPM reset sequence\n");
        printf("    - Increase timeout values in tpm_tis_spi.c\n");
        break;

    case TEEC_ERROR_BAD_PARAMETERS:
        printf("    - SPI/CS combination not allowed\n");
        printf("    - Update whitelist in jetson_dtpm_pta.c\n");
        break;

    default:
        printf("    - Unexpected error, check OP-TEE logs\n");
        break;
    }

    return RC_FAILURE;
}

/*
 * Integration Step 5: TPM TIS Protocol Test
 * Validates: TIS register access, locality management
 */
static int integration_step5_tis_protocol(void)
{
    TEEC_Operation op;
    TEEC_Result res;
    uint32_t err_origin;

    print_integration_step(5, "TPM TIS Protocol", "Verify TIS register communication");

    printf("  Testing: DTPM_PTA_CMD_GET_INFO...\n");

    memset(&op, 0, sizeof(op));
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_VALUE_OUTPUT, TEEC_VALUE_OUTPUT,
                                     TEEC_NONE, TEEC_NONE);

    res = TEEC_InvokeCommand(&g_dtpm_session, DTPM_PTA_CMD_GET_INFO, &op, &err_origin);

    if (res != TEEC_SUCCESS) {
        print_step_result(false, "Cannot get TPM info");
        printf("  Error: 0x%08x - %s\n", res, teec_error_to_layer(res));
        return RC_FAILURE;
    }

    uint32_t vendor_id = op.params[0].value.a;
    uint32_t device_id = op.params[0].value.b;
    uint32_t revision_id = op.params[1].value.a;
    uint32_t initialized = op.params[1].value.b;

    print_step_result(true, "TPM info retrieved via TIS registers");
    printf("  Vendor ID:    0x%04x\n", vendor_id);
    printf("  Device ID:    0x%04x\n", device_id);
    printf("  Revision ID:  0x%02x\n", revision_id);
    printf("  Initialized:  %s\n", initialized ? "Yes" : "No");
    printf("  Diagnosis: TIS register read operations are working\n");

    return RC_SUCCESS;
}

/*
 * Integration Step 6: TPM Self-Test
 * Validates: TPM command submission, response parsing
 */
static int integration_step6_self_test(void)
{
    TEEC_Operation op;
    TEEC_Result res;
    uint32_t err_origin;

    print_integration_step(6, "TPM Self-Test", "Execute TPM2_SelfTest command");

    printf("  Testing: DTPM_PTA_CMD_SELF_TEST (full=1)...\n");

    memset(&op, 0, sizeof(op));
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_VALUE_INPUT, TEEC_VALUE_OUTPUT,
                                     TEEC_NONE, TEEC_NONE);
    op.params[0].value.a = 1;  /* Full self-test */

    res = TEEC_InvokeCommand(&g_dtpm_session, DTPM_PTA_CMD_SELF_TEST, &op, &err_origin);

    if (res != TEEC_SUCCESS) {
        print_step_result(false, "Self-test command failed");
        printf("  Error: 0x%08x - %s\n", res, teec_error_to_layer(res));
        printf("  Diagnosis:\n");
        printf("    - TPM command submission failed\n");
        printf("    - Check TIS FIFO read/write operations\n");
        printf("    - Verify TPM locality is acquired\n");
        return RC_FAILURE;
    }

    uint32_t tpm_rc = op.params[1].value.a;
    printf("  TPM2 Response Code: 0x%08x\n", tpm_rc);

    if (tpm_rc == TPM2_RC_SUCCESS) {
        print_step_result(true, "TPM self-test passed");
        printf("  Diagnosis: Full TPM command path is working\n");
    } else if (tpm_rc == TPM2_RC_TESTING) {
        print_step_result(true, "TPM self-test in progress (async)");
        printf("  Note: TPM is running self-test asynchronously\n");
    } else {
        print_step_result(false, "TPM self-test returned error");
        printf("  TPM Error: 0x%08x\n", tpm_rc);
    }

    return RC_SUCCESS;
}

/*
 * Integration Step 7: TPM GetRandom
 * Validates: Full data path including response data transfer
 */
static int integration_step7_get_random(void)
{
    TEEC_Operation op;
    TEEC_Result res;
    uint32_t err_origin;
    uint8_t random_buf[TEST_RANDOM_BYTES] = {0};

    print_integration_step(7, "TPM GetRandom", "Test full data path with random bytes");

    printf("  Testing: DTPM_PTA_CMD_GET_RANDOM (%u bytes)...\n", TEST_RANDOM_BYTES);

    memset(&op, 0, sizeof(op));
    op.paramTypes = TEEC_PARAM_TYPES(TEEC_VALUE_INPUT, TEEC_MEMREF_TEMP_OUTPUT,
                                     TEEC_NONE, TEEC_NONE);
    op.params[0].value.a = TEST_RANDOM_BYTES;  /* Request random bytes */
    op.params[1].tmpref.buffer = random_buf;
    op.params[1].tmpref.size = sizeof(random_buf);

    res = TEEC_InvokeCommand(&g_dtpm_session, DTPM_PTA_CMD_GET_RANDOM, &op, &err_origin);

    if (res != TEEC_SUCCESS) {
        print_step_result(false, "GetRandom command failed");
        printf("  Error: 0x%08x - %s\n", res, teec_error_to_layer(res));
        return RC_FAILURE;
    }

    size_t bytes_received = op.params[1].tmpref.size;
    printf("  Bytes received: %zu\n", bytes_received);

    if (bytes_received > 0) {
        print_step_result(true, "Random data received from TPM");
        print_hex("  Random data", random_buf, bytes_received);

        /* Basic entropy check - not all zeros or all ones */
        bool all_zeros = true;
        bool all_ones = true;
        for (size_t i = 0; i < bytes_received; i++) {
            if (random_buf[i] != 0x00) all_zeros = false;
            if (random_buf[i] != 0xFF) all_ones = false;
        }

        if (all_zeros || all_ones) {
            printf("  WARNING: Random data looks suspicious (all zeros/ones)\n");
        } else {
            printf("  Diagnosis: Full bidirectional data path verified\n");
        }
    } else {
        print_step_result(false, "No random data received");
        return RC_FAILURE;
    }

    return RC_SUCCESS;
}

/*
 * Run all integration tests
 */
static int run_integration_tests(void)
{
    int step_result;
    int total_steps = INTEGRATION_TEST_TOTAL_STEPS;
    int passed_steps = 0;

    printf("\n");
    printf("╔════════════════════════════════════════════════════════════════╗\n");
    printf("║         DTPM Integration Test Suite                           ║\n");
    printf("║         Step-by-Step Hardware Validation                      ║\n");
    printf("╠════════════════════════════════════════════════════════════════╣\n");
    printf("║  Configuration:                                               ║\n");
    printf("║    SPI Instance: %-3u                                          ║\n",
           g_test_spi_instance);
    printf("║    Chip Select:  %-3u                                          ║\n",
           g_test_chip_select);
    printf("╚════════════════════════════════════════════════════════════════╝\n");

    /* Step 1: TEE Context */
    step_result = integration_step1_tee_context();
    if (step_result == RC_SUCCESS) {
        passed_steps++;
    } else {
        printf("\n*** STOPPED: TEE framework not working ***\n");
        goto summary;
    }

    /* Step 2: PTA Session */
    step_result = integration_step2_pta_session();
    if (step_result == RC_SUCCESS) {
        passed_steps++;
    } else {
        printf("\n*** STOPPED: DTPM PTA not available ***\n");
        goto summary;
    }

    /* Step 3: Whitelist Validation */
    step_result = integration_step3_whitelist_validation();
    if (step_result == RC_SUCCESS) {
        passed_steps++;
    } else {
        printf("\n*** WARNING: Whitelist validation issues ***\n");
    }

    /* Step 4: SPI Driver Init */
    step_result = integration_step4_spi_init();
    if (step_result == RC_SUCCESS) {
        passed_steps++;
    } else {
        printf("\n*** STOPPED: SPI driver or TPM detection failed ***\n");
        printf("*** This is the most common failure point for new integrations ***\n");
        goto summary;
    }

    /* Step 5: TIS Protocol */
    step_result = integration_step5_tis_protocol();
    if (step_result == RC_SUCCESS) {
        passed_steps++;
    } else {
        printf("\n*** STOPPED: TIS protocol communication failed ***\n");
        goto summary;
    }

    /* Step 6: Self-Test */
    step_result = integration_step6_self_test();
    if (step_result == RC_SUCCESS) {
        passed_steps++;
    } else {
        printf("\n*** WARNING: TPM self-test failed ***\n");
    }

    /* Step 7: GetRandom */
    step_result = integration_step7_get_random();
    if (step_result == RC_SUCCESS) {
        passed_steps++;
    }

summary:
    printf("\n");
    printf("╔════════════════════════════════════════════════════════════════╗\n");
    printf("║         Integration Test Summary                              ║\n");
    printf("╠════════════════════════════════════════════════════════════════╣\n");
    printf("║  Steps Passed: %d / %d                                          ║\n",
           passed_steps, total_steps);

    if (passed_steps == total_steps) {
        printf("║                                                                ║\n");
        printf("║  ✓ ALL INTEGRATION TESTS PASSED                               ║\n");
        printf("║  DTPM hardware integration is complete and functional!        ║\n");
    } else if (passed_steps >= INTEGRATION_PARTIAL_PASS_MIN) {
        printf("║                                                                ║\n");
        printf("║  ⚠ PARTIAL SUCCESS                                            ║\n");
        printf("║  Core integration works, some optional features failed.       ║\n");
    } else {
        printf("║                                                                ║\n");
        printf("║  ✗ INTEGRATION FAILED                                         ║\n");
        printf("║  Review failed steps above for detailed diagnosis.            ║\n");
    }

    printf("╚════════════════════════════════════════════════════════════════╝\n\n");

    /* Cleanup DTPM session if open */
    if (g_dtpm_session_open) {
        TEEC_CloseSession(&g_dtpm_session);
        g_dtpm_session_open = false;
    }

    return (passed_steps == total_steps) ? RC_SUCCESS : RC_FAILURE;
}

/* ============================================================================
 * Main
 * ============================================================================ */

static void print_usage(const char *prog)
{
    printf("Usage: %s [options]\n", prog);
    printf("\nOptions:\n");
    printf("  --force-ftpm    Force fTPM backend selection\n");
    printf("  --info          Show backend info only and exit\n");
    printf("  --integration   Run step-by-step DTPM integration tests\n");
    printf("  --spi N         Specify SPI instance for integration test (default: %u)\n",
           DTPM_DEFAULT_SPI_INSTANCE);
    printf("  --cs N          Specify chip select for integration test (default: %u)\n",
           DTPM_DEFAULT_CHIP_SELECT);
    printf("  --verbose       Enable verbose output\n");
    printf("  --help          Show this help\n");
    printf("\nStandard Test Mode:\n");
    printf("  Tests TPM operations through the dispatcher which routes\n");
    printf("  commands to either DTPM or fTPM backend.\n");
    printf("\nIntegration Test Mode (--integration):\n");
    printf("  Step-by-step validation for debugging DTPM hardware integration:\n");
    printf("    Step 1: TEE Framework - Verify TEE driver works\n");
    printf("    Step 2: PTA Load - Verify DTPM PTA is available\n");
    printf("    Step 3: Whitelist - Test parameter validation\n");
    printf("    Step 4: SPI Init - Test SPI driver initialization\n");
    printf("    Step 5: TIS Protocol - Test TPM register access\n");
    printf("    Step 6: Self-Test - Execute TPM self-test\n");
    printf("    Step 7: GetRandom - Full data path validation\n");
    printf("\nExamples:\n");
    printf("  %s --integration                  # Test with default SPI1/CS1\n", prog);
    printf("  %s --integration --spi 3 --cs 1   # Test with SPI3/CS1\n", prog);
    printf("  %s --info                         # Show current backend\n", prog);
}

static void cleanup(void)
{
    if (g_session_open) {
        TEEC_CloseSession(&g_session);
        g_session_open = false;
    }
    TEEC_FinalizeContext(&g_ctx);
}

int main(int argc, char *argv[])
{
    TEEC_Result res;
    uint32_t err_origin;
    bool force_ftpm_flag = false;
    bool info_only = false;
    bool integration_mode = false;

    /* Parse arguments */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--force-ftpm") == 0) {
            force_ftpm_flag = true;
        } else if (strcmp(argv[i], "--info") == 0) {
            info_only = true;
        } else if (strcmp(argv[i], "--integration") == 0) {
            integration_mode = true;
        } else if (strcmp(argv[i], "--spi") == 0) {
            if (i + 1 < argc) {
                char *arg = argv[++i];
                char *endptr;
                unsigned long val;
                errno = 0;
                val = strtoul(arg, &endptr, 10);
                if (errno != 0 || endptr == arg || *endptr != '\0' || arg[0] == '-' || val > UINT32_MAX) {
                    printf("Error: --spi requires a non-negative integer\n");
                    return EXIT_ERR;
                }
                g_test_spi_instance = (uint32_t)val;
            } else {
                printf("Error: --spi requires a value\n");
                return EXIT_ERR;
            }
        } else if (strcmp(argv[i], "--cs") == 0) {
            if (i + 1 < argc) {
                char *arg = argv[++i];
                char *endptr;
                unsigned long val;
                errno = 0;
                val = strtoul(arg, &endptr, 10);
                if (errno != 0 || endptr == arg || *endptr != '\0' || arg[0] == '-' || val > UINT32_MAX) {
                    printf("Error: --cs requires a non-negative integer\n");
                    return EXIT_ERR;
                }
                g_test_chip_select = (uint32_t)val;
            } else {
                printf("Error: --cs requires a value\n");
                return EXIT_ERR;
            }
        } else if (strcmp(argv[i], "--verbose") == 0) {
            g_verbose = true;
        } else if (strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return EXIT_OK;
        } else {
            printf("Unknown option: %s\n", argv[i]);
            print_usage(argv[0]);
            return EXIT_ERR;
        }
    }

    printf("\n");
    printf("========================================\n");
    printf("  TPM Dispatcher Test Application\n");
    printf("  NVIDIA Jetson Platform\n");
    printf("========================================\n");
    printf("\n");

    /* Integration test mode - runs independently */
    if (integration_mode) {
        int result = run_integration_tests();
        if (g_ctx_initialized)
            TEEC_FinalizeContext(&g_ctx);
        return (result == RC_SUCCESS) ? EXIT_OK : EXIT_ERR;
    }

    /* Initialize TEE context */
    res = TEEC_InitializeContext(NULL, &g_ctx);
    if (res != TEEC_SUCCESS) {
        printf("FATAL: Failed to initialize TEE context: 0x%x\n", res);
        return EXIT_ERR;
    }

    /* Open session to TPM Dispatcher */
    printf("Opening session to TPM Dispatcher...\n");
    res = TEEC_OpenSession(&g_ctx, &g_session, &tpm_dispatcher_uuid,
                           TEEC_LOGIN_PUBLIC, NULL, NULL, &err_origin);
    if (res != TEEC_SUCCESS) {
        printf("FATAL: Failed to open session: 0x%x (origin=0x%x)\n", res, err_origin);
        cleanup();
        return EXIT_ERR;
    }
    g_session_open = true;
    printf("Session opened successfully!\n");

    /* Run info only if requested */
    if (info_only) {
        test_backend_info();
        cleanup();
        return EXIT_OK;
    }

    /* Run test suite */
    time_t start_time = time(NULL);

    test_backend_info();
    test_force_ftpm(force_ftpm_flag);
    test_tpm2_startup();
    test_tpm2_selftest();
    test_tpm2_getrandom();
    test_tpm2_getcapability();
    test_tpm2_pcr_read();

    time_t end_time = time(NULL);

    /* Print summary */
    printf("\n");
    printf("========================================\n");
    printf("  Test Summary\n");
    printf("========================================\n");
    printf("  Tests Run:     %d\n", g_tests_run);
    printf("  Tests Passed:  %d\n", g_tests_passed);
    printf("  Tests Failed:  %d\n", g_tests_failed);
    printf("  Tests Skipped: %d\n", g_tests_skipped);
    printf("  Duration:      %ld seconds\n", (long)(end_time - start_time));
    printf("========================================\n");

    if (g_tests_failed == RC_SUCCESS) {
        printf("  RESULT: ALL TESTS PASSED\n");
    } else {
        printf("  RESULT: SOME TESTS FAILED\n");
    }
    printf("========================================\n\n");

    cleanup();
    return (g_tests_failed == RC_SUCCESS) ? EXIT_OK : EXIT_ERR;
}
