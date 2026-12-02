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
 * SECURITY: TPM Dispatcher TA Implementation
 *
 * This TA provides a unified TPM interface that routes commands to
 * either the fTPM or DTPM backend. It is used to provide a unified
 * TPM interface to the system.
 *
 * Routing Policy:
 * 1. On first command, attempt DTPM initialization
 * 2. If DTPM is available and responds, use DTPM for all commands
 * 3. If DTPM is not available, fall back to fTPM
 * 4. Once a backend is selected, it is locked GLOBALLY (system-wide)
 *
 * IMPORTANT - Backend Lock Scope:
 * - The backend selection is GLOBAL, not per-session
 * - g_dispatcher state is shared across ALL sessions and ALL clients
 * - Once locked, the same backend is used by UEFI, Linux, and all TAs
 * - This is intentional: TPM state must be consistent across the system
 * - Backend lock persists until TA destruction (typically system reboot)
 *
 * Security Features:
 * - Single active backend to prevent confusion
 * - Global backend lock prevents switching attacks
 * - Full input validation on all commands
 * - Timeout handling for TPM operations
 */

#include <tee_internal_api.h>
#include <tee_internal_api_extensions.h>
#include <string.h>
#include <trace.h>

#include <tpm_dispatcher_ta.h>
#include <tpm2_protocol.h>

/* Trace configuration */
#define TA_NAME "tpm_dispatcher.ta"

/*
 * DTPM PTA Command IDs (from pta_dtpm.h)
 */
#define DTPM_PTA_CMD_SUBMIT     0x0001U
#define DTPM_PTA_CMD_INIT       0x0002U
/*
 * DTPM_PTA_CMD_GET_INFO is not used by dispatcher TA
 * but it is defined here to avoid conflicts with fTPM TA
 * DTPM device info is stored in g_dispatcher structure during initialization
 * and can be retrieved using TPM_DISPATCHER_CMD_GET_INFO command.
 */
#define DTPM_PTA_CMD_GET_INFO   0x0003U
#define DTPM_PTA_CMD_SHUTDOWN   0x0004U

/*
 * fTPM TA Command IDs (from ftpm_ta.h)
 */
#define FTPM_TA_CMD_SUBMIT      0x0000U
#define FTPM_TA_CMD_EMULATE_PPI 0x0001U

/*
 * Global dispatcher state
 *
 * SECURITY: This state is GLOBAL and shared across ALL sessions.
 * - All clients (UEFI, Linux, other TAs) share this single state
 * - Once backend_locked=true, it remains locked until TA destruction
 * - This ensures consistent TPM behavior across the entire system
 * - The lock prevents mid-operation backend switching attacks
 */
static struct {
    uint8_t active_backend;     /* TPM_BACKEND_NONE/FTPM/DTPM */
    bool    backend_locked;     /* Once true, backend cannot change (global) */
    uint16_t dtpm_vendor_id;    /* DTPM vendor ID if available */
    uint16_t dtpm_device_id;    /* DTPM device ID if available */
} g_dispatcher = {
    .active_backend = TPM_BACKEND_NONE,
    .backend_locked = false,
    .dtpm_vendor_id = 0,
    .dtpm_device_id = 0
};

/* Session handles for backends */
static TEE_TASessionHandle g_dtpm_session = TEE_HANDLE_NULL;
static TEE_TASessionHandle g_ftpm_session = TEE_HANDLE_NULL;

/* Backend session and command timeout in milliseconds */
#define TPM_DISPATCHER_BACKEND_TIMEOUT_MS 60000U

/**
 * @brief Initialize connection to DTPM PTA
 *
 * SECURITY: Attempts to initialize DTPM and verify it's operational
 */
static TEE_Result init_dtpm_backend(void)
{
    TEE_Result res;
    TEE_UUID dtpm_uuid = DTPM_PTA_UUID;
    uint32_t param_types;
    TEE_Param params[4] = { 0 };
    uint32_t ret_origin;

    IMSG("Attempting DTPM initialization");

    /* Open session to DTPM PTA */
    res = TEE_OpenTASession(&dtpm_uuid, TPM_DISPATCHER_BACKEND_TIMEOUT_MS,
                            0, NULL, &g_dtpm_session, &ret_origin);
    if (res != TEE_SUCCESS) {
        IMSG("Failed to open DTPM session: 0x%x", res);
        return res;
    }

    /* Initialize DTPM hardware */
    param_types = TEE_PARAM_TYPES(TEE_PARAM_TYPE_VALUE_INPUT,
                                  TEE_PARAM_TYPE_VALUE_OUTPUT,
                                  TEE_PARAM_TYPE_NONE,
                                  TEE_PARAM_TYPE_NONE);

    params[0].value.a = 1;  /* SPI instance 1 */
    params[0].value.b = 1;  /* Chip select 1 (SLB9672 on CS1) */

    res = TEE_InvokeTACommand(g_dtpm_session, TPM_DISPATCHER_BACKEND_TIMEOUT_MS,
                              DTPM_PTA_CMD_INIT,
                              param_types, params, &ret_origin);

    if (res != TEE_SUCCESS) {
        IMSG("DTPM init failed: 0x%x", res);
        TEE_CloseTASession(g_dtpm_session);
        g_dtpm_session = TEE_HANDLE_NULL;
        return res;
    }

    /* Store DTPM device info */
    g_dispatcher.dtpm_vendor_id = (uint16_t)params[1].value.a;
    g_dispatcher.dtpm_device_id = (uint16_t)params[1].value.b;

    IMSG("DTPM initialized: VID=0x%04x DID=0x%04x",
         g_dispatcher.dtpm_vendor_id, g_dispatcher.dtpm_device_id);

    return TEE_SUCCESS;
}

/**
 * @brief Initialize connection to fTPM TA
 *
 * NOTE: Uses FTPM_INTERNAL_TA_UUID - the fTPM TA must be rebuilt with
 * this new UUID when using the TPM Dispatcher architecture.
 */
static TEE_Result init_ftpm_backend(void)
{
    TEE_Result res;
    TEE_UUID ftpm_uuid = FTPM_INTERNAL_TA_UUID;
    uint32_t ret_origin;

    DMSG("Attempting fTPM initialization");

    /* Open session to fTPM TA (using internal UUID) */
    res = TEE_OpenTASession(&ftpm_uuid, TPM_DISPATCHER_BACKEND_TIMEOUT_MS,
                            0, NULL, &g_ftpm_session, &ret_origin);
    if (res != TEE_SUCCESS) {
        EMSG("Failed to open fTPM session: 0x%x", res);
        return res;
    }

    IMSG("fTPM backend initialized");
    return TEE_SUCCESS;
}

/**
 * @brief Select and lock the active TPM backend
 *
 * SECURITY: This implements the backend selection policy:
 * - Try DTPM first
 * - Fall back to fTPM if DTPM not available
 * - Lock the selected backend
 */
static TEE_Result select_backend(void)
{
    TEE_Result res;

    /* If already locked, nothing to do */
    if (g_dispatcher.backend_locked) {
        return TEE_SUCCESS;
    }

    /*
     * Try DTPM first (discrete TPM preferred for security).
     * If DTPM hardware is not available on this platform,
     * init_dtpm_backend() will return TEE_ERROR_NOT_SUPPORTED
     * and we fall back to fTPM.
     */
    res = init_dtpm_backend();
    if (res == TEE_SUCCESS) {
        g_dispatcher.active_backend = TPM_BACKEND_DTPM;
        g_dispatcher.backend_locked = true;
        IMSG("Selected DTPM backend (locked)");
        return TEE_SUCCESS;
    }

    IMSG("DTPM not available (0x%x), falling back to fTPM", res);

    /* Fall back to fTPM */
    res = init_ftpm_backend();
    if (res == TEE_SUCCESS) {
        g_dispatcher.active_backend = TPM_BACKEND_FTPM;
        g_dispatcher.backend_locked = true;
        IMSG("Selected fTPM backend (locked)");
        return TEE_SUCCESS;
    }

    EMSG("No TPM backend available!");
    return TEE_ERROR_ITEM_NOT_FOUND;
}

/**
 * @brief Submit command to active backend
 */
static TEE_Result submit_to_backend(const void *cmd_buf, uint32_t cmd_size,
                                    void *rsp_buf, uint32_t *rsp_size)
{
    TEE_Result res;
    uint32_t param_types;
    TEE_Param params[4] = { 0 };
    uint32_t ret_origin;

    /* Set up parameters */
    param_types = TEE_PARAM_TYPES(TEE_PARAM_TYPE_MEMREF_INPUT,
                                  TEE_PARAM_TYPE_MEMREF_INOUT,
                                  TEE_PARAM_TYPE_NONE,
                                  TEE_PARAM_TYPE_NONE);

    params[0].memref.buffer = (void *)cmd_buf;
    params[0].memref.size = cmd_size;
    params[1].memref.buffer = rsp_buf;
    params[1].memref.size = *rsp_size;

    if (g_dispatcher.active_backend == TPM_BACKEND_DTPM) {
        /* Submit to DTPM */
        res = TEE_InvokeTACommand(g_dtpm_session, TPM_DISPATCHER_BACKEND_TIMEOUT_MS,
                                  DTPM_PTA_CMD_SUBMIT,
                                  param_types, params, &ret_origin);
    } else if (g_dispatcher.active_backend == TPM_BACKEND_FTPM) {
        /* Submit to fTPM */
        res = TEE_InvokeTACommand(g_ftpm_session, TPM_DISPATCHER_BACKEND_TIMEOUT_MS,
                                  FTPM_TA_CMD_SUBMIT,
                                  param_types, params, &ret_origin);
    } else {
        EMSG("No active backend");
        return TEE_ERROR_BAD_STATE;
    }

    *rsp_size = params[1].memref.size;

    return res;
}

/**
 * @brief Handle TPM_DISPATCHER_CMD_SUBMIT
 */
static TEE_Result cmd_submit(uint32_t param_types, TEE_Param params[4])
{
    TEE_Result res;
    uint32_t exp_pt;
    uint32_t rsp_size;

    exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_MEMREF_INPUT,
                             TEE_PARAM_TYPE_MEMREF_INOUT,
                             TEE_PARAM_TYPE_NONE,
                             TEE_PARAM_TYPE_NONE);

    if (param_types != exp_pt) {
        EMSG("Bad parameter types");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* SECURITY: Validate command buffer */
    if (!params[0].memref.buffer || params[0].memref.size < TPM2_HDR_SIZE ||
        params[0].memref.size > TPM_MAX_COMMAND_SIZE) {
        EMSG("Invalid command buffer");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* SECURITY: Validate response buffer */
    if (!params[1].memref.buffer || params[1].memref.size < TPM2_HDR_SIZE ||
        params[1].memref.size > TPM_MAX_RESPONSE_SIZE) {
        EMSG("Invalid response buffer");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* Select backend if not already done */
    if (!g_dispatcher.backend_locked) {
        res = select_backend();
        if (res != TEE_SUCCESS) {
            return res;
        }
    }

    /* Submit to active backend - use temp variable for size conversion */
    rsp_size = (uint32_t)params[1].memref.size;
    res = submit_to_backend(params[0].memref.buffer,
                            (uint32_t)params[0].memref.size,
                            params[1].memref.buffer,
                            &rsp_size);
    params[1].memref.size = rsp_size;

    return res;
}

/**
 * @brief Handle TPM_DISPATCHER_CMD_EMULATE_PPI
 *
 * PPI (Physical Presence Interface) emulation is only supported by fTPM.
 * If DTPM is active, this returns TEE_ERROR_NOT_SUPPORTED because discrete
 * TPMs typically have their own hardware physical presence mechanism.
 *
 * This command is forwarded directly to fTPM backend.
 */
static TEE_Result cmd_emulate_ppi(uint32_t param_types, TEE_Param params[4])
{
    TEE_Result res;
    uint32_t exp_pt;
    uint32_t ret_origin;

    exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_MEMREF_INPUT,
                             TEE_PARAM_TYPE_MEMREF_INOUT,
                             TEE_PARAM_TYPE_NONE,
                             TEE_PARAM_TYPE_NONE);

    if (param_types != exp_pt) {
        EMSG("Bad parameter types for PPI");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    if (!params[0].memref.buffer || params[0].memref.size == 0 ||
        params[0].memref.size > TPM_MAX_COMMAND_SIZE ||
        !params[1].memref.buffer || params[1].memref.size == 0 ||
        params[1].memref.size > TPM_MAX_RESPONSE_SIZE) {
        EMSG("PPI memref buffer or size invalid");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* Select backend if not already done */
    if (!g_dispatcher.backend_locked) {
        res = select_backend();
        if (res != TEE_SUCCESS) {
            return res;
        }
    }

    /*
     * PPI emulation is only supported by fTPM.
     * Discrete TPMs have hardware physical presence mechanisms.
     */
    if (g_dispatcher.active_backend == TPM_BACKEND_DTPM) {
        IMSG("PPI not supported with DTPM backend");
        return TEE_ERROR_NOT_SUPPORTED;
    }

    if (g_dispatcher.active_backend != TPM_BACKEND_FTPM) {
        EMSG("No active backend for PPI");
        return TEE_ERROR_BAD_STATE;
    }

    /* Ensure fTPM session is open */
    if (g_ftpm_session == TEE_HANDLE_NULL) {
        res = init_ftpm_backend();
        if (res != TEE_SUCCESS) {
            return res;
        }
    }

    /* Forward PPI command to fTPM backend */
    DMSG("Forwarding PPI command to fTPM");
    res = TEE_InvokeTACommand(g_ftpm_session, TPM_DISPATCHER_BACKEND_TIMEOUT_MS,
                              FTPM_TA_CMD_EMULATE_PPI,
                              param_types, params, &ret_origin);

    if (res != TEE_SUCCESS) {
        EMSG("fTPM PPI command failed: 0x%x (origin: %u)", res, ret_origin);
    }

    return res;
}

/**
 * @brief Handle TPM_DISPATCHER_CMD_GET_INFO
 */
static TEE_Result cmd_get_info(uint32_t param_types, TEE_Param params[4])
{
    uint32_t exp_pt;

    exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_VALUE_OUTPUT,
                             TEE_PARAM_TYPE_VALUE_OUTPUT,
                             TEE_PARAM_TYPE_NONE,
                             TEE_PARAM_TYPE_NONE);

    if (param_types != exp_pt) {
        EMSG("Bad parameter types");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    params[0].value.a = g_dispatcher.active_backend;
    params[0].value.b = g_dispatcher.backend_locked ? 1 : 0;
    params[1].value.a = g_dispatcher.dtpm_vendor_id;
    params[1].value.b = g_dispatcher.dtpm_device_id;

    return TEE_SUCCESS;
}

#ifdef CFG_TPM_DISPATCHER_DEBUG
/**
 * @brief Handle TPM_DISPATCHER_CMD_FORCE_BACKEND (debug only)
 *
 * SECURITY: This command is only available in debug builds.
 * It allows forcing a specific TPM backend for testing purposes.
 */
static TEE_Result cmd_force_backend(uint32_t param_types, TEE_Param params[4])
{
    TEE_Result res;
    uint32_t exp_pt;
    uint32_t requested_backend;

    exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_VALUE_INPUT,
                             TEE_PARAM_TYPE_NONE,
                             TEE_PARAM_TYPE_NONE,
                             TEE_PARAM_TYPE_NONE);

    if (param_types != exp_pt) {
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* Don't allow forcing if already locked */
    if (g_dispatcher.backend_locked) {
        EMSG("Cannot force backend - already locked");
        return TEE_ERROR_ACCESS_DENIED;
    }

    requested_backend = params[0].value.a;

    if (requested_backend == TPM_BACKEND_DTPM) {
        res = init_dtpm_backend();
        if (res == TEE_SUCCESS) {
            g_dispatcher.active_backend = TPM_BACKEND_DTPM;
            g_dispatcher.backend_locked = true;
            IMSG("Forced DTPM backend");
        }
        return res;
    } else if (requested_backend == TPM_BACKEND_FTPM) {
        res = init_ftpm_backend();
        if (res == TEE_SUCCESS) {
            g_dispatcher.active_backend = TPM_BACKEND_FTPM;
            g_dispatcher.backend_locked = true;
            IMSG("Forced fTPM backend");
        }
        return res;
    }

    return TEE_ERROR_BAD_PARAMETERS;
}

#endif /* CFG_TPM_DISPATCHER_DEBUG */

/*
 * TA Entry Points
 */

TEE_Result TA_CreateEntryPoint(void)
{
    IMSG("TPM Dispatcher TA created");
    return TEE_SUCCESS;
}

void TA_DestroyEntryPoint(void)
{
    /* Close any open sessions */
    if (g_dtpm_session != TEE_HANDLE_NULL) {
        /* Shutdown DTPM before closing */
        uint32_t pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_NONE,
                                      TEE_PARAM_TYPE_NONE,
                                      TEE_PARAM_TYPE_NONE,
                                      TEE_PARAM_TYPE_NONE);
        TEE_Param params[4] = { };
        uint32_t ret_origin;
        TEE_InvokeTACommand(g_dtpm_session, TPM_DISPATCHER_BACKEND_TIMEOUT_MS,
                            DTPM_PTA_CMD_SHUTDOWN, pt, params, &ret_origin);
        TEE_CloseTASession(g_dtpm_session);
        g_dtpm_session = TEE_HANDLE_NULL;
    }

    if (g_ftpm_session != TEE_HANDLE_NULL) {
        TEE_CloseTASession(g_ftpm_session);
        g_ftpm_session = TEE_HANDLE_NULL;
    }

    IMSG("TPM Dispatcher TA destroyed");
}

TEE_Result TA_OpenSessionEntryPoint(uint32_t param_types __unused,
                                    TEE_Param params[4] __unused,
                                    void **sess_ctx __unused)
{
    IMSG("TPM Dispatcher session opened");
    return TEE_SUCCESS;
}

void TA_CloseSessionEntryPoint(void *sess_ctx __unused)
{
    IMSG("TPM Dispatcher session closed");
}

TEE_Result TA_InvokeCommandEntryPoint(void *sess_ctx __unused,
                                      uint32_t cmd_id,
                                      uint32_t param_types,
                                      TEE_Param params[4])
{
    DMSG("TPM Dispatcher command invoked: 0x%x", cmd_id);
    switch (cmd_id) {
    /* fTPM-compatible commands (0x0000-0x00FF) */
    case TPM_DISPATCHER_CMD_SUBMIT:
        return cmd_submit(param_types, params);

    case TPM_DISPATCHER_CMD_EMULATE_PPI:
        return cmd_emulate_ppi(param_types, params);

    /* Dispatcher-specific commands (0x1000+) */
    case TPM_DISPATCHER_CMD_GET_INFO:
        return cmd_get_info(param_types, params);

#ifdef CFG_TPM_DISPATCHER_DEBUG
    case TPM_DISPATCHER_CMD_FORCE_BACKEND:
        return cmd_force_backend(param_types, params);
#endif

    default:
        EMSG("Unknown command: 0x%x", cmd_id);
        return TEE_ERROR_NOT_SUPPORTED;
    }
}
