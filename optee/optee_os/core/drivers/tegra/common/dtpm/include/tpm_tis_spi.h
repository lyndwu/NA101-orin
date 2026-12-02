// SPDX-License-Identifier: BSD-2-Clause
/*
 * SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 */

/*
 * SECURITY: TPM TIS (TPM Interface Specification) over SPI
 * - Implements TCG PC Client Platform TPM Profile (PTP) for SPI
 * - Provides secure access to discrete TPM hardware
 * - All operations validate inputs and use timeouts
 */

#ifndef INCLUDED_TPM_TIS_SPI_H
#define INCLUDED_TPM_TIS_SPI_H

#include <stdint.h>
#include <stdbool.h>
#include <tee_api_types.h>
#include <tegra_driver_spi.h>

/*
 * TPM TIS Register Addresses (Locality-based)
 * Per TCG PC Client Platform TPM Profile Specification
 */
#define TPM_TIS_ACCESS(l)           (0x0000U | ((l) << 12U))
#define TPM_TIS_INT_ENABLE(l)       (0x0008U | ((l) << 12U))
#define TPM_TIS_INT_VECTOR(l)       (0x000CU | ((l) << 12U))
#define TPM_TIS_INT_STATUS(l)       (0x0010U | ((l) << 12U))
#define TPM_TIS_INTF_CAPS(l)        (0x0014U | ((l) << 12U))
#define TPM_TIS_STS(l)              (0x0018U | ((l) << 12U))
#define TPM_TIS_DATA_FIFO(l)        (0x0024U | ((l) << 12U))
#define TPM_TIS_XDATA_FIFO(l)       (0x0080U | ((l) << 12U))
#define TPM_TIS_DID_VID(l)          (0x0F00U | ((l) << 12U))
#define TPM_TIS_RID(l)              (0x0F04U | ((l) << 12U))

/*
 * TPM TIS Access Register Bit Definitions
 */
#define TPM_ACCESS_VALID            0x80U
#define TPM_ACCESS_ACTIVE_LOCALITY  0x20U
#define TPM_ACCESS_REQUEST_PENDING  0x04U
#define TPM_ACCESS_REQUEST_USE      0x02U
#define TPM_ACCESS_ESTABLISHMENT    0x01U

/*
 * TPM TIS Status Register Bit Definitions
 */
#define TPM_STS_VALID               0x80U
#define TPM_STS_COMMAND_READY       0x40U
#define TPM_STS_GO                  0x20U
#define TPM_STS_DATA_AVAIL          0x10U
#define TPM_STS_DATA_EXPECT         0x08U
#define TPM_STS_SELF_TEST_DONE      0x04U
#define TPM_STS_RESPONSE_RETRY      0x02U

/*
 * TPM SPI Protocol Commands (Per TCG TPM 2.0 PC Client Platform Profile)
 * Command byte format: bit7 = direction (0=write, 1=read), bits6:0 = size-1
 * This matches bootloader implementation in tpm_utils.c
 */
#define TPM_SPI_READ                0x80U  /* Read command prefix (bit 7 set) */
#define TPM_SPI_WRITE               0x00U  /* Write command prefix (bit 7 clear) */
#define TPM_SPI_WAIT                0x01U  /* Wait state indicator */
#define TPM_SPI_CMD(dir, size)      (((dir) & 0x80U) | (((size) - 1U) & 0x7FU))

/*
 * TPM TIS Status Register layout (per TCG PTP spec, 4 bytes at offset 0x18):
 *   Bits [7:0]:   Status flags (stsValid, commandReady, dataAvail, expect, etc.)
 *   Bits [23:8]:  burstCount (number of bytes for next burst transfer)
 *   Bit [24]:     commandCancel (write 1 to cancel)
 *   Bit [25]:     resetEstablishmentBit (write 1 to reset)
 *   Bits [31:26]: tpmFamily (0 = TPM 1.2, 1 = TPM 2.0)
 *
 * Bits 0, 1, and 5 must read as zero per TCG PTP spec (matching kernel
 * TPM_STS_READ_ZERO = 0x23 in tpm_tis_core.h).  Bit 7 (stsValid) is NOT
 * reserved -- it is the validity indicator set by the TPM.
 */
#define TPM_STS_BURST_COUNT_SHIFT   8U
#define TPM_STS_BURST_COUNT_MASK    0xFFFF00U
#define TPM_STS_READ_ZERO_MASK      0x00000023U  /* Bits 0,1,5 must be zero (kernel: 0x23) */
#define TPM_STS_TPM_FAMILY_SHIFT    26U
#define TPM_STS_TPM_FAMILY_MASK     (0x3FU << TPM_STS_TPM_FAMILY_SHIFT)
#define TPM_STS_TPM_FAMILY_20       (0x01U << TPM_STS_TPM_FAMILY_SHIFT)  /* TPM 2.0 */

/*
 * Maximum transfer size per SPI transaction (matches bootloader MAX_TPM_TRANSFER_SIZE)
 */
#define TPM_MAX_SPI_TRANSFER        64U

/*
 * TPM Vendor IDs
 */
#define TPM_VID_INFINEON            0x15D1U
#define TPM_DID_SLB9672             0x001BU

/*
 * TPM TIS Timeouts (in microseconds)
 * Per TCG PC Client Platform TPM Profile Specification
 */
#define TPM_TIS_TIMEOUT_A           750000U    /* 750ms - command start */
#define TPM_TIS_TIMEOUT_B           2000000U   /* 2s - long command */
#define TPM_TIS_TIMEOUT_C           750000U    /* 750ms - locality */
#define TPM_TIS_TIMEOUT_D           750000U    /* 750ms - duration */
#define TPM_TIS_POLL_DELAY          10U        /* 10us poll interval */

/*
 * TPM2 Command and Response Size Limits
 */
#define TPM2_HEADER_SIZE            10U
#define TPM2_MAX_COMMAND_SIZE       4096U
#define TPM2_MAX_RESPONSE_SIZE      4096U
#define TPM_FIFO_MAX_SIZE           64U

/*
 * TPM2 Response Codes - Use definitions from pta_dtpm.h
 * (Removed duplicate definitions to avoid redefinition warnings)
 */

/*
 * Locality definitions
 */
#define TPM_LOCALITY_0              0U
#define TPM_LOCALITY_1              1U
#define TPM_LOCALITY_2              2U
#define TPM_LOCALITY_3              3U
#define TPM_LOCALITY_4              4U
#define TPM_DEFAULT_LOCALITY        TPM_LOCALITY_0

/**
 * TPM TIS SPI Handle
 * SECURITY: Contains device state, must be protected
 */
struct tpm_tis_spi_handle {
    struct tegra_spi_handle spi_handle;     /* SPI driver handle */
    uint8_t  locality;                      /* Current active locality */
    uint16_t vendor_id;                     /* TPM vendor ID */
    uint16_t device_id;                     /* TPM device ID */
    uint8_t  revision_id;                   /* TPM revision ID */
    bool     initialized;                   /* Initialization status */
    bool     locality_acquired;             /* Locality acquired flag */
};

/**
 * TPM TIS SPI Configuration
 */
struct tpm_tis_spi_config {
    uint64_t spi_base_addr;    /* SPI controller base address */
    uint32_t spi_instance;     /* SPI instance number */
    uint32_t chip_select;      /* Chip select for TPM */
    uint8_t  locality;         /* Default locality to use */
};

/**
 * @brief Initialize TPM TIS SPI interface
 *
 * SECURITY: Validates TPM presence and vendor ID before allowing access.
 * Acquires specified locality for exclusive access.
 *
 * @param[in]  config  TPM TIS SPI configuration
 * @param[out] handle  TPM TIS handle for subsequent operations
 *
 * @return TEE_SUCCESS on success
 *         TEE_ERROR_BAD_PARAMETERS if parameters invalid
 *         TEE_ERROR_ITEM_NOT_FOUND if TPM not detected
 *         TEE_ERROR_ACCESS_DENIED if locality acquisition fails
 *         TEE_ERROR_GENERIC on other failures
 */
TEE_Result tpm_tis_spi_init(const struct tpm_tis_spi_config *config,
                            struct tpm_tis_spi_handle *handle);

/**
 * @brief Close TPM TIS SPI interface
 *
 * SECURITY: Releases locality and cleans up all resources.
 *
 * @param[in,out] handle  TPM TIS handle to close
 *
 * @return TEE_SUCCESS on success
 */
TEE_Result tpm_tis_spi_close(struct tpm_tis_spi_handle *handle);

/**
 * @brief Submit a TPM command and receive response
 *
 * SECURITY: Primary interface for TPM communication.
 * Validates command buffer and handles all TIS protocol details.
 *
 * @param[in]     handle            TPM TIS handle
 * @param[in]     command_buf       Command buffer
 * @param[in]     command_size      Command size (from TPM header)
 * @param[out]    response_buf      Response buffer
 * @param[in,out] response_size     Response buffer size / actual response size
 *
 * @return TEE_SUCCESS on success
 *         TEE_ERROR_BAD_PARAMETERS if parameters invalid
 *         TEE_ERROR_BAD_STATE if not initialized or locality not acquired
 *         TEE_ERROR_SHORT_BUFFER if response buffer too small
 *         TEE_ERROR_COMMUNICATION on TPM communication failure
 *         TEE_ERROR_TIMEOUT on TPM timeout
 */
TEE_Result tpm_tis_spi_transmit(struct tpm_tis_spi_handle *handle,
                                const uint8_t *command_buf,
                                uint32_t command_size,
                                uint8_t *response_buf,
                                uint32_t *response_size);

/**
 * @brief Read TPM Device ID
 *
 * @param[in]  handle     TPM TIS handle
 * @param[out] vendor_id  Vendor ID
 * @param[out] device_id  Device ID
 * @param[out] rev_id     Revision ID
 *
 * @return TEE_SUCCESS on success
 */
TEE_Result tpm_tis_spi_get_device_id(struct tpm_tis_spi_handle *handle,
                                     uint16_t *vendor_id,
                                     uint16_t *device_id,
                                     uint8_t *rev_id);

/**
 * @brief Request locality access
 *
 * @param[in] handle    TPM TIS handle
 * @param[in] locality  Locality to request (0-4)
 *
 * @return TEE_SUCCESS on success
 *         TEE_ERROR_ACCESS_DENIED if locality not granted
 *         TEE_ERROR_TIMEOUT if timeout waiting for locality
 */
TEE_Result tpm_tis_spi_request_locality(struct tpm_tis_spi_handle *handle,
                                        uint8_t locality);

/**
 * @brief Release current locality
 *
 * @param[in] handle  TPM TIS handle
 *
 * @return TEE_SUCCESS on success
 */
TEE_Result tpm_tis_spi_release_locality(struct tpm_tis_spi_handle *handle);

/**
 * @brief Get TPM status
 *
 * @param[in]  handle  TPM TIS handle
 * @param[out] status  Current TPM status register value
 *
 * @return TEE_SUCCESS on success
 */
TEE_Result tpm_tis_spi_get_status(struct tpm_tis_spi_handle *handle,
                                  uint8_t *status);

/**
 * @brief Check if TPM is ready for command
 *
 * @param[in] handle  TPM TIS handle
 *
 * @return true if TPM is ready, false otherwise
 */
bool tpm_tis_spi_is_ready(struct tpm_tis_spi_handle *handle);

#endif /* INCLUDED_TPM_TIS_SPI_H */
