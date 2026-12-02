// SPDX-License-Identifier: BSD-2-Clause
/*
 * SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 */

/*
 * SECURITY: TPM TIS SPI Implementation
 * - Implements TCG PC Client Platform TPM Profile (PTP) for SPI
 * - Complete input validation and timeout handling
 * - Follows TPM2 command/response format strictly
 */

#include <io.h>
#include <kernel/delay.h>
#include <kernel/mutex.h>
#include <string.h>
#include <trace.h>
#include <util.h>

#include <tpm_tis_spi.h>

_Static_assert(TPM_MAX_SPI_TRANSFER <= QSPI_FIFO_DEPTH,
               "TPM_MAX_SPI_TRANSFER exceeds SPI FIFO depth");

/* Module identifier for tracing */
#define TIS_TRACE_LEVEL TRACE_DEBUG

/* Mutex for exclusive TPM access */
static struct mutex tpm_tis_mutex = MUTEX_INITIALIZER;

/*
 * SECURITY: Supported TPM vendor IDs
 * Only TPMs from these vendors are allowed to initialize.
 * This whitelist can be extended to support additional vendors.
 */
static const uint16_t tpm_supported_vendors[] = {
	TPM_VID_INFINEON,  /* Infineon Technologies (SLB9672 and others) */
	/* Add additional vendor IDs here as needed:
	 * TPM_VID_STM,      - STMicroelectronics
	 * TPM_VID_NUVOTON,  - Nuvoton Technology
	 * TPM_VID_ATMEL,    - Atmel Corporation
	 */
};

/*
 * Macros to extract fields from TPM command/response buffers
 * TPM uses big-endian byte order
 */
#define TPM_CMD_TAG(buf)        (((uint16_t)(buf)[0] << 8) | (buf)[1])
#define TPM_CMD_SIZE(buf)       (((uint32_t)(buf)[2] << 24) | ((uint32_t)(buf)[3] << 16) | \
                                 ((uint32_t)(buf)[4] << 8) | (buf)[5])
#define TPM_CMD_CODE(buf)       (((uint32_t)(buf)[6] << 24) | ((uint32_t)(buf)[7] << 16) | \
                                 ((uint32_t)(buf)[8] << 8) | (buf)[9])
#define TPM_RSP_CODE(buf)       TPM_CMD_CODE(buf)

/**
 * @brief Build 24-bit SPI address from a 16-bit TIS register address.
 *
 * TCG PC Client PTP Specification, Section 6.4.6 defines the SPI
 * frame as: [cmd_byte] [addr_hi] [addr_mid] [addr_lo] ...
 *
 * The high address byte is always 0xD4 for TPM 2.0 devices (used by
 * the Linux kernel tpm_tis_spi driver, Infineon/Nuvoton/STMicro
 * reference code, and UEFI Tcg2 drivers).  The lower 16 bits carry
 * the locality-qualified TIS register offset produced by macros such
 * as TPM_TIS_STS(locality).
 */
static inline uint32_t tpm_spi_addr(uint32_t tis_addr)
{
    return (0xD40000U | (tis_addr & 0xFFFFU));
}

/**
 * @brief Build SPI command byte
 *
 * Command byte format (matches bootloader tpm_utils.c:78):
 * - Bit 7: Direction (0=write, 1=read)
 * - Bits 6:0: Transfer size - 1
 */
static inline uint8_t tpm_spi_cmd(uint8_t direction, uint8_t size)
{
    return (direction & 0x80U) | ((size - 1U) & 0x7FU);
}

/*
 * ============================================================================
 * TPM TIS Register Access Functions
 * ============================================================================
 *
 * ARCHITECTURE NOTE: Direct QSPI Driver Calls
 *
 * These functions call tegra_spi_transfer_combined() directly instead of
 * using the standard OP-TEE spi_ops interface. This is intentional because:
 *
 * 1. TCG PC Client Platform TPM Profile (PTP) for SPI requires:
 *    - Atomic transfers: command byte + 24-bit address + data must occur
 *      within a single chip-select assertion
 *    - Wait-state handling: TPM may insert 0x00 bytes to request more time
 *    - Protocol-specific framing that generic spi_ops cannot provide
 *
 * 2. The standard spi_ops interface (txrx8/txrx16) is designed for simple
 *    SPI peripherals and would require multiple separate operations that
 *    cannot maintain the atomic CS assertion required by TPM.
 *
 * 3. tegra_spi_transfer_combined() provides the TPM-specific functionality:
 *    - Single function call = single CS assertion cycle
 *    - Handles TPM header construction (0xD4 prefix, direction, size)
 *    - Manages wait-state detection and handling
 *
 * See tegra_driver_spi.c header comment for full architectural explanation.
 */

/**
 * @brief Read a single byte from TPM TIS register
 *
 * Uses tegra_spi_transfer_combined() for atomic TPM SPI protocol compliance.
 */
static TEE_Result tpm_tis_read8(struct tpm_tis_spi_handle *handle,
                                uint32_t tis_addr,
                                uint8_t *value)
{
    TEE_Result res;
    uint32_t addr = tpm_spi_addr(tis_addr);

    res = tegra_spi_transfer_combined(&handle->spi_handle,
                                       value, 1,
                                       TPM_SPI_READ,
                                       addr);
    return res;
}

/**
 * @brief Write a single byte to TPM TIS register
 *
 * Uses tegra_spi_transfer_combined() for atomic TPM SPI protocol compliance.
 */
static TEE_Result tpm_tis_write8(struct tpm_tis_spi_handle *handle,
                                 uint32_t tis_addr,
                                 uint8_t value)
{
    TEE_Result res;
    uint32_t addr = tpm_spi_addr(tis_addr);
    uint8_t data = value;

    res = tegra_spi_transfer_combined(&handle->spi_handle,
                                       &data, 1,
                                       TPM_SPI_WRITE,
                                       addr);
    return res;
}

/**
 * @brief Read 32-bit value from TPM TIS register
 *
 * Uses tegra_spi_transfer_combined() for atomic TPM SPI protocol compliance.
 */
static TEE_Result tpm_tis_read32(struct tpm_tis_spi_handle *handle,
                                 uint32_t tis_addr,
                                 uint32_t *value)
{
    TEE_Result res;
    uint32_t addr = tpm_spi_addr(tis_addr);
    uint8_t buf[4];

    res = tegra_spi_transfer_combined(&handle->spi_handle,
                                       buf, 4,
                                       TPM_SPI_READ,
                                       addr);
    if (res == TEE_SUCCESS) {
        /* TPM registers are little-endian */
        *value = (uint32_t)buf[0] |
                 ((uint32_t)buf[1] << 8) |
                 ((uint32_t)buf[2] << 16) |
                 ((uint32_t)buf[3] << 24);
    }
    return res;
}

/**
 * @brief Read TPM status register (8-bit)
 */
static TEE_Result tpm_tis_read_status(struct tpm_tis_spi_handle *handle,
                                      uint8_t *status)
{
    return tpm_tis_read8(handle, TPM_TIS_STS(handle->locality), status);
}

/**
 * @brief Read TPM status register (32-bit) with validation
 *
 * Reads the full 32-bit STS register (status flags + burstCount + family).
 * Validates reserved read-zero bits in the STS byte only (bits [7:0]),
 * matching the kernel's tpm_tis_status() which checks the 8-bit status
 * against TPM_STS_READ_ZERO (0x23).  The upper 24 bits (burstCount,
 * commandCancel, resetEstablishment, tpmFamily) are not subject to this
 * mask.
 */
static TEE_Result tpm_tis_read_status32(struct tpm_tis_spi_handle *handle,
                                        uint32_t *status)
{
    TEE_Result res;

    res = tpm_tis_read32(handle, TPM_TIS_STS(handle->locality), status);
    if (res != TEE_SUCCESS) {
        return res;
    }

    /* Validate reserved bits in STS byte only (bits [7:0]) */
    if ((*status & TPM_STS_READ_ZERO_MASK) != 0U) {
        EMSG("TPM status has reserved bits set: 0x%08x (sts_byte=0x%02x, mask=0x%02x)",
             *status, (uint8_t)(*status & 0xFFU), TPM_STS_READ_ZERO_MASK);
        return TEE_ERROR_COMMUNICATION;
    }

    return TEE_SUCCESS;
}

/**
 * @brief Get burst count from TPM status register
 *
 * Burst count indicates how many bytes can be transferred in one burst.
 * (matches bootloader get_burst_count() in tpm_utils.c)
 */
static TEE_Result tpm_tis_get_burst_count(struct tpm_tis_spi_handle *handle,
                                          uint16_t *burst_count)
{
    TEE_Result res;
    uint32_t status;
    uint32_t elapsed = 0;

    while (elapsed < TPM_TIS_TIMEOUT_A) {
        res = tpm_tis_read_status32(handle, &status);
        if (res != TEE_SUCCESS) {
            return res;
        }

        *burst_count = (uint16_t)((status >> TPM_STS_BURST_COUNT_SHIFT) & 0xFFFFU);
        if (*burst_count > 0) {
            return TEE_SUCCESS;
        }

        udelay(TPM_TIS_POLL_DELAY);
        elapsed += TPM_TIS_POLL_DELAY;
    }

    EMSG("Timeout waiting for burst count");
    return TEE_ERROR_TIMEOUT;
}

/**
 * @brief Write TPM status register
 */
static TEE_Result tpm_tis_write_status(struct tpm_tis_spi_handle *handle,
                                       uint8_t status)
{
    return tpm_tis_write8(handle, TPM_TIS_STS(handle->locality), status);
}

/**
 * @brief Abort current TPM operation
 *
 * Writing to commandReady causes the current command to be aborted.
 * (matches bootloader tpm_abort() in tpm_utils.c)
 */
static TEE_Result tpm_tis_abort(struct tpm_tis_spi_handle *handle)
{
    return tpm_tis_write_status(handle, TPM_STS_COMMAND_READY);
}

/**
 * @brief Calculate flow-controlled transfer size
 *
 * Determines optimal transfer size based on remaining data and burst count.
 * (matches bootloader tpm_flow_control() in tpm_utils.c)
 *
 * IMPORTANT: Caller must pass the TOTAL data_len, NOT an adjusted value.
 * For writes, this function internally adjusts data_len to exclude the
 * last byte, because the last byte is handled separately by the caller
 * to verify DATA_EXPECT flag state transition.
 *
 * Design rationale (matching bootloader):
 * - Write loop: while (written < len-1) → processes bytes [0, len-2]
 * - This function: data_len -= 1 for writes → remaining = (len-1) - written
 * - Result: 'remaining' correctly reflects bytes left to process in loop
 * - Last byte: handled separately after loop to verify DATA_EXPECT clears
 *
 * @param data_len   Total data length (NOT adjusted by caller)
 * @param transferred Bytes already transferred
 * @param burst_count Current TPM burst count
 * @param is_write   True for write operations (excludes last byte)
 * @return Transfer size for this chunk (capped at TPM_MAX_SPI_TRANSFER)
 */
static uint16_t tpm_flow_control(uint16_t data_len, uint16_t transferred,
                                 uint16_t burst_count, bool is_write)
{
    uint16_t remaining;
    uint16_t new_burst;

    /*
     * For writes, exclude last byte from flow control calculation.
     * The last byte is sent separately by the caller to verify that
     * DATA_EXPECT transitions from 1 to 0, confirming TPM received
     * the complete command. This matches bootloader behavior.
     */
    if (is_write) {
        data_len = data_len - 1U;
    }

    remaining = data_len - transferred;

    if (burst_count < remaining) {
        new_burst = MIN(burst_count, TPM_MAX_SPI_TRANSFER);
    } else {
        new_burst = MIN(remaining, TPM_MAX_SPI_TRANSFER);
    }

    return new_burst;
}

/**
 * @brief Read access register
 */
static TEE_Result tpm_tis_read_access(struct tpm_tis_spi_handle *handle,
                                      uint8_t locality,
                                      uint8_t *access)
{
    return tpm_tis_read8(handle, TPM_TIS_ACCESS(locality), access);
}

/**
 * @brief Write access register
 */
static TEE_Result tpm_tis_write_access(struct tpm_tis_spi_handle *handle,
                                       uint8_t locality,
                                       uint8_t access)
{
    return tpm_tis_write8(handle, TPM_TIS_ACCESS(locality), access);
}

/**
 * @brief Wait for status bit(s) with timeout
 *
 * SECURITY: Uses timeout to prevent infinite loops
 */
static TEE_Result tpm_tis_wait_status(struct tpm_tis_spi_handle *handle,
                                      uint8_t mask,
                                      uint8_t expected,
                                      uint32_t timeout_us)
{
    TEE_Result res;
    uint8_t status;
    uint32_t elapsed = 0;

    while (elapsed < timeout_us) {
        res = tpm_tis_read_status(handle, &status);
        if (res != TEE_SUCCESS) {
            return res;
        }

        if ((status & mask) == expected) {
            return TEE_SUCCESS;
        }

        udelay(TPM_TIS_POLL_DELAY);
        elapsed += TPM_TIS_POLL_DELAY;
    }

    EMSG("TPM status wait timeout: mask=0x%02x expected=0x%02x got=0x%02x",
         mask, expected, status);
    return TEE_ERROR_TIMEOUT;
}

/**
 * @brief Read a single chunk from TPM FIFO (internal helper)
 *
 * Uses tegra_spi_transfer_combined() for atomic TPM SPI protocol compliance.
 * Chunk size limited to TPM_MAX_SPI_TRANSFER per TCG specification.
 */
static TEE_Result tpm_tis_read_fifo_chunk(struct tpm_tis_spi_handle *handle,
                                          uint8_t *buf,
                                          uint32_t len)
{
    uint32_t addr = tpm_spi_addr(TPM_TIS_DATA_FIFO(handle->locality));

    if (len > TPM_MAX_SPI_TRANSFER) {
        len = TPM_MAX_SPI_TRANSFER;
    }

    return tegra_spi_transfer_combined(&handle->spi_handle,
                                        buf, len,
                                        TPM_SPI_READ,
                                        addr);
}

/**
 * @brief Read data from TPM FIFO with burst count flow control
 *
 * SECURITY: Uses burst count for flow control matching bootloader
 * tpm_utils_receive_data() implementation.
 */
static TEE_Result tpm_tis_read_fifo(struct tpm_tis_spi_handle *handle,
                                    uint8_t *buf,
                                    uint32_t len)
{
    TEE_Result res;
    uint16_t burst_count;
    uint16_t read_count = 0;
    uint16_t chunk_size;

    if (len == 0) {
        return TEE_SUCCESS;
    }

    /*
     * SECURITY: Validate len fits in uint16_t to prevent silent truncation.
     * TPM2 max response size is 4096, so this should never fail in practice.
     * This check ensures the (uint16_t)len cast below is safe.
     */
    if (len > TPM2_MAX_RESPONSE_SIZE) {
        EMSG("SECURITY: Read length %u exceeds maximum %u",
             (unsigned)len, TPM2_MAX_RESPONSE_SIZE);
        return TEE_ERROR_BAD_PARAMETERS;
    }

    while (read_count < (uint16_t)len) {
        /* Get burst count for flow control */
        res = tpm_tis_get_burst_count(handle, &burst_count);
        if (res != TEE_SUCCESS) {
            EMSG("Failed to get burst count during read");
            return res;
        }

        /* Calculate transfer size using flow control */
        chunk_size = tpm_flow_control((uint16_t)len, read_count, burst_count, false);
        if (chunk_size == 0) {
            EMSG("Flow control returned zero chunk size");
            return TEE_ERROR_COMMUNICATION;
        }

        /* Read chunk from FIFO */
        res = tpm_tis_read_fifo_chunk(handle, buf + read_count, chunk_size);
        if (res != TEE_SUCCESS) {
            return res;
        }

        read_count += chunk_size;
    }

    return TEE_SUCCESS;
}

/**
 * @brief Write a single chunk to TPM FIFO (internal helper)
 *
 * Uses tegra_spi_transfer_combined() for atomic TPM SPI protocol compliance.
 * Chunk size limited to TPM_MAX_SPI_TRANSFER per TCG specification.
 *
 * NOTE: The cast from const to non-const is safe here because:
 * - tegra_spi_transfer_combined() with TPM_SPI_WRITE (TX) only reads
 *   from the buffer (via spi_pio_write which takes const uint8_t*)
 * - The non-const signature exists because RX direction writes to the buffer
 * - This avoids unnecessary 64-byte stack allocation and memcpy per chunk
 */
static TEE_Result tpm_tis_write_fifo_chunk(struct tpm_tis_spi_handle *handle,
                                           const uint8_t *buf,
                                           uint32_t len)
{
    uint32_t addr = tpm_spi_addr(TPM_TIS_DATA_FIFO(handle->locality));

    if (len > TPM_MAX_SPI_TRANSFER) {
        len = TPM_MAX_SPI_TRANSFER;
    }

    /*
     * Cast away const - safe because TX direction only reads from buffer.
     * See spi_pio_write() which accepts const uint8_t* and never modifies.
     */
    return tegra_spi_transfer_combined(&handle->spi_handle,
                                        (uint8_t *)(uintptr_t)buf, len,
                                        TPM_SPI_WRITE,
                                        addr);
}

/**
 * @brief Write data to TPM FIFO with burst count flow control
 *
 * SECURITY: Uses burst count for flow control matching bootloader
 * tpm_utils_send_data() implementation.
 */
static TEE_Result tpm_tis_write_fifo(struct tpm_tis_spi_handle *handle,
                                     const uint8_t *buf,
                                     uint32_t len)
{
    TEE_Result res;
    uint8_t status;
    uint16_t burst_count;
    uint16_t written = 0;
    uint16_t chunk_size;

    if (len == 0) {
        return TEE_SUCCESS;
    }

    /*
     * SECURITY: Validate len fits in uint16_t to prevent silent truncation.
     * TPM2 max command size is 4096, so this should never fail in practice.
     * This check ensures the (uint16_t)len cast below is safe.
     */
    if (len > TPM2_MAX_COMMAND_SIZE) {
        EMSG("SECURITY: Write length %u exceeds maximum %u",
             (unsigned)len, TPM2_MAX_COMMAND_SIZE);
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /*
     * Write all but the last byte with flow control.
     * (matches bootloader tpm_utils_send_data() which handles last byte separately)
     *
     * Loop condition: written < (len - 1) processes bytes [0, len-2]
     * Pass TOTAL len to tpm_flow_control() - it handles the -1 adjustment internally
     */
    while (written < ((uint16_t)len - 1U)) {
        /* Get burst count for flow control */
        res = tpm_tis_get_burst_count(handle, &burst_count);
        if (res != TEE_SUCCESS) {
            EMSG("Failed to get burst count during write");
            return res;
        }

        /* Calculate transfer size - pass total len, function adjusts for writes */
        chunk_size = tpm_flow_control((uint16_t)len, written, burst_count, true);
        if (chunk_size == 0) {
            EMSG("Flow control returned zero chunk size");
            return TEE_ERROR_COMMUNICATION;
        }

        /* Write chunk to FIFO */
        res = tpm_tis_write_fifo_chunk(handle, buf + written, chunk_size);
        if (res != TEE_SUCCESS) {
            return res;
        }

        written += chunk_size;

        /* Verify TPM still expects data */
        res = tpm_tis_read_status(handle, &status);
        if (res != TEE_SUCCESS) {
            return res;
        }

        if (!(status & TPM_STS_DATA_EXPECT)) {
            EMSG("TPM not expecting data after %u bytes", written);
            return TEE_ERROR_COMMUNICATION;
        }
    }

    /*
     * Write last byte and verify DATA_EXPECT is cleared.
     * (matches bootloader last byte handling in tpm_utils_send_data)
     *
     * NOTE: When len == 1, the loop above is skipped entirely (0 < 0 is false),
     * and execution comes directly here. This is correct behavior because:
     * - tpm_tis_get_burst_count() polls until burst_count > 0, ensuring TPM ready
     * - The single byte IS the last byte and gets proper DATA_EXPECT verification
     */
    if (written < (uint16_t)len) {
        /* Wait for burst count - ensures TPM is ready to receive */
        res = tpm_tis_get_burst_count(handle, &burst_count);
        if (res != TEE_SUCCESS) {
            EMSG("Failed to get burst count for last byte");
            return res;
        }

        /* Defensive check: burst count should be >= 1 for last byte */
        if (burst_count < 1U) {
            EMSG("SECURITY: Unexpected zero burst count after successful poll");
            return TEE_ERROR_COMMUNICATION;
        }

        /* Write last byte */
        res = tpm_tis_write_fifo_chunk(handle, buf + written, 1);
        if (res != TEE_SUCCESS) {
            return res;
        }
        written++;

        /* Verify DATA_EXPECT is now cleared (all data received) */
        res = tpm_tis_read_status(handle, &status);
        if (res != TEE_SUCCESS) {
            return res;
        }

        if (status & TPM_STS_DATA_EXPECT) {
            EMSG("TPM still expects data after last byte");
            return TEE_ERROR_COMMUNICATION;
        }
    }

    return TEE_SUCCESS;
}

TEE_Result tpm_tis_spi_request_locality(struct tpm_tis_spi_handle *handle,
                                        uint8_t locality)
{
    TEE_Result res;
    uint8_t access;
    uint32_t elapsed = 0;

    /* SECURITY: Validate locality */
    if (locality > TPM_LOCALITY_4) {
        EMSG("Invalid locality: %u", locality);
        return TEE_ERROR_BAD_PARAMETERS;
    }

    mutex_lock(&tpm_tis_mutex);

    /*
     * Step 1: Relinquish the currently held locality (if any) before
     * requesting a new one.  The relinquish write must target the
     * locality we actually own (handle->locality), not the one being
     * requested — writing ACTIVE_LOCALITY to a locality we don't hold
     * is a no-op at best and a protocol error at worst.
     */
    if (handle->locality_acquired) {
        res = tpm_tis_write_access(handle, handle->locality,
                                   TPM_ACCESS_ACTIVE_LOCALITY);
        if (res != TEE_SUCCESS) {
            DMSG("Failed to relinquish locality %u: 0x%x",
                 handle->locality, res);
        }
        handle->locality_acquired = false;
        udelay(10);
    }

    /* Check if already have the requested locality */
    res = tpm_tis_read_access(handle, locality, &access);
    if (res != TEE_SUCCESS) {
        mutex_unlock(&tpm_tis_mutex);
        return res;
    }

    if (access & TPM_ACCESS_ACTIVE_LOCALITY) {
        handle->locality = locality;
        handle->locality_acquired = true;
        DMSG("Already have locality %u", locality);
        mutex_unlock(&tpm_tis_mutex);
        return TEE_SUCCESS;
    }

    /* Step 2: Request the locality */
    res = tpm_tis_write_access(handle, locality, TPM_ACCESS_REQUEST_USE);
    if (res != TEE_SUCCESS) {
        mutex_unlock(&tpm_tis_mutex);
        return res;
    }

    /* Step 3: Wait for locality to be granted */
    while (elapsed < TPM_TIS_TIMEOUT_C) {
        res = tpm_tis_read_access(handle, locality, &access);
        if (res != TEE_SUCCESS) {
            mutex_unlock(&tpm_tis_mutex);
            return res;
        }

        /*
         * Check TPM_ACCESS_VALID and TPM_ACCESS_ACTIVE_LOCALITY
         * (matches bootloader TPM_CHECK_LOCALITY check)
         */
        if ((access & (TPM_ACCESS_VALID | TPM_ACCESS_ACTIVE_LOCALITY)) ==
            (TPM_ACCESS_VALID | TPM_ACCESS_ACTIVE_LOCALITY)) {
            handle->locality = locality;
            handle->locality_acquired = true;
            DMSG("Locality %u acquired", locality);
            mutex_unlock(&tpm_tis_mutex);
            return TEE_SUCCESS;
        }

        udelay(TPM_TIS_POLL_DELAY);
        elapsed += TPM_TIS_POLL_DELAY;
    }

    EMSG("Timeout requesting locality %u", locality);
    mutex_unlock(&tpm_tis_mutex);
    return TEE_ERROR_TIMEOUT;
}

TEE_Result tpm_tis_spi_release_locality(struct tpm_tis_spi_handle *handle)
{
    TEE_Result res;

    if (!handle || !handle->locality_acquired) {
        return TEE_SUCCESS;  /* Nothing to release */
    }

    mutex_lock(&tpm_tis_mutex);

    /* Write to release the locality */
    res = tpm_tis_write_access(handle, handle->locality,
                               TPM_ACCESS_ACTIVE_LOCALITY);

    handle->locality_acquired = false;
    DMSG("Locality %u released", handle->locality);

    mutex_unlock(&tpm_tis_mutex);
    return res;
}

TEE_Result tpm_tis_spi_get_device_id(struct tpm_tis_spi_handle *handle,
                                     uint16_t *vendor_id,
                                     uint16_t *device_id,
                                     uint8_t *rev_id)
{
    TEE_Result res;
    uint32_t did_vid;
    uint8_t rid;

    if (!handle) {
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* Read DID_VID register (4 bytes) */
    res = tpm_tis_read32(handle, TPM_TIS_DID_VID(0), &did_vid);
    if (res != TEE_SUCCESS) {
        EMSG("TPM_DID_VID read failed: 0x%x", res);
        return res;
    }

    /* Sanity check: all-zeros or all-ones likely indicates no TPM */
    if (did_vid == 0x00000000U || did_vid == 0xFFFFFFFFU) {
        EMSG("TPM_DID_VID invalid (0x%08x) - TPM not responding", did_vid);
        return TEE_ERROR_COMMUNICATION;
    }

    /* Read RID register */
    res = tpm_tis_read8(handle, TPM_TIS_RID(0), &rid);
    if (res != TEE_SUCCESS) {
        EMSG("TPM_RID read failed: 0x%x", res);
        return res;
    }

    if (vendor_id) {
        *vendor_id = (uint16_t)(did_vid & 0xFFFFU);
    }
    if (device_id) {
        *device_id = (uint16_t)((did_vid >> 16) & 0xFFFFU);
    }
    if (rev_id) {
        *rev_id = rid;
    }

    DMSG("TPM ID: VID=0x%04x DID=0x%04x RID=0x%02x",
         (uint16_t)(did_vid & 0xFFFFU),
         (uint16_t)((did_vid >> 16) & 0xFFFFU),
         rid);

    return TEE_SUCCESS;
}

TEE_Result tpm_tis_spi_get_status(struct tpm_tis_spi_handle *handle,
                                  uint8_t *status)
{
    if (!handle || !status) {
        return TEE_ERROR_BAD_PARAMETERS;
    }

    if (!handle->initialized) {
        return TEE_ERROR_BAD_STATE;
    }

    return tpm_tis_read_status(handle, status);
}

bool tpm_tis_spi_is_ready(struct tpm_tis_spi_handle *handle)
{
    uint8_t status;
    TEE_Result res;

    if (!handle || !handle->initialized) {
        return false;
    }

    res = tpm_tis_read_status(handle, &status);
    if (res != TEE_SUCCESS) {
        return false;
    }

    return (status & TPM_STS_COMMAND_READY) != 0;
}

TEE_Result tpm_tis_spi_init(const struct tpm_tis_spi_config *config,
                            struct tpm_tis_spi_handle *handle)
{
    TEE_Result res;
    struct tegra_spi_params spi_params;
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t rev_id;

    /* SECURITY: Validate input parameters */
    if (!config || !handle) {
        EMSG("NULL config or handle");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* SECURITY: Clear handle before initialization */
    memset(handle, 0, sizeof(*handle));

    DMSG("TPM TIS init: base=0x%" PRIx64 " inst=%u cs=%u loc=%u",
         config->spi_base_addr, config->spi_instance, config->chip_select,
         config->locality);

    /* Configure SPI parameters after BPMP clock/reset prep by dTPM init. */
    spi_params.base_addr = config->spi_base_addr;
    spi_params.instance = config->spi_instance;
    spi_params.chip_select = config->chip_select;
    spi_params.spi_mode = QSPI_MODE_0;  /* TPM uses SPI mode 0 */
    spi_params.cs_active_low = true;    /* TPM uses active-low CS */
    /*
     * Tap delay values from kernel device tree (slb9672@0 controller-data):
     *   nvidia,rx-clk-tap-delay = <0x11>  (17 decimal)
     *
     * RX tap delay is CRITICAL for correct MISO sampling timing.
     * The kernel uses 17 for the SLB9672 TPM on this board.
     */
    spi_params.tx_clk_tap_delay = 0;      /* TX tap delay (not specified in kernel DT) */
    spi_params.rx_clk_tap_delay = 0x11;   /* RX tap delay = 17 (matches kernel DT) */

    /*
     * TPM reset GPIO (AON GPIO DD,6) is configured by MB1 as output-high
     * (RST_N deasserted) at power-on. OP-TEE only deasserts the SPI
     * controller reset through BPMP; it does not toggle TPM RST_N.
     * The AON GPIO is firewall-protected and not accessible from CCPLEX.
     */

    /* Initialize SPI driver */
    res = tegra_spi_init(&spi_params, &handle->spi_handle);
    if (res != TEE_SUCCESS) {
        EMSG("TPM TIS: SPI init failed (0x%x)", res);
        return res;
    }

    /* Set default locality */
    handle->locality = config->locality;

    /*
     * Wait for TPM startup (kernel: wait_startup())
     * Per TCG PTP spec: TPM_ACCESS_VALID indicates TPM has completed
     * self-test and initialization. Must wait for this before any access.
     */
    {
        uint8_t access;
        uint32_t timeout = TPM_TIS_TIMEOUT_A;
        uint32_t elapsed = 0;
        bool valid = false;

        IMSG("TPM TIS: Waiting for TPM_ACCESS_VALID...");
        while (elapsed < timeout) {
            res = tpm_tis_read8(handle, TPM_TIS_ACCESS(0), &access);
            if (res != TEE_SUCCESS) {
                EMSG("TPM TIS: Failed to read ACCESS register");
                tegra_spi_close(&handle->spi_handle);
                return res;
            }

            if (access & TPM_ACCESS_VALID) {
                valid = true;
                IMSG("TPM TIS: TPM_ACCESS_VALID set (0x%02x) after %ums",
                     access, elapsed / 1000);
                break;
            }

            udelay(TPM_TIS_POLL_DELAY);
            elapsed += TPM_TIS_POLL_DELAY;
        }

        if (!valid) {
            EMSG("TPM TIS: Timeout waiting for TPM_ACCESS_VALID");
            tegra_spi_close(&handle->spi_handle);
            return TEE_ERROR_TIMEOUT;
        }
    }

    /* Read and verify TPM device ID (no locality required for this register) */
    DMSG("TPM TIS: Reading DID_VID (addr=0x%06x)", tpm_spi_addr(TPM_TIS_DID_VID(0)));
    res = tpm_tis_spi_get_device_id(handle, &vendor_id, &device_id, &rev_id);
    if (res != TEE_SUCCESS) {
        EMSG("TPM TIS: Could not read TPM device ID (0x%x)", res);
        EMSG("  Possible causes:");
        EMSG("  - TPM not powered (check VCC/VCCIO)");
        EMSG("  - TPM not connected to SPI%u CS%u", config->spi_instance, config->chip_select);
        EMSG("  - SPI wiring issue (MOSI/MISO/CLK/CS)");
        EMSG("  - TPM in reset state (check reset GPIO)");
        tegra_spi_close(&handle->spi_handle);
        return TEE_ERROR_ITEM_NOT_FOUND;
    }

    /* Store device info */
    handle->vendor_id = vendor_id;
    handle->device_id = device_id;
    handle->revision_id = rev_id;

    IMSG("TPM detected: VID=0x%04x DID=0x%04x RID=0x%02x",
         vendor_id, device_id, rev_id);

    /* SECURITY: Verify TPM vendor ID is in the supported whitelist */
    {
        bool vendor_supported = false;
        size_t i;

        for (i = 0; i < ARRAY_SIZE(tpm_supported_vendors); i++) {
            if (vendor_id == tpm_supported_vendors[i]) {
                vendor_supported = true;
                break;
            }
        }

        if (!vendor_supported) {
            EMSG("SECURITY: TPM vendor 0x%04x not in whitelist", vendor_id);
            EMSG("Supported vendors: Infineon=0x%04x", TPM_VID_INFINEON);
            EMSG("To enable, add vendor to tpm_supported_vendors[] array");
            tegra_spi_close(&handle->spi_handle);
            return TEE_ERROR_NOT_SUPPORTED;
        }

        DMSG("TPM vendor 0x%04x verified (in whitelist)", vendor_id);
    }

    /* Request locality */
    res = tpm_tis_spi_request_locality(handle, handle->locality);
    if (res != TEE_SUCCESS) {
        EMSG("Failed to acquire locality %u", handle->locality);
        tegra_spi_close(&handle->spi_handle);
        return res;
    }

    handle->initialized = true;
    IMSG("TPM TIS SPI initialized successfully");

    return TEE_SUCCESS;
}

TEE_Result tpm_tis_spi_close(struct tpm_tis_spi_handle *handle)
{
    if (!handle) {
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* Release locality if acquired */
    if (handle->locality_acquired) {
        tpm_tis_spi_release_locality(handle);
    }

    /* Close QSPI driver */
    tegra_spi_close(&handle->spi_handle);

    /* SECURITY: Clear sensitive data */
    memset(handle, 0, sizeof(*handle));

    DMSG("TPM TIS SPI closed");
    return TEE_SUCCESS;
}

TEE_Result tpm_tis_spi_transmit(struct tpm_tis_spi_handle *handle,
                                const uint8_t *command_buf,
                                uint32_t command_size,
                                uint8_t *response_buf,
                                uint32_t *response_size)
{
    TEE_Result res;
    uint8_t status;
    uint32_t expected_size;
    uint32_t response_len;

    /* SECURITY: Validate parameters */
    if (!handle || !command_buf || !response_buf || !response_size) {
        EMSG("Invalid parameters");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    if (!handle->initialized) {
        EMSG("TPM not initialized");
        return TEE_ERROR_BAD_STATE;
    }

    if (!handle->locality_acquired) {
        EMSG("Locality not acquired");
        return TEE_ERROR_BAD_STATE;
    }

    /* SECURITY: Validate command size */
    if (command_size < TPM2_HEADER_SIZE || command_size > TPM2_MAX_COMMAND_SIZE) {
        EMSG("Invalid command size: %u", command_size);
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* Verify command size matches header */
    expected_size = TPM_CMD_SIZE(command_buf);
    if (expected_size != command_size) {
        EMSG("Command size mismatch: header=%u param=%u", expected_size, command_size);
        return TEE_ERROR_BAD_PARAMETERS;
    }

    DMSG("TPM transmit: cmd=0x%08x size=%u", TPM_CMD_CODE(command_buf), command_size);

    mutex_lock(&tpm_tis_mutex);

    /*
     * Step 0: Verify locality is still active in hardware.
     * The kernel warns that STS reads returning 0xFF usually mean the
     * locality was lost (tpm_tis_core.c:256).  Detect this early and
     * attempt re-acquisition instead of failing deep in the write path.
     */
    {
        uint8_t access;

        res = tpm_tis_read_access(handle, handle->locality, &access);
        if (res != TEE_SUCCESS) {
            EMSG("TPM locality %u ACCESS read failed: 0x%x",
                 handle->locality, res);
            mutex_unlock(&tpm_tis_mutex);
            return res;
        }

        if ((access & (TPM_ACCESS_VALID | TPM_ACCESS_ACTIVE_LOCALITY)) !=
            (TPM_ACCESS_VALID | TPM_ACCESS_ACTIVE_LOCALITY)) {
            IMSG("TPM locality %u lost (ACCESS=0x%02x), re-acquiring",
                 handle->locality, access);
            mutex_unlock(&tpm_tis_mutex);
            res = tpm_tis_spi_request_locality(handle, handle->locality);
            if (res != TEE_SUCCESS) {
                EMSG("TPM locality re-acquisition failed: 0x%x", res);
                return res;
            }
            mutex_lock(&tpm_tis_mutex);
        }
    }

    /*
     * Step 1: Pre-abort - ensure TPM is in known state
     * (matches bootloader tpm_abort() call at start of tegrabl_tpm_transfer)
     */
    res = tpm_tis_abort(handle);
    if (res != TEE_SUCCESS) {
        DMSG("Pre-abort failed (may be OK): 0x%x", res);
        /* Continue anyway */
    }

    /* Step 2: Set TPM to command ready state */
    res = tpm_tis_write_status(handle, TPM_STS_COMMAND_READY);
    if (res != TEE_SUCCESS) {
        EMSG("Failed to write command ready");
        mutex_unlock(&tpm_tis_mutex);
        return res;
    }

    /* Wait for command ready */
    res = tpm_tis_wait_status(handle,
                              TPM_STS_COMMAND_READY,
                              TPM_STS_COMMAND_READY,
                              TPM_TIS_TIMEOUT_A);
    if (res != TEE_SUCCESS) {
        EMSG("TPM not ready for command");
        mutex_unlock(&tpm_tis_mutex);
        return res;
    }

    /* Step 3: Write command to FIFO */
    res = tpm_tis_write_fifo(handle, command_buf, command_size);
    if (res != TEE_SUCCESS) {
        EMSG("Failed to write command to FIFO");
        tpm_tis_abort(handle);
        mutex_unlock(&tpm_tis_mutex);
        return res;
    }

    /* Verify command was accepted (expect bit should be 0) */
    res = tpm_tis_read_status(handle, &status);
    if (res != TEE_SUCCESS || (status & TPM_STS_DATA_EXPECT)) {
        EMSG("TPM still expecting data after command write");
        tpm_tis_abort(handle);
        mutex_unlock(&tpm_tis_mutex);
        return TEE_ERROR_COMMUNICATION;
    }

    /* Step 4: Execute command (set GO bit) */
    res = tpm_tis_write_status(handle, TPM_STS_GO);
    if (res != TEE_SUCCESS) {
        EMSG("Failed to set GO bit");
        tpm_tis_abort(handle);
        mutex_unlock(&tpm_tis_mutex);
        return res;
    }

    /* Step 5: Wait for response (DATA_AVAIL) */
    res = tpm_tis_wait_status(handle,
                              TPM_STS_VALID | TPM_STS_DATA_AVAIL,
                              TPM_STS_VALID | TPM_STS_DATA_AVAIL,
                              TPM_TIS_TIMEOUT_B);
    if (res != TEE_SUCCESS) {
        EMSG("Timeout waiting for TPM response");
        tpm_tis_abort(handle);
        mutex_unlock(&tpm_tis_mutex);
        return res;
    }

    /* Step 6: Read response header to get size */
    if (*response_size < TPM2_HEADER_SIZE) {
        *response_size = TPM2_HEADER_SIZE;
        tpm_tis_abort(handle);
        mutex_unlock(&tpm_tis_mutex);
        return TEE_ERROR_SHORT_BUFFER;
    }
    res = tpm_tis_read_fifo(handle, response_buf, TPM2_HEADER_SIZE);
    if (res != TEE_SUCCESS) {
        EMSG("Failed to read response header");
        tpm_tis_abort(handle);
        mutex_unlock(&tpm_tis_mutex);
        return res;
    }

    /* Get response size from header */
    response_len = TPM_CMD_SIZE(response_buf);

    /* SECURITY: Validate response size */
    if (response_len < TPM2_HEADER_SIZE || response_len > TPM2_MAX_RESPONSE_SIZE) {
        EMSG("Invalid response size in header: %u", response_len);
        tpm_tis_abort(handle);
        mutex_unlock(&tpm_tis_mutex);
        return TEE_ERROR_COMMUNICATION;
    }

    /* Check if response buffer is large enough */
    if (response_len > *response_size) {
        EMSG("Response buffer too small: need=%u have=%u", response_len, *response_size);
        tpm_tis_abort(handle);
        mutex_unlock(&tpm_tis_mutex);
        *response_size = response_len;
        return TEE_ERROR_SHORT_BUFFER;
    }

    /* Step 7: Read remaining response data */
    if (response_len > TPM2_HEADER_SIZE) {
        res = tpm_tis_read_fifo(handle,
                                response_buf + TPM2_HEADER_SIZE,
                                response_len - TPM2_HEADER_SIZE);
        if (res != TEE_SUCCESS) {
            EMSG("Failed to read response data");
            tpm_tis_abort(handle);
            mutex_unlock(&tpm_tis_mutex);
            return res;
        }
    }

    /*
     * Step 8: Verify no extra data remains
     * (matches bootloader check for TPM_STS_DATA_AVAIL after receive)
     */
    res = tpm_tis_read_status(handle, &status);
    if (res == TEE_SUCCESS && (status & TPM_STS_DATA_AVAIL)) {
        EMSG("WARNING: TPM has extra data available after response");
        /* This shouldn't happen but is not fatal */
    }

    /*
     * Step 9: Final abort to ensure clean state
     * (matches bootloader tpm_abort() call at end of tegrabl_tpm_transfer)
     */
    res = tpm_tis_abort(handle);
    if (res != TEE_SUCCESS) {
        DMSG("Final abort failed (non-fatal): 0x%x", res);
    }

    /*
     * Allow the TPM to settle after the abort → idle transition.
     * The Infineon SLB9672 may need time to re-arm its state machine
     * before the next command.  Without this, back-to-back commands
     * from UEFI can hit a window where STS reads return 0xFF.
     */
    udelay(1000);

    *response_size = response_len;

    DMSG("TPM transmit done: cmd=0x%08x rsp_rc=0x%08x rsp_size=%u",
         TPM_CMD_CODE(command_buf), TPM_RSP_CODE(response_buf), response_len);

    mutex_unlock(&tpm_tis_mutex);
    return TEE_SUCCESS;
}
