// SPDX-License-Identifier: BSD-2-Clause
/*
 * SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 */

/*
 * SECURITY: DTPM PTA Implementation - Discrete TPM Pseudo Trusted Application
 *
 * This PTA provides access to a discrete TPM (dTPM) connected via SPI.
 * It implements the OP-TEE Mediated Architecture as specified in the
 * NVIDIA Jetson Discrete TPM Integration design document.
 *
 * Key Security Features:
 * - Input validation for all commands
 * - Timeout handling to prevent hangs
 * - Exclusive access through mutex (serialized command processing)
 * - SPI instance/chip-select whitelist validation
 * - Device Tree validation for hardware configuration
 * - Supported TPM vendor ID verification
 * - Polling mode for reliable operation
 *
 * Command Processing Model:
 * - Commands are processed serially (one at a time) via mutex protection
 * - No internal command queue; mutex ensures exclusive TPM access
 * - Each command blocks until TPM response is received or timeout
 */

#include <kernel/pseudo_ta.h>
#include <kernel/mutex.h>
#include <kernel/dt.h>
#if defined(CFG_TEGRA_DTPM_REPLAY_EVENT_LOG)
#include <kernel/tpm.h>
#include <stdlib.h>
#endif
#include <initcall.h>
#include <libfdt.h>
#include <mm/core_memprot.h>
#include <inttypes.h>
#include <string.h>
#include <trace.h>
#include <util.h>

#include <jetson_dtpm_pta.h>
#include <tegra_bpmp_car.h>
#include <tpm_tis_spi.h>
#include <tegra_driver_spi.h>
#include <tpm2_protocol.h>

/* PTA name for logging */
#define DTPM_PTA_NAME "dtpm_pta.pta"

/* Trace level */
#define DTPM_TRACE_LEVEL TRACE_DEBUG

#if defined(CFG_TEGRA_DTPM_REPLAY_EVENT_LOG)
/* TCG EFI event log constants */
#define DTPM_TCG_EV_NO_ACTION             0x00000003U
#define DTPM_TCG_HEADER_DIGEST_SIZE       20U
#define DTPM_TCG_PCR_EVENT_HDR_SIZE       32U
#define DTPM_TCG_SPEC_ID_FIXED_SIZE       28U
#define DTPM_TCG_SPEC_ID_ALG_SIZE         4U
#define DTPM_TCG_SPEC_ID_SIGNATURE        "Spec ID Event03"
#define DTPM_TCG_SPEC_ID_SIGNATURE_SIZE   16U
#define DTPM_EVENT_LOG_MAX_ALGS           8U
#define DTPM_EVENT_LOG_MAX_DIGEST_SIZE    64U
#define DTPM_EVENT_LOG_REPLAY_MAX_SIZE     (1024U * 1024U)

/* TPM2_PCR_Extend password authorization area */
#define DTPM_TPM_RS_PW                    0x40000009U
#define DTPM_PCR_EXTEND_AUTH_SIZE         9U
#define DTPM_PCR_EXTEND_RSP_SIZE          64U

struct dtpm_event_log_alg {
    uint16_t id;
    uint16_t digest_size;
};

struct dtpm_event_log_ctx {
    struct dtpm_event_log_alg algs[DTPM_EVENT_LOG_MAX_ALGS];
    uint32_t alg_count;
};
#endif

/*
 * SECURITY: Allowed SPI instances and chip selects for DTPM
 *
 * These whitelists restrict which SPI controllers and chip selects
 * can be used for discrete TPM access. Only authorized hardware
 * configurations are permitted to prevent unauthorized peripheral access.
 *
 * T264 Platform Configuration:
 * - SPI1 (instance 1): DTPM location, base 0x810c590000
 * - CS1: SLB9672 TPM connected to chip select 1 (per schematic)
 */
#define DTPM_ALLOWED_SPI_INSTANCES  { 1U }
#define DTPM_ALLOWED_CHIP_SELECTS   { 1U }
/*
 * SECURITY: Sanity limit for the DT-provided TPM SPI bus frequency.
 * The actual clock rate is cached from tpm@1 spi-max-frequency during
 * driver_init() and then requested from BPMP before touching the controller.
 */
#define DTPM_SPI_MAX_FREQUENCY_HZ   33000000U

static const uint16_t dtpm_supported_vids[] = {
    TPM_VID_INFINEON,
};

/*
 * SECURITY: Audit event types for security logging
 */
enum dtpm_audit_event {
    DTPM_AUDIT_INIT_SUCCESS,
    DTPM_AUDIT_INIT_FAILED,
    DTPM_AUDIT_SPI_REJECTED,
    DTPM_AUDIT_CS_REJECTED,
    DTPM_AUDIT_DT_MISMATCH,
    DTPM_AUDIT_UNKNOWN_VENDOR,
    DTPM_AUDIT_CMD_SUBMITTED,
    DTPM_AUDIT_SHUTDOWN,
};

/**
 * @brief Log security audit event
 *
 * SECURITY: Centralized audit logging for security-relevant events.
 * All security events should be logged through this function for
 * consistent formatting and potential future integration with
 * secure audit infrastructure.
 *
 * @param[in] event      Audit event type
 * @param[in] detail1    Event-specific detail (interpretation depends on event)
 * @param[in] detail2    Event-specific detail (interpretation depends on event)
 */
static void dtpm_audit_log(enum dtpm_audit_event event,
                           uint32_t detail1, uint32_t detail2)
{
    switch (event) {
    case DTPM_AUDIT_INIT_SUCCESS:
        IMSG("[AUDIT] DTPM init success: VID=0x%04x DID=0x%04x",
             detail1, detail2);
        break;
    case DTPM_AUDIT_INIT_FAILED:
        EMSG("[AUDIT] DTPM init failed: error=0x%x spi=%u",
             detail1, detail2);
        break;
    case DTPM_AUDIT_SPI_REJECTED:
        EMSG("[AUDIT] SECURITY: SPI instance rejected: requested=%u",
             detail1);
        break;
    case DTPM_AUDIT_CS_REJECTED:
        EMSG("[AUDIT] SECURITY: Chip select rejected: requested=%u",
             detail1);
        break;
    case DTPM_AUDIT_DT_MISMATCH:
        EMSG("[AUDIT] SECURITY: DT validation failed: type=%u value=0x%x",
             detail1, detail2);
        break;
    case DTPM_AUDIT_UNKNOWN_VENDOR:
        EMSG("[AUDIT] SECURITY WARNING: Unknown TPM vendor: VID=0x%04x",
             detail1);
        break;
    case DTPM_AUDIT_CMD_SUBMITTED:
        DMSG("[AUDIT] TPM command: cmd=0x%08x count=%u", detail1, detail2);
        break;
    case DTPM_AUDIT_SHUTDOWN:
        IMSG("[AUDIT] DTPM shutdown: commands_processed=%u", detail1);
        break;
    default:
        EMSG("[AUDIT] Unknown event: %d", event);
        break;
    }
}

/*
 * Global DTPM state
 * SECURITY: Protected by mutex for exclusive access
 */
static struct {
    struct tpm_tis_spi_handle tpm_handle;
    bool initialized;
    bool event_log_processed;
    uint32_t command_count;  /* Statistics: total commands processed */
} dtpm_state = { 0 };

/* Mutex for exclusive DTPM access */
static struct mutex dtpm_mutex = MUTEX_INITIALIZER;

static TEE_Result dtpm_submit_command(const uint8_t *cmd_buf,
                                      uint32_t cmd_size,
                                      uint8_t *rsp_buf,
                                      uint32_t *rsp_size);
#if defined(CFG_TEGRA_DTPM_REPLAY_EVENT_LOG)
static TEE_Result dtpm_process_tpm_event_log(void);

/*
 * Big-endian extraction macros from tpm2_protocol.h:
 *   TPM2_BE16(buf) - extract 16-bit big-endian value
 *   TPM2_BE32(buf) - extract 32-bit big-endian value
 */
static uint16_t dtpm_get_le16(const uint8_t *buf)
{
    return (uint16_t)(((uint16_t)buf[1] << 8) | buf[0]);
}

static uint32_t dtpm_get_le32(const uint8_t *buf)
{
    return ((uint32_t)buf[3] << 24) | ((uint32_t)buf[2] << 16) |
           ((uint32_t)buf[1] << 8) | (uint32_t)buf[0];
}
#endif

static void dtpm_put_be16(uint8_t *buf, uint16_t val)
{
    buf[0] = (uint8_t)(val >> 8);
    buf[1] = (uint8_t)(val & 0xFFU);
}

static void dtpm_put_be32(uint8_t *buf, uint32_t val)
{
    buf[0] = (uint8_t)(val >> 24);
    buf[1] = (uint8_t)((val >> 16) & 0xFFU);
    buf[2] = (uint8_t)((val >> 8) & 0xFFU);
    buf[3] = (uint8_t)(val & 0xFFU);
}

#if defined(CFG_TEGRA_DTPM_REPLAY_EVENT_LOG)
static bool dtpm_log_has(size_t log_size, size_t offset, size_t len)
{
    return offset <= log_size && len <= log_size - offset;
}
#endif

/* Build TPM2 command header */
static void tpm2_build_header(uint8_t *buf, uint16_t tag, uint32_t size, uint32_t code)
{
    dtpm_put_be16(buf + TPM2_HDR_TAG_OFFSET, tag);
    dtpm_put_be32(buf + TPM2_HDR_SIZE_OFFSET, size);
    dtpm_put_be32(buf + TPM2_HDR_CODE_OFFSET, code);
}

/**
 * @brief Check if SPI instance is in the allowed whitelist
 *
 * SECURITY: Validates that the requested SPI instance is authorized
 * for DTPM access. Prevents unauthorized peripheral access.
 *
 * @param[in] spi_instance  SPI instance number to validate
 * @return true if allowed, false otherwise
 */
static bool dtpm_spi_instance_allowed(uint32_t spi_instance)
{
    static const uint32_t allowed[] = DTPM_ALLOWED_SPI_INSTANCES;
    size_t i;

    for (i = 0; i < ARRAY_SIZE(allowed); i++) {
        if (spi_instance == allowed[i]) {
            return true;
        }
    }

    dtpm_audit_log(DTPM_AUDIT_SPI_REJECTED, spi_instance, 0);
    return false;
}

/**
 * @brief Check if chip select is in the allowed whitelist
 *
 * SECURITY: Validates that the requested chip select is authorized
 * for DTPM access.
 *
 * @param[in] chip_select  Chip select number to validate
 * @return true if allowed, false otherwise
 */
static bool dtpm_chip_select_allowed(uint32_t chip_select)
{
    static const uint32_t allowed[] = DTPM_ALLOWED_CHIP_SELECTS;
    size_t i;

    for (i = 0; i < ARRAY_SIZE(allowed); i++) {
        if (chip_select == allowed[i]) {
            return true;
        }
    }

    dtpm_audit_log(DTPM_AUDIT_CS_REJECTED, chip_select, 0);
    return false;
}

/**
 * @brief Check if TPM vendor ID is in the supported list
 *
 * SECURITY: Verifies the TPM vendor ID against known/tested vendors.
 * Unknown vendors trigger a warning but initialization continues.
 *
 * @param[in] vendor_id  TPM vendor ID from device
 * @return true if known vendor, false if unknown (warning only)
 */
static bool dtpm_vendor_supported(uint16_t vendor_id)
{
    size_t i;

    for (i = 0; i < ARRAY_SIZE(dtpm_supported_vids); i++) {
        if (vendor_id == dtpm_supported_vids[i]) {
            return true;
        }
    }

    dtpm_audit_log(DTPM_AUDIT_UNKNOWN_VENDOR, vendor_id, 0);
    return false;
}

/*
 * ============================================================================
 * Boot-time Device Tree Cache
 * ============================================================================
 *
 * The FF-A manifest DT is released by release_manifest_dt() at boot_final().
 * Since PTA commands run after boot finalization, get_secure_dt() returns NULL
 * at runtime. We parse and cache TPM DT properties during driver_init() when
 * the manifest DT is still available.
 */
static struct {
    bool parsed;            /* true after boot-time parse attempt */
    bool dt_available;      /* true if an FDT was accessible at parse time */
    bool tpm_node_found;    /* true if a discrete TPM node exists in DT */
    uint32_t chip_select;
    uint32_t spi_max_frequency;
    uint64_t spi_base;
    uint64_t spi_size;
} dtpm_dt_cache;

static int dtpm_dt_find_tpm_node(void *fdt)
{
    int node;

    node = fdt_node_offset_by_compatible(fdt, -1, "tcg,tpm_tis-spi");
    if (node >= 0)
        return node;

    node = fdt_node_offset_by_compatible(fdt, -1, "nvidia,discrete-tpm");
    if (node >= 0)
        return node;

    node = fdt_node_offset_by_compatible(fdt, -1, "infineon,slb9672");
    return node;
}

static TEE_Result dtpm_cache_dt_properties(void)
{
    void *fdt;
    int node, parent, len;
    const fdt32_t *prop;

    dtpm_dt_cache.parsed = true;

    fdt = get_secure_dt();
    if (!fdt)
        fdt = get_embedded_dt();
    if (!fdt) {
        IMSG("DTPM: No DT available at boot — cannot cache dTPM configuration");
        dtpm_dt_cache.dt_available = false;
        return TEE_SUCCESS;
    }

    dtpm_dt_cache.dt_available = true;

    node = dtpm_dt_find_tpm_node(fdt);
    if (node < 0) {
        IMSG("DTPM: No discrete TPM node in DT");
        return TEE_SUCCESS;
    }

    if (!(fdt_get_status(fdt, node) & DT_STATUS_OK_SEC)) {
        IMSG("DTPM: TPM node disabled in DT (secure-status)");
        return TEE_SUCCESS;
    }

    dtpm_dt_cache.tpm_node_found = true;

    /* Chip select from TPM node's reg property */
    prop = fdt_getprop(fdt, node, "reg", &len);
    if (prop && len >= (int)sizeof(fdt32_t))
        dtpm_dt_cache.chip_select = fdt32_to_cpu(prop[0]);

    /* SPI bus frequency limit from TPM node */
    prop = fdt_getprop(fdt, node, "spi-max-frequency", &len);
    if (!prop || len < (int)sizeof(fdt32_t)) {
        EMSG("DTPM: TPM node missing/invalid 'spi-max-frequency' property");
        dtpm_dt_cache.tpm_node_found = false;
        return TEE_SUCCESS;
    }

    dtpm_dt_cache.spi_max_frequency = fdt32_to_cpu(prop[0]);
    if (dtpm_dt_cache.spi_max_frequency == 0U ||
        dtpm_dt_cache.spi_max_frequency > DTPM_SPI_MAX_FREQUENCY_HZ) {
        EMSG("DTPM: invalid spi-max-frequency %u Hz",
             dtpm_dt_cache.spi_max_frequency);
        dtpm_dt_cache.tpm_node_found = false;
        return TEE_SUCCESS;
    }

    /* Parent SPI controller base and size */
    parent = fdt_parent_offset(fdt, node);
    if (parent < 0) {
        EMSG("DTPM: Cannot find parent SPI controller in DT");
        dtpm_dt_cache.tpm_node_found = false;
        return TEE_SUCCESS;
    }

    if (!(fdt_get_status(fdt, parent) & DT_STATUS_OK_SEC)) {
        IMSG("DTPM: SPI controller disabled in DT (secure-status)");
        dtpm_dt_cache.tpm_node_found = false;
        return TEE_SUCCESS;
    }

    prop = fdt_getprop(fdt, parent, "reg", &len);
    if (prop && len >= (int)(4U * sizeof(fdt32_t))) {
        dtpm_dt_cache.spi_base = ((uint64_t)fdt32_to_cpu(prop[0]) << 32) |
                                  (uint64_t)fdt32_to_cpu(prop[1]);
        dtpm_dt_cache.spi_size = ((uint64_t)fdt32_to_cpu(prop[2]) << 32) |
                                  (uint64_t)fdt32_to_cpu(prop[3]);
    } else if (prop && len >= (int)(2U * sizeof(fdt32_t))) {
        dtpm_dt_cache.spi_base = (uint64_t)fdt32_to_cpu(prop[0]);
        dtpm_dt_cache.spi_size = (uint64_t)fdt32_to_cpu(prop[1]);
    } else {
        EMSG("DTPM: SPI controller missing/invalid 'reg' property");
        dtpm_dt_cache.tpm_node_found = false;
        return TEE_SUCCESS;
    }

    return TEE_SUCCESS;
}
driver_init(dtpm_cache_dt_properties);

static TEE_Result dtpm_prepare_spi_controller(uint32_t spi_instance,
                                              uint32_t spi_clock_hz)
{
    uint32_t clk_id = 0;
    uint32_t reset_id = 0;
    int64_t rate_set = 0;
    int err = 0;
    int rollback_err = 0;
    bool clk_enabled = false;

    if (spi_instance == 1U) {
        clk_id = TEGRA264_CLK_SPI1;
        reset_id = TEGRA264_RESET_SPI1;
    } else {
        return TEE_ERROR_ACCESS_DENIED;
    }

    DMSG("DTPM: prepare SPI%u via BPMP (clk=%u reset=%u rate=%u Hz)",
         spi_instance, clk_id, reset_id, spi_clock_hz);

    err = tz_bpmp_reset_assert(reset_id);
    if (err != 0) {
        EMSG("DTPM: BPMP assert SPI%u reset failed: %d",
             spi_instance, err);
        return TEE_ERROR_GENERIC;
    }

    err = tz_bpmp_clk_set_rate(clk_id, (int64_t)spi_clock_hz, &rate_set);
    if (err != 0) {
        EMSG("DTPM: BPMP set SPI%u clock rate failed: %d",
             spi_instance, err);
        goto cleanup_safe_state;
    }
    if (rate_set <= 0 || rate_set > DTPM_SPI_MAX_FREQUENCY_HZ) {
        EMSG("DTPM: BPMP set invalid SPI%u clock rate %" PRId64
             " Hz (requested=%u max=%u)",
             spi_instance, rate_set, spi_clock_hz,
             DTPM_SPI_MAX_FREQUENCY_HZ);
        goto cleanup_safe_state;
    }

    err = tz_bpmp_clk_enable(clk_id);
    if (err != 0) {
        EMSG("DTPM: BPMP enable SPI%u clock failed: %d",
             spi_instance, err);
        goto cleanup_safe_state;
    }
    clk_enabled = true;

    err = tz_bpmp_reset_deassert(reset_id);
    if (err != 0) {
        EMSG("DTPM: BPMP deassert SPI%u reset failed: %d",
             spi_instance, err);
        goto cleanup_safe_state;
    }

    IMSG("DTPM: SPI%u BPMP clock/reset preparation done (rate=%" PRId64 " Hz)",
         spi_instance, rate_set);
    return TEE_SUCCESS;

cleanup_safe_state:
    rollback_err = tz_bpmp_reset_assert(reset_id);
    if (rollback_err != 0)
        EMSG("DTPM: BPMP assert SPI%u reset rollback failed: %d",
             spi_instance, rollback_err);

    if (clk_enabled) {
        rollback_err = tz_bpmp_clk_disable(clk_id);
        if (rollback_err != 0)
            EMSG("DTPM: BPMP disable SPI%u clock rollback failed: %d",
                 spi_instance, rollback_err);
    }

    return TEE_ERROR_GENERIC;
}

/**
 * @brief Validate DTPM configuration against cached Device Tree properties
 *
 * SECURITY: DT validation to ensure:
 * - TPM node exists with correct compatible string
 * - Chip select matches expected value
 * - Parent SPI controller base address and size match expected values
 * - TPM SPI frequency is present and within the PTA sanity limit
 *
 * Note: SPI clock/reset setup is performed by this PTA through BPMP immediately
 * before touching the controller. The BPMP clock request uses the
 * spi-max-frequency value cached from the OP-TEE DTS during driver_init().
 *
 * Uses boot-time cached DT data since the manifest DT is released
 * after boot finalization.
 */
static bool dtpm_validate_dt(uint32_t spi_instance, uint32_t chip_select,
                             uint64_t expected_base, uint32_t expected_size)
{
    (void)spi_instance;

    if (!dtpm_dt_cache.parsed) {
        EMSG("DTPM: DT cache not initialized (boot ordering issue)");
        return false;
    }

    if (!dtpm_dt_cache.dt_available) {
        EMSG("DTPM: No DT was available at boot — cannot confirm hardware presence");
        return false;
    }

    if (!dtpm_dt_cache.tpm_node_found) {
        EMSG("DTPM: No discrete TPM node found in DT — hardware not configured");
        return false;
    }

    if (dtpm_dt_cache.chip_select != chip_select) {
        EMSG("SECURITY: DT chip select mismatch (dt=%u expected=%u)",
             dtpm_dt_cache.chip_select, chip_select);
        return false;
    }

    if (dtpm_dt_cache.spi_base != expected_base) {
        EMSG("SECURITY: SPI controller base mismatch (dt=0x%llx expected=0x%llx)",
             (unsigned long long)dtpm_dt_cache.spi_base,
             (unsigned long long)expected_base);
        return false;
    }

    if (dtpm_dt_cache.spi_size < expected_size) {
        EMSG("SECURITY: SPI controller size too small (dt=0x%llx expected=0x%x)",
             (unsigned long long)dtpm_dt_cache.spi_size, expected_size);
        return false;
    }

    IMSG("DTPM: DT validation passed (base=0x%llx cs=%u freq=%u Hz)",
         (unsigned long long)dtpm_dt_cache.spi_base,
         dtpm_dt_cache.chip_select, dtpm_dt_cache.spi_max_frequency);

    return true;
}

/**
 * @brief Check if DTPM hardware is available on this platform
 *
 * SECURITY: Must be called before attempting to access DTPM hardware
 * to prevent page faults on platforms without discrete TPM.
 *
 * Uses boot-time cached DT data.
 *
 * @return true if DTPM hardware is available, false otherwise
 */
static bool __maybe_unused dtpm_hw_available(void)
{
    if (!dtpm_dt_cache.parsed) {
        EMSG("DTPM: DT cache not initialized");
        return false;
    }

    if (!dtpm_dt_cache.dt_available) {
        DMSG("DTPM: No DT was available — cannot confirm hardware");
        return false;
    }

    return dtpm_dt_cache.tpm_node_found;
}

/**
 * @brief Initialize the discrete TPM
 *
 * SECURITY: Multi-layer validation before hardware access:
 * 1. SPI instance whitelist check
 * 2. Chip select whitelist check
 * 3. Device Tree node validation (compatible, reg, freq, parent base/size)
 * 4. TPM vendor ID verification after initialization
 *
 * This prevents unauthorized peripheral access and ensures the TPM
 * is accessed through the correct hardware path.
 */
static TEE_Result dtpm_init(uint32_t spi_instance, uint32_t chip_select)
{
    TEE_Result res;
    struct tpm_tis_spi_config config;
    uint64_t expected_base;
    uint32_t expected_size;
    bool replay_event_log = false;

    IMSG("DTPM init: SPI instance=%u CS=%u", spi_instance, chip_select);

    /*
     * SECURITY LAYER 1: Validate SPI instance against whitelist
     */
    if (!dtpm_spi_instance_allowed(spi_instance)) {
        EMSG("SECURITY: Rejected SPI instance %u (not whitelisted)",
             spi_instance);
        return TEE_ERROR_ACCESS_DENIED;
    }

    /*
     * SECURITY LAYER 2: Validate chip select against whitelist
     */
    if (!dtpm_chip_select_allowed(chip_select)) {
        EMSG("SECURITY: Rejected chip select %u (not whitelisted)",
             chip_select);
        return TEE_ERROR_ACCESS_DENIED;
    }

    /*
     * SECURITY LAYER 3: Determine expected SPI controller configuration.
     * Clock/reset IDs are selected from the same SPI instance below in
     * dtpm_prepare_spi_controller().
     */
    if (spi_instance == 1U) {
        expected_base = TEGRA_T264_SPI1_BASE;
        expected_size = TEGRA_T264_SPI1_SIZE;
    } else {
        /* Should not reach here due to whitelist check, but be defensive */
        EMSG("SECURITY: Unknown SPI instance %u", spi_instance);
        return TEE_ERROR_ACCESS_DENIED;
    }

    /*
     * SECURITY LAYER 4: Validate Device Tree configuration
     * This ensures:
     * - A DT was accessible at boot and contains a discrete TPM node
     * - Chip select matches expected value
     * - Parent SPI controller base address and size match expected values
     *
     * The DT spi-max-frequency property is cached during driver_init() and used
     * as the BPMP SPI clock request rate.
     *
     * If no DT was available at boot (e.g., manifest DT released early on
     * FF-A platforms), validation fails to prevent MMIO faults on platforms
     * without the SPI controller mapped.
     */
    if (!dtpm_validate_dt(spi_instance, chip_select,
                          expected_base, expected_size)) {
        EMSG("DTPM: DT validation failed - hardware not available");
        return TEE_ERROR_NOT_SUPPORTED;
    }

    res = dtpm_prepare_spi_controller(spi_instance,
                                      dtpm_dt_cache.spi_max_frequency);
    if (res != TEE_SUCCESS)
        return res;

    /* Configure TPM TIS SPI interface */
    config.spi_base_addr = expected_base;
    config.spi_instance = spi_instance;
    config.chip_select = chip_select;
    config.locality = DTPM_DEFAULT_LOCALITY;

    /* Initialize TPM TIS SPI interface */
    res = tpm_tis_spi_init(&config, &dtpm_state.tpm_handle);
    if (res != TEE_SUCCESS) {
        EMSG("DTPM: tpm_tis_spi_init failed: 0x%x", res);
        return res;
    }
    IMSG("DTPM: SPI init OK");

    /*
     * Send TPM2_Startup(TPM_SU_CLEAR) to transition the TPM from
     * _TPM_Init state to operational.  The TCG spec requires this
     * before any other TPM2 command (GetCapability, SelfTest, etc.).
     *
     * Acceptable responses:
     *   TPM2_RC_SUCCESS    – startup succeeded (normal after power-on)
     *   TPM2_RC_INITIALIZE – startup was already performed by earlier
     *                        firmware (bootloader, previous PTA call)
     *
     * Any other response is treated as a fatal init failure.
     */
    {
        uint8_t startup_cmd[TPM2_CMD_STARTUP_SIZE];
        uint8_t startup_rsp[TPM2_HDR_SIZE];
        uint32_t rsp_len = sizeof(startup_rsp);
        uint32_t rc;

        tpm2_build_header(startup_cmd, TPM2_ST_NO_SESSIONS,
                          TPM2_CMD_STARTUP_SIZE, TPM2_CC_STARTUP);
        /* startupType = TPM_SU_CLEAR (big-endian 0x0000) */
        startup_cmd[TPM2_HDR_SIZE]     = (uint8_t)(TPM2_SU_CLEAR >> 8);
        startup_cmd[TPM2_HDR_SIZE + 1] = (uint8_t)(TPM2_SU_CLEAR & 0xFFU);

        IMSG("DTPM: Sending TPM2_Startup(SU_CLEAR)");
        res = tpm_tis_spi_transmit(&dtpm_state.tpm_handle,
                                   startup_cmd, TPM2_CMD_STARTUP_SIZE,
                                   startup_rsp, &rsp_len);
        if (res != TEE_SUCCESS) {
            EMSG("DTPM: TPM2_Startup transmit failed: 0x%x", res);
            tpm_tis_spi_close(&dtpm_state.tpm_handle);
            return res;
        }

        rc = TPM2_BE32(startup_rsp + TPM2_HDR_CODE_OFFSET);
        if (rc == TPM2_RC_SUCCESS) {
            IMSG("DTPM: TPM2_Startup succeeded");
            replay_event_log = true;
            dtpm_state.event_log_processed = false;
        } else if (rc == TPM2_RC_INITIALIZE) {
            IMSG("DTPM: TPM already started (rc=0x%x), continuing", rc);
        } else {
            EMSG("DTPM: TPM2_Startup failed: rc=0x%08x", rc);
            tpm_tis_spi_close(&dtpm_state.tpm_handle);
            return TEE_ERROR_COMMUNICATION;
        }
    }

    dtpm_state.initialized = true;
    dtpm_state.command_count = 0;

    if (!dtpm_vendor_supported(dtpm_state.tpm_handle.vendor_id))
        IMSG("DTPM: unrecognized vendor 0x%04x, proceeding",
             dtpm_state.tpm_handle.vendor_id);

#if defined(CFG_TEGRA_DTPM_REPLAY_EVENT_LOG)
    if (replay_event_log) {
        res = dtpm_process_tpm_event_log();
        if (res != TEE_SUCCESS) {
            EMSG("DTPM: TPM event log replay failed: 0x%x", res);
            dtpm_audit_log(DTPM_AUDIT_INIT_FAILED, res, spi_instance);
            tpm_tis_spi_close(&dtpm_state.tpm_handle);
            dtpm_state.initialized = false;
            memset(&dtpm_state.tpm_handle, 0, sizeof(dtpm_state.tpm_handle));
            return res;
        }
    } else {
        IMSG("DTPM: skip TPM event log replay for already-started TPM");
    }
#else
    (void)replay_event_log;
    IMSG("DTPM: TPM event log replay disabled");
#endif

    /* Audit log success */
    dtpm_audit_log(DTPM_AUDIT_INIT_SUCCESS,
                   dtpm_state.tpm_handle.vendor_id,
                   dtpm_state.tpm_handle.device_id);

    IMSG("DTPM PTA v%u.%u.%u initialized: VID=0x%04x DID=0x%04x RID=0x%02x",
         DTPM_PTA_VERSION_MAJOR, DTPM_PTA_VERSION_MINOR, DTPM_PTA_VERSION_PATCH,
         dtpm_state.tpm_handle.vendor_id,
         dtpm_state.tpm_handle.device_id,
         dtpm_state.tpm_handle.revision_id);

    return TEE_SUCCESS;
}

/**
 * @brief Shutdown the discrete TPM
 */
static TEE_Result dtpm_shutdown(void)
{
    TEE_Result res;

    if (!dtpm_state.initialized) {
        dtpm_state.event_log_processed = false;
        return TEE_SUCCESS;
    }

    /* Audit log shutdown before clearing state */
    dtpm_audit_log(DTPM_AUDIT_SHUTDOWN, dtpm_state.command_count, 0);

    res = tpm_tis_spi_close(&dtpm_state.tpm_handle);

    dtpm_state.initialized = false;
    dtpm_state.event_log_processed = false;
    memset(&dtpm_state.tpm_handle, 0, sizeof(dtpm_state.tpm_handle));

    return res;
}

/**
 * @brief Submit TPM command and receive response
 *
 * SECURITY: Core TPM command processing function.
 * - Validates command buffer and size
 * - Serialized processing via mutex (one command at a time, no queue)
 * - Caller must hold dtpm_mutex before calling
 * - Implements timeout handling in underlying SPI layer
 */
static TEE_Result dtpm_submit_command(const uint8_t *cmd_buf, uint32_t cmd_size,
                                      uint8_t *rsp_buf, uint32_t *rsp_size)
{
    TEE_Result res;
    uint32_t expected_size;

    /* SECURITY: Validate parameters */
    if (!cmd_buf || !rsp_buf || !rsp_size) {
        EMSG("NULL parameter");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* SECURITY: Validate command size (minimum is TPM2 header size) */
    if (cmd_size < TPM2_HDR_SIZE || cmd_size > DTPM_MAX_COMMAND_SIZE) {
        EMSG("Invalid command size: %u", cmd_size);
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* SECURITY: Verify command size matches header */
    expected_size = TPM2_BE32(cmd_buf + TPM2_HDR_SIZE_OFFSET);
    if (expected_size != cmd_size) {
        EMSG("Command size mismatch: header=%u param=%u", expected_size, cmd_size);
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* SECURITY: Validate response buffer size (minimum is TPM2 header size) */
    if (*rsp_size < TPM2_HDR_SIZE || *rsp_size > DTPM_MAX_RESPONSE_SIZE) {
        EMSG("Invalid response buffer size: %u", *rsp_size);
        return TEE_ERROR_BAD_PARAMETERS;
    }

    DMSG("DTPM submit: cmd=0x%08x size=%u",
         TPM2_BE32(cmd_buf + TPM2_HDR_CODE_OFFSET), cmd_size);

    /* Submit command to TPM */
    res = tpm_tis_spi_transmit(&dtpm_state.tpm_handle,
                               cmd_buf, cmd_size,
                               rsp_buf, rsp_size);

    if (res == TEE_SUCCESS) {
        dtpm_state.command_count++;
        /* Audit log command (debug level) */
        dtpm_audit_log(DTPM_AUDIT_CMD_SUBMITTED,
                       TPM2_BE32(cmd_buf + TPM2_HDR_CODE_OFFSET),
                       dtpm_state.command_count);
        DMSG("DTPM response: rc=0x%08x size=%u",
             TPM2_BE32(rsp_buf + TPM2_HDR_CODE_OFFSET), *rsp_size);
    } else {
        EMSG("DTPM command failed: 0x%x", res);
    }

    return res;
}

#if defined(CFG_TEGRA_DTPM_REPLAY_EVENT_LOG)
static bool dtpm_event_log_alg_digest_size(const struct dtpm_event_log_ctx *ctx,
                                           uint16_t alg_id,
                                           uint16_t *digest_size)
{
    size_t i;

    for (i = 0; i < ctx->alg_count; i++) {
        if (ctx->algs[i].id == alg_id) {
            *digest_size = ctx->algs[i].digest_size;
            return true;
        }
    }

    return false;
}

static TEE_Result dtpm_parse_tpm_event_log_header(const uint8_t *log,
                                                  size_t log_size,
                                                  struct dtpm_event_log_ctx *ctx,
                                                  size_t *offset)
{
    const uint8_t *event;
    size_t event_size;
    size_t algs_size;
    size_t vendor_info_offset;
    size_t expected_event_size;
    uint32_t pcr_index;
    uint32_t event_type;
    uint32_t alg_count;
    uint8_t vendor_info_size;
    size_t i;

    if (!dtpm_log_has(log_size, 0, DTPM_TCG_PCR_EVENT_HDR_SIZE)) {
        EMSG("DTPM: TPM event log header is truncated");
        return TEE_ERROR_BAD_FORMAT;
    }

    pcr_index = dtpm_get_le32(log);
    event_type = dtpm_get_le32(log + sizeof(uint32_t));
    if (pcr_index != 0U || event_type != DTPM_TCG_EV_NO_ACTION) {
        EMSG("DTPM: invalid TPM event log Spec ID header");
        return TEE_ERROR_BAD_FORMAT;
    }

    for (i = 0; i < DTPM_TCG_HEADER_DIGEST_SIZE; i++) {
        if (log[2U * sizeof(uint32_t) + i] != 0U) {
            EMSG("DTPM: invalid TPM event log Spec ID digest");
            return TEE_ERROR_BAD_FORMAT;
        }
    }

    event_size = dtpm_get_le32(log + 2U * sizeof(uint32_t) +
                               DTPM_TCG_HEADER_DIGEST_SIZE);
    if (!dtpm_log_has(log_size, DTPM_TCG_PCR_EVENT_HDR_SIZE, event_size)) {
        EMSG("DTPM: TPM event log Spec ID event is truncated");
        return TEE_ERROR_BAD_FORMAT;
    }

    if (event_size < DTPM_TCG_SPEC_ID_FIXED_SIZE + sizeof(uint8_t)) {
        EMSG("DTPM: TPM event log Spec ID event is too small");
        return TEE_ERROR_BAD_FORMAT;
    }

    event = log + DTPM_TCG_PCR_EVENT_HDR_SIZE;
    if (memcmp(event, DTPM_TCG_SPEC_ID_SIGNATURE,
               DTPM_TCG_SPEC_ID_SIGNATURE_SIZE) != 0) {
        EMSG("DTPM: unsupported TPM event log Spec ID signature");
        return TEE_ERROR_BAD_FORMAT;
    }

    alg_count = dtpm_get_le32(event + 24U);
    if (alg_count == 0U || alg_count > DTPM_EVENT_LOG_MAX_ALGS) {
        EMSG("DTPM: unsupported TPM event log algorithm count %u",
             alg_count);
        return TEE_ERROR_BAD_FORMAT;
    }

    algs_size = alg_count * DTPM_TCG_SPEC_ID_ALG_SIZE;
    vendor_info_offset = DTPM_TCG_SPEC_ID_FIXED_SIZE + algs_size;
    if (!dtpm_log_has(event_size, vendor_info_offset, sizeof(uint8_t))) {
        EMSG("DTPM: TPM event log algorithm table is truncated");
        return TEE_ERROR_BAD_FORMAT;
    }

    memset(ctx, 0, sizeof(*ctx));
    ctx->alg_count = alg_count;
    for (i = 0; i < alg_count; i++) {
        size_t alg_offset = DTPM_TCG_SPEC_ID_FIXED_SIZE +
                            i * DTPM_TCG_SPEC_ID_ALG_SIZE;

        ctx->algs[i].id = dtpm_get_le16(event + alg_offset);
        ctx->algs[i].digest_size = dtpm_get_le16(event + alg_offset +
                                                 sizeof(uint16_t));
        if (ctx->algs[i].digest_size == 0U ||
            ctx->algs[i].digest_size > DTPM_EVENT_LOG_MAX_DIGEST_SIZE) {
            EMSG("DTPM: unsupported digest size %u for alg 0x%04x",
                 ctx->algs[i].digest_size, ctx->algs[i].id);
            return TEE_ERROR_BAD_FORMAT;
        }
    }

    vendor_info_size = event[vendor_info_offset];
    expected_event_size = DTPM_TCG_SPEC_ID_FIXED_SIZE + algs_size +
                          sizeof(vendor_info_size) + vendor_info_size;
    if (expected_event_size != event_size) {
        EMSG("DTPM: TPM event log Spec ID size mismatch");
        return TEE_ERROR_BAD_FORMAT;
    }

    *offset = DTPM_TCG_PCR_EVENT_HDR_SIZE + event_size;
    return TEE_SUCCESS;
}

static TEE_Result dtpm_replay_tpm_event_log_entry(const uint8_t *log,
                                                  size_t log_size,
                                                  const struct dtpm_event_log_ctx *ctx,
                                                  size_t *offset)
{
    uint8_t cmd[DTPM_MAX_COMMAND_SIZE];
    uint8_t rsp[DTPM_PCR_EXTEND_RSP_SIZE];
    uint32_t rsp_size = sizeof(rsp);
    size_t off = *offset;
    size_t cmd_len;
    size_t digest_count_offset;
    uint32_t pcr_index;
    uint32_t digest_count;
    uint32_t replay_digest_count = 0;
    uint32_t event_size;
    TEE_Result res;
    uint32_t rc;
    size_t i;

    if (!dtpm_log_has(log_size, off, 3U * sizeof(uint32_t))) {
        EMSG("DTPM: TPM event log entry header is truncated");
        return TEE_ERROR_BAD_FORMAT;
    }

    pcr_index = dtpm_get_le32(log + off);
    off += sizeof(uint32_t);
    off += sizeof(uint32_t); /* eventType */
    digest_count = dtpm_get_le32(log + off);
    off += sizeof(uint32_t);

    if (pcr_index >= TPM2_MAX_PCRS) {
        EMSG("DTPM: invalid PCR index %u in TPM event log", pcr_index);
        return TEE_ERROR_BAD_FORMAT;
    }

    if (digest_count == 0U || digest_count > ctx->alg_count ||
        digest_count > DTPM_EVENT_LOG_MAX_ALGS) {
        EMSG("DTPM: unsupported digest count %u in TPM event log",
             digest_count);
        return TEE_ERROR_BAD_FORMAT;
    }

    memset(cmd, 0, sizeof(cmd));
    cmd_len = TPM2_HDR_SIZE;
    dtpm_put_be32(cmd + cmd_len, pcr_index);
    cmd_len += sizeof(uint32_t);
    dtpm_put_be32(cmd + cmd_len, DTPM_PCR_EXTEND_AUTH_SIZE);
    cmd_len += sizeof(uint32_t);
    dtpm_put_be32(cmd + cmd_len, DTPM_TPM_RS_PW);
    cmd_len += sizeof(uint32_t);
    dtpm_put_be16(cmd + cmd_len, 0U); /* nonce size */
    cmd_len += sizeof(uint16_t);
    cmd[cmd_len++] = 0U; /* session attributes */
    dtpm_put_be16(cmd + cmd_len, 0U); /* hmac size */
    cmd_len += sizeof(uint16_t);
    digest_count_offset = cmd_len;
    dtpm_put_be32(cmd + cmd_len, 0U);
    cmd_len += sizeof(uint32_t);

    for (i = 0; i < digest_count; i++) {
        uint16_t alg_id;
        uint16_t digest_size;

        if (!dtpm_log_has(log_size, off, sizeof(uint16_t))) {
            EMSG("DTPM: TPM event log digest algorithm is truncated");
            return TEE_ERROR_BAD_FORMAT;
        }

        alg_id = dtpm_get_le16(log + off);
        off += sizeof(uint16_t);
        if (!dtpm_event_log_alg_digest_size(ctx, alg_id, &digest_size)) {
            EMSG("DTPM: TPM event log references unknown alg 0x%04x",
                 alg_id);
            return TEE_ERROR_BAD_FORMAT;
        }

        if (!dtpm_log_has(log_size, off, digest_size)) {
            EMSG("DTPM: TPM event log digest is truncated");
            return TEE_ERROR_BAD_FORMAT;
        }

        /*
         * Only the SHA256 PCR bank is replayed into the dTPM. Digests for
         * other algorithms are skipped (off is still advanced past them
         * below). If the dTPM has additional active PCR banks, those banks
         * will not match the Linux-visible event log.
         */
        if (alg_id == TPM2_ALG_SHA256) {
            if (digest_size != TPM2_SHA256_DIGEST_SIZE) {
                EMSG("DTPM: invalid SHA256 digest size %u", digest_size);
                return TEE_ERROR_BAD_FORMAT;
            }

            if (cmd_len > sizeof(cmd) - sizeof(uint16_t) - digest_size) {
                EMSG("DTPM: TPM2_PCR_Extend command is too large");
                return TEE_ERROR_BAD_FORMAT;
            }

            dtpm_put_be16(cmd + cmd_len, alg_id);
            cmd_len += sizeof(uint16_t);
            memcpy(cmd + cmd_len, log + off, digest_size);
            cmd_len += digest_size;
            replay_digest_count++;
        }
        off += digest_size;
    }

    if (replay_digest_count == 0U) {
        EMSG("DTPM: TPM event log entry has no SHA256 digest");
        return TEE_ERROR_BAD_FORMAT;
    }
    dtpm_put_be32(cmd + digest_count_offset, replay_digest_count);

    if (!dtpm_log_has(log_size, off, sizeof(uint32_t))) {
        EMSG("DTPM: TPM event log entry data size is truncated");
        return TEE_ERROR_BAD_FORMAT;
    }

    event_size = dtpm_get_le32(log + off);
    off += sizeof(uint32_t);
    if (!dtpm_log_has(log_size, off, event_size)) {
        EMSG("DTPM: TPM event log entry data is truncated");
        return TEE_ERROR_BAD_FORMAT;
    }
    off += event_size;

    tpm2_build_header(cmd, TPM2_ST_SESSIONS, (uint32_t)cmd_len,
                      TPM2_CC_PCR_EXTEND);
    res = dtpm_submit_command(cmd, (uint32_t)cmd_len, rsp, &rsp_size);
    if (res != TEE_SUCCESS)
        return res;

    if (rsp_size < TPM2_HDR_SIZE) {
        EMSG("DTPM: TPM2_PCR_Extend response is truncated");
        return TEE_ERROR_COMMUNICATION;
    }

    rc = TPM2_BE32(rsp + TPM2_HDR_CODE_OFFSET);
    if (rc != TPM2_RC_SUCCESS) {
        EMSG("DTPM: TPM2_PCR_Extend failed: rc=0x%08x", rc);
        return TEE_ERROR_COMMUNICATION;
    }

    *offset = off;
    return TEE_SUCCESS;
}

static TEE_Result dtpm_replay_tpm_event_log(const uint8_t *log,
                                            size_t log_size)
{
    struct dtpm_event_log_ctx ctx;
    size_t offset = 0;
    uint32_t event_count = 0;
    TEE_Result res;

    res = dtpm_parse_tpm_event_log_header(log, log_size, &ctx, &offset);
    if (res != TEE_SUCCESS)
        return res;

    while (offset < log_size) {
        size_t prev_offset = offset;

        res = dtpm_replay_tpm_event_log_entry(log, log_size, &ctx, &offset);
        if (res != TEE_SUCCESS)
            return res;
        if (offset <= prev_offset)
            return TEE_ERROR_BAD_FORMAT;
        event_count++;
    }

    IMSG("DTPM: replayed %u TPM event log entries", event_count);
    return TEE_SUCCESS;
}

static TEE_Result dtpm_get_tpm_event_log(uint8_t **log_buf, size_t *log_size)
{
    TEE_Result res;
    uint8_t *buf;
    size_t size = 0;

    *log_buf = NULL;
    *log_size = 0;

    res = tpm_get_event_log_size(&size);
    if (res != TEE_SUCCESS)
        return res;

    if (size == 0U)
        return TEE_SUCCESS;

    if (size > DTPM_EVENT_LOG_REPLAY_MAX_SIZE) {
        EMSG("DTPM: TPM event log too large for replay: %zu > %u",
             size, DTPM_EVENT_LOG_REPLAY_MAX_SIZE);
        return TEE_ERROR_EXCESS_DATA;
    }

    buf = malloc(size);
    if (!buf)
        return TEE_ERROR_OUT_OF_MEMORY;

    res = tpm_get_event_log(buf, &size);
    if (res != TEE_SUCCESS) {
        free(buf);
        return res;
    }

    *log_buf = buf;
    *log_size = size;
    return TEE_SUCCESS;
}

static TEE_Result dtpm_process_tpm_event_log(void)
{
    uint8_t *event_log = NULL;
    size_t event_log_size = 0;
    TEE_Result res;

    if (dtpm_state.event_log_processed)
        return TEE_SUCCESS;

    res = dtpm_get_tpm_event_log(&event_log, &event_log_size);
    if (res == TEE_ERROR_NOT_SUPPORTED) {
        DMSG("DTPM: TPM event log support is not enabled");
        return TEE_SUCCESS;
    }
    if (res != TEE_SUCCESS)
        return res;

    if (event_log_size == 0U) {
        IMSG("DTPM: TPM event log is empty. Skipping replay.");
        return TEE_SUCCESS;
    }

    res = dtpm_replay_tpm_event_log(event_log, event_log_size);
    free(event_log);
    if (res == TEE_SUCCESS)
        dtpm_state.event_log_processed = true;

    return res;
}
#endif

/*
 * PTA Command Handlers
 */

/**
 * @brief Handle DTPM_PTA_CMD_INIT
 */
static TEE_Result pta_cmd_init(uint32_t param_types, TEE_Param params[4])
{
    TEE_Result res;
    uint32_t exp_pt;
    uint32_t spi_instance;
    uint32_t chip_select;

    exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_VALUE_INPUT,
                             TEE_PARAM_TYPE_VALUE_OUTPUT,
                             TEE_PARAM_TYPE_NONE,
                             TEE_PARAM_TYPE_NONE);

    if (param_types != exp_pt) {
        EMSG("Bad parameter types");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    mutex_lock(&dtpm_mutex);

    /*
     * Get configuration from parameters or use defaults.
     * UINT32_MAX is used as sentinel value meaning "use default".
     * This allows 0 to be a valid explicit value for both parameters.
     */
    spi_instance = (params[0].value.a == UINT32_MAX) ?
                   DTPM_DEFAULT_SPI_INSTANCE : params[0].value.a;
    chip_select = (params[0].value.b == UINT32_MAX) ?
                  DTPM_DEFAULT_CHIP_SELECT : params[0].value.b;

    /* Close existing instance if any */
    if (dtpm_state.initialized) {
        dtpm_shutdown();
    }

    /* Initialize DTPM */
    res = dtpm_init(spi_instance, chip_select);

    if (res == TEE_SUCCESS) {
        /* Return device info */
        params[1].value.a = dtpm_state.tpm_handle.vendor_id;
        params[1].value.b = dtpm_state.tpm_handle.device_id;
    }

    mutex_unlock(&dtpm_mutex);
    return res;
}

/**
 * @brief Handle DTPM_PTA_CMD_SUBMIT
 */
static TEE_Result pta_cmd_submit(uint32_t param_types, TEE_Param params[4])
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

    mutex_lock(&dtpm_mutex);

    if (!dtpm_state.initialized) {
        EMSG("DTPM not initialized");
        mutex_unlock(&dtpm_mutex);
        return TEE_ERROR_BAD_STATE;
    }

    /* Submit command - use temp variable for size conversion */
    rsp_size = (uint32_t)params[1].memref.size;
    res = dtpm_submit_command(params[0].memref.buffer,
                              (uint32_t)params[0].memref.size,
                              params[1].memref.buffer,
                              &rsp_size);
    params[1].memref.size = rsp_size;

    mutex_unlock(&dtpm_mutex);
    return res;
}

/**
 * @brief Handle DTPM_PTA_CMD_GET_INFO
 */
static TEE_Result pta_cmd_get_info(uint32_t param_types, TEE_Param params[4])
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

    mutex_lock(&dtpm_mutex);

    if (!dtpm_state.initialized) {
        mutex_unlock(&dtpm_mutex);
        return TEE_ERROR_BAD_STATE;
    }

    params[0].value.a = dtpm_state.tpm_handle.vendor_id;
    params[0].value.b = dtpm_state.tpm_handle.device_id;
    params[1].value.a = dtpm_state.tpm_handle.revision_id;
    params[1].value.b = 1;  /* Initialized */

    mutex_unlock(&dtpm_mutex);
    return TEE_SUCCESS;
}

/**
 * @brief Handle DTPM_PTA_CMD_SHUTDOWN
 */
static TEE_Result pta_cmd_shutdown(uint32_t param_types,
                                   TEE_Param params[4] __unused)
{
    TEE_Result res;
    uint32_t exp_pt;

    exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_NONE,
                             TEE_PARAM_TYPE_NONE,
                             TEE_PARAM_TYPE_NONE,
                             TEE_PARAM_TYPE_NONE);

    if (param_types != exp_pt) {
        EMSG("Bad parameter types");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    mutex_lock(&dtpm_mutex);
    res = dtpm_shutdown();
    mutex_unlock(&dtpm_mutex);

    return res;
}

/**
 * @brief Handle DTPM_PTA_CMD_SELF_TEST
 */
static TEE_Result pta_cmd_self_test(uint32_t param_types, TEE_Param params[4])
{
    TEE_Result res;
    uint32_t exp_pt;
    uint8_t cmd_buf[TPM2_CMD_SELFTEST_SIZE];
    uint8_t rsp_buf[20];
    uint32_t rsp_size = sizeof(rsp_buf);
    uint8_t full_test;

    exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_VALUE_INPUT,
                             TEE_PARAM_TYPE_VALUE_OUTPUT,
                             TEE_PARAM_TYPE_NONE,
                             TEE_PARAM_TYPE_NONE);

    if (param_types != exp_pt) {
        EMSG("Bad parameter types");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    mutex_lock(&dtpm_mutex);

    if (!dtpm_state.initialized) {
        EMSG("DTPM not initialized");
        mutex_unlock(&dtpm_mutex);
        return TEE_ERROR_BAD_STATE;
    }

    /* Build TPM2_SelfTest command */
    full_test = (uint8_t)(params[0].value.a & 0x01);
    tpm2_build_header(cmd_buf, TPM2_ST_NO_SESSIONS, TPM2_CMD_SELFTEST_SIZE, TPM2_CC_SELF_TEST);
    cmd_buf[TPM2_HDR_SIZE] = full_test;

    /* Submit command */
    res = dtpm_submit_command(cmd_buf, TPM2_CMD_SELFTEST_SIZE, rsp_buf, &rsp_size);

    if (res == TEE_SUCCESS) {
        /* Extract response code */
        params[1].value.a = TPM2_BE32(rsp_buf + TPM2_HDR_CODE_OFFSET);
    }

    mutex_unlock(&dtpm_mutex);
    return res;
}

/**
 * @brief Handle DTPM_PTA_CMD_GET_RANDOM
 */
static TEE_Result pta_cmd_get_random(uint32_t param_types, TEE_Param params[4])
{
    TEE_Result res;
    uint32_t exp_pt;
    uint8_t cmd_buf[TPM2_CMD_GETRANDOM_SIZE];
    uint8_t rsp_buf[64];
    uint32_t rsp_size = sizeof(rsp_buf);
    uint16_t bytes_requested;
    uint16_t bytes_returned;

    exp_pt = TEE_PARAM_TYPES(TEE_PARAM_TYPE_VALUE_INPUT,
                             TEE_PARAM_TYPE_MEMREF_OUTPUT,
                             TEE_PARAM_TYPE_NONE,
                             TEE_PARAM_TYPE_NONE);

    if (param_types != exp_pt) {
        EMSG("Bad parameter types");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    mutex_lock(&dtpm_mutex);

    if (!dtpm_state.initialized) {
        EMSG("DTPM not initialized");
        mutex_unlock(&dtpm_mutex);
        return TEE_ERROR_BAD_STATE;
    }

    bytes_requested = (uint16_t)(params[0].value.a & 0xFFFF);
    if (bytes_requested > 32) {
        bytes_requested = 32;  /* Limit to 32 bytes per request */
    }

    /* Build TPM2_GetRandom command */
    tpm2_build_header(cmd_buf, TPM2_ST_NO_SESSIONS, TPM2_CMD_GETRANDOM_SIZE, TPM2_CC_GET_RANDOM);
    cmd_buf[TPM2_HDR_SIZE] = (uint8_t)(bytes_requested >> 8);
    cmd_buf[TPM2_HDR_SIZE + 1] = (uint8_t)(bytes_requested & 0xFF);

    /* Submit command */
    res = dtpm_submit_command(cmd_buf, TPM2_CMD_GETRANDOM_SIZE, rsp_buf, &rsp_size);

    if (res == TEE_SUCCESS) {
        uint32_t outer_len;
        uint16_t max_from_outer;
        uint16_t max_from_transport;
        uint16_t max_from_buf;

        /* Validate minimum response length before parsing any fields */
        if (rsp_size < TPM2_RSP_GETRANDOM_MIN_SIZE) {
            EMSG("GetRandom: truncated response (%u < %u)",
                 rsp_size, TPM2_RSP_GETRANDOM_MIN_SIZE);
            mutex_unlock(&dtpm_mutex);
            return TEE_ERROR_COMMUNICATION;
        }

        if (TPM2_BE32(rsp_buf + TPM2_HDR_CODE_OFFSET) != TPM2_RC_SUCCESS) {
            mutex_unlock(&dtpm_mutex);
            return TEE_ERROR_COMMUNICATION;
        }

        /*
         * Cross-validate inner vs outer length.
         *
         * outer_len     = responseSize from TPM2 header (offset 2).
         * bytes_returned = randomBytesSize (inner, offset 10).
         *
         * Valid relationship:
         *   outer_len == TPM2_RSP_GETRANDOM_DATA_OFFSET + bytes_returned
         *
         * We don't hard-fail on mismatch (the TPM may pad), but we
         * never trust inner > outer, inner > transport, or inner > buf.
         */
        outer_len = TPM2_BE32(rsp_buf + TPM2_HDR_SIZE_OFFSET);
        bytes_returned = TPM2_BE16(rsp_buf + TPM2_RSP_GETRANDOM_SIZE_OFFSET);

        max_from_outer = (outer_len > TPM2_RSP_GETRANDOM_DATA_OFFSET)
            ? (uint16_t)(outer_len - TPM2_RSP_GETRANDOM_DATA_OFFSET) : 0U;
        max_from_transport = (uint16_t)(rsp_size - TPM2_RSP_GETRANDOM_DATA_OFFSET);
        max_from_buf = (uint16_t)(sizeof(rsp_buf) - TPM2_RSP_GETRANDOM_DATA_OFFSET);

        if (bytes_returned > max_from_outer)
            bytes_returned = max_from_outer;
        if (bytes_returned > max_from_transport)
            bytes_returned = max_from_transport;
        if (bytes_returned > max_from_buf)
            bytes_returned = max_from_buf;
        if (bytes_returned > params[1].memref.size)
            bytes_returned = (uint16_t)params[1].memref.size;

        memcpy(params[1].memref.buffer, rsp_buf + TPM2_RSP_GETRANDOM_DATA_OFFSET, bytes_returned);
        params[1].memref.size = bytes_returned;
    }

    mutex_unlock(&dtpm_mutex);
    return res;
}

/*
 * PTA Entry Points
 */

/*
 * UUID of the TPM Dispatcher TA — the only TA authorised to open
 * sessions to the DTPM PTA.  Keep in sync with
 * optee/apps/samples/tpm-dispatcher/ta/include/tpm_dispatcher_ta.h.
 */
static const TEE_UUID tpm_dispatcher_ta_uuid = {
    0xbc50d971, 0xd4c9, 0x42c4,
    { 0x82, 0xcb, 0x34, 0x3f, 0xb7, 0xf3, 0x78, 0x96 }
};

static TEE_Result pta_open_session(uint32_t param_types __unused,
                                   TEE_Param params[4] __unused,
                                   void **sess_ctx __unused)
{
    struct ts_session *s = ts_get_calling_session();

    if (!s || !is_user_ta_ctx(s->ctx))
        return TEE_ERROR_ACCESS_DENIED;

    if (memcmp(&s->ctx->uuid, &tpm_dispatcher_ta_uuid,
               sizeof(TEE_UUID)) != 0) {
        EMSG("DTPM PTA: session denied for UUID %pUl", &s->ctx->uuid);
        return TEE_ERROR_ACCESS_DENIED;
    }

    return TEE_SUCCESS;
}

static void pta_close_session(void *sess_ctx __unused)
{
    /* Session cleanup if needed */
    DMSG("DTPM PTA session closed");
}

static TEE_Result pta_invoke_command(void *sess_ctx __unused,
                                     uint32_t cmd_id,
                                     uint32_t param_types,
                                     TEE_Param params[4])
{
    TEE_Result res = TEE_ERROR_NOT_SUPPORTED;
    TEE_Result res2 = TEE_ERROR_GENERIC;
    TEE_Param bparams[TEE_NUM_PARAMS] = { };
    TEE_Param *eparams = NULL;

    res = to_bounce_params(param_types, params, bparams, &eparams);
    if (res)
        return res;

    switch (cmd_id) {
    case DTPM_PTA_CMD_INIT:
        res = pta_cmd_init(param_types, eparams);
        break;

    case DTPM_PTA_CMD_SUBMIT:
        res = pta_cmd_submit(param_types, eparams);
        break;

    case DTPM_PTA_CMD_GET_INFO:
        res = pta_cmd_get_info(param_types, eparams);
        break;

    case DTPM_PTA_CMD_SHUTDOWN:
        res = pta_cmd_shutdown(param_types, eparams);
        break;

    case DTPM_PTA_CMD_SELF_TEST:
        res = pta_cmd_self_test(param_types, eparams);
        break;

    case DTPM_PTA_CMD_GET_RANDOM:
        res = pta_cmd_get_random(param_types, eparams);
        break;

    default:
        EMSG("Unknown command: 0x%x", cmd_id);
        res = TEE_ERROR_NOT_SUPPORTED;
    }

    res2 = from_bounce_params(param_types, params, bparams, eparams);
    if (!res && res2)
        res = res2;

    return res;
}

/*
 * Register the DTPM PTA
 */
pseudo_ta_register(.uuid = DTPM_PTA_UUID,
                   .name = DTPM_PTA_NAME,
                   .flags = PTA_DEFAULT_FLAGS | TA_FLAG_CONCURRENT,
                   .open_session_entry_point = pta_open_session,
                   .close_session_entry_point = pta_close_session,
                   .invoke_command_entry_point = pta_invoke_command);
