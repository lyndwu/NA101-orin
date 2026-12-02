// SPDX-License-Identifier: BSD-2-Clause
/*
 * SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 */

/*
 *
 * SECURITY: Tegra SPI Driver for OP-TEE Secure World
 * - Provides SPI interface for discrete TPM communication
 * - Implements OP-TEE standard spi.h interface
 * - Implements secure bus access with mutex protection
 * - Validates all inputs and handles errors securely
 */

#ifndef TEGRA_DRIVER_SPI_H
#define TEGRA_DRIVER_SPI_H

#include <stdint.h>
#include <stdbool.h>
#include <tee_api_types.h>
#include <util.h>  /* container_of */
#include <spi.h>   /* OP-TEE standard SPI interface */

/*
 * SECURITY: QSPI Controller Base Addresses for T264
 * These addresses are from the T264 address map and must be mapped
 * securely before use.
 *
 * SPI1 base/size are overridable via build-time CFG_TEGRA_DTPM_SPI1_BASE
 * and CFG_TEGRA_DTPM_SPI1_SIZE (set in conf.mk, platform-overridable).
 */
#ifdef CFG_TEGRA_DTPM_SPI1_BASE
#define TEGRA_T264_SPI1_BASE            ((uint64_t)CFG_TEGRA_DTPM_SPI1_BASE)
#else
#define TEGRA_T264_SPI1_BASE            0x810c590000ULL
#endif

#ifdef CFG_TEGRA_DTPM_SPI1_SIZE
#define TEGRA_T264_SPI1_SIZE            ((uint32_t)CFG_TEGRA_DTPM_SPI1_SIZE)
#else
#define TEGRA_T264_SPI1_SIZE            0x10000U
#endif

#define TEGRA_T264_SPI3_BASE            0x810c440000ULL
#define TEGRA_T264_SPI3_SIZE            0x10000U

/* Default SPI instance for TPM (SPI1) */
#define TEGRA_DTPM_SPI_INSTANCE         1U

/*
 * Tegra Standard SPI Controller Register Offsets
 *
 * NOTE: Although macros use "QSPI_" prefix for historical reasons,
 * this driver targets the STANDARD SPI controller (spi-tegra114.c),
 * NOT the QSPI controller (spi-tegra210-quad.c).
 *
 * The controller at 0x810c590000 uses compatible "nvidia,tegra234-spi"
 * and is handled by kernel spi-tegra114.c driver.
 *
 * Register offsets per spi-tegra114.c lines 27-148.
 */
#define QSPI_COMMAND_REG                0x000U
#define QSPI_COMMAND2_REG               0x004U
#define QSPI_TIMING1_REG                0x008U
#define QSPI_TIMING2_REG                0x00CU
#define QSPI_XFER_STATUS_REG            0x010U
#define QSPI_FIFO_STATUS_REG            0x014U
#define QSPI_TX_DATA_REG                0x018U
#define QSPI_RX_DATA_REG                0x01CU
#define QSPI_DMA_CTL_REG                0x020U
#define QSPI_DMA_BLK_SIZE_REG           0x024U
#define QSPI_TX_FIFO_REG                0x108U
#define QSPI_RX_FIFO_REG                0x188U
#define QSPI_INTR_MASK_REG              0x18CU  /* Interrupt mask - per spi-tegra114.c line 148 */
#define QSPI_SPARE_REG                  0x194U

/*
 * Interrupt Mask Register Bit Fields (0x18C)
 * Per spi-tegra114.c line 149: SPI_INTR_ALL_MASK = (0x1fUL << 25)
 */
#define QSPI_INTR_ALL_MASK              (0x1FU << 25)

/*
 * NOTE: Combined Sequence Mode registers (0x19C-0x1AC) and GLOBAL_CONFIG (0x1A4)
 * are QSPI-specific and do NOT exist on the standard SPI controller.
 *
 * The controller at 0x810c590000 is "nvidia,tegra234-spi" (standard SPI),
 * handled by spi-tegra114.c in the kernel, NOT spi-tegra210-quad.c (QSPI).
 *
 * Removed: QSPI_CMB_SEQ_CMD, QSPI_CMB_SEQ_CMD_CFG, QSPI_GLOBAL_CONFIG,
 *          QSPI_CMB_SEQ_ADDR, QSPI_CMB_SEQ_ADDR_CFG, QSPI_GLOBAL_CMB_SEQ_EN,
 *          QSPI_GLOBAL_TPM_WAIT_POLL_EN, QSPI_CMB_SEQ_CFG_*
 */

/*
 * QSPI Command Register Bit Fields
 * Note: QSPI_CMD_GO is defined below as alias for QSPI_CMD_PIO
 */
#define QSPI_CMD_MODE_SHIFT             28U
#define QSPI_CMD_MODE_MASK              (0x3U << QSPI_CMD_MODE_SHIFT)
#define QSPI_CMD_CS_SEL_SHIFT           26U
#define QSPI_CMD_CS_SEL_MASK            (0x3U << QSPI_CMD_CS_SEL_SHIFT)
#define QSPI_CMD_CS_SEL_CS0             (0U << QSPI_CMD_CS_SEL_SHIFT)
#define QSPI_CMD_CS_SEL_CS1             (1U << QSPI_CMD_CS_SEL_SHIFT)
#define QSPI_CMD_CS_SEL_CS2             (2U << QSPI_CMD_CS_SEL_SHIFT)
#define QSPI_CMD_CS_SEL_CS3             (3U << QSPI_CMD_CS_SEL_SHIFT)
#define QSPI_CMD_CS_SW_HW               (1U << 21)
#define QSPI_CMD_CS_SW_VAL              (1U << 20)
/* CS polarity - bit position 22 + chip_select_number (0-3) */
#define QSPI_CMD_CS_POL_INACTIVE(n)     (1U << (22 + (n)))
#define QSPI_CMD_CS_POL_INACTIVE0_HIGH  QSPI_CMD_CS_POL_INACTIVE(0)
#define QSPI_CMD_CS_POL_INACTIVE_HIGH   QSPI_CMD_CS_POL_INACTIVE0_HIGH

/*
 * IDLE_SDA - Controls MOSI line state when idle
 * Per spi-tegra114.c: SPI_IDLE_SDA at bits [19:18]
 */
#define QSPI_CMD_IDLE_SDA_SHIFT         18U  /* Bits [19:18] per spi-tegra114.c */
#define QSPI_CMD_IDLE_SDA_MASK          (0x3U << QSPI_CMD_IDLE_SDA_SHIFT)
#define QSPI_CMD_IDLE_SDA_DRIVE_LOW     (0U << QSPI_CMD_IDLE_SDA_SHIFT)
#define QSPI_CMD_IDLE_SDA_DRIVE_HIGH    (1U << QSPI_CMD_IDLE_SDA_SHIFT)
#define QSPI_CMD_IDLE_SDA_PULL_LOW      (2U << QSPI_CMD_IDLE_SDA_SHIFT)
#define QSPI_CMD_IDLE_SDA_PULL_HIGH     (3U << QSPI_CMD_IDLE_SDA_SHIFT)

/* Note: M_S bit is at position 30 in COMMAND1, see QSPI_CMD_M_S below */
#define QSPI_CMD_BIT_LENGTH_SHIFT       0U
#define QSPI_CMD_BIT_LENGTH_MASK        0x1FU

/*
 * SPI Command2 Register Bit Fields (0x004)
 * Per spi-tegra114.c lines 66-71
 * Used for clock tap delay configuration (signal integrity tuning)
 */
#define QSPI_CMD2_TX_CLK_TAP_DELAY_SHIFT    6U   /* Per SPI_TX_TAP_DELAY in spi-tegra114.c */
#define QSPI_CMD2_TX_CLK_TAP_DELAY_MASK     (0x3FU << QSPI_CMD2_TX_CLK_TAP_DELAY_SHIFT)
#define QSPI_CMD2_RX_CLK_TAP_DELAY_SHIFT    0U   /* Per SPI_RX_TAP_DELAY in spi-tegra114.c */
#define QSPI_CMD2_RX_CLK_TAP_DELAY_MASK     (0x3FU << QSPI_CMD2_RX_CLK_TAP_DELAY_SHIFT)

/*
 * QSPI Transfer Status Register Bit Fields (0x010)
 * Per spi-tegra114.c lines 97-100
 */
#define QSPI_XFER_STS_BLK_CNT(val)      (((val) >> 0) & 0xFFFFU)  /* Block count [15:0] */
#define QSPI_XFER_STS_SLV_IDLE(val)     (((val) >> 16) & 0xFFU)   /* Slave idle count [23:16] */
#define QSPI_XFER_STS_RDY               (1U << 30)                /* Transfer ready/complete */

/*
 * SPI FIFO Status Register Bit Fields (0x014)
 * Per spi-tegra114.c lines 102-121
 */
#define QSPI_FIFO_STS_RX_FIFO_EMPTY     (1U << 0)   /* RX FIFO empty */
#define QSPI_FIFO_STS_RX_FIFO_FULL      (1U << 1)   /* RX FIFO full */
#define QSPI_FIFO_STS_TX_FIFO_EMPTY     (1U << 2)   /* TX FIFO empty */
#define QSPI_FIFO_STS_TX_FIFO_FULL      (1U << 3)   /* TX FIFO full */
#define QSPI_FIFO_STS_RX_FIFO_UNF       (1U << 4)   /* RX FIFO underflow */
#define QSPI_FIFO_STS_RX_FIFO_OVF       (1U << 5)   /* RX FIFO overflow */
#define QSPI_FIFO_STS_TX_FIFO_UNF       (1U << 6)   /* TX FIFO underflow */
#define QSPI_FIFO_STS_TX_FIFO_OVF       (1U << 7)   /* TX FIFO overflow */
#define QSPI_FIFO_STS_ERR               (1U << 8)   /* Any FIFO error */
#define QSPI_FIFO_STS_TX_FIFO_FLUSH     (1U << 14)  /* Flush TX FIFO */
#define QSPI_FIFO_STS_RX_FIFO_FLUSH     (1U << 15)  /* Flush RX FIFO */
/* FIFO count macros - per spi-tegra114.c lines 114-115 */
#define QSPI_TX_FIFO_EMPTY_COUNT(val)   (((val) >> 16) & 0x7FU)
#define QSPI_RX_FIFO_FULL_COUNT(val)    (((val) >> 23) & 0x7FU)
/* Additional status bits - per spi-tegra114.c lines 116-117 */
#define QSPI_FIFO_STS_FRAME_END         (1U << 30)  /* Frame end indicator */
#define QSPI_FIFO_STS_CS_INACTIVE       (1U << 31)  /* CS inactive indicator */
/* Combined error mask - per spi-tegra114.c line 119-121 */
#define QSPI_FIFO_ERROR                 (QSPI_FIFO_STS_RX_FIFO_UNF | \
                                         QSPI_FIFO_STS_RX_FIFO_OVF | \
                                         QSPI_FIFO_STS_TX_FIFO_UNF | \
                                         QSPI_FIFO_STS_TX_FIFO_OVF)

/*
 * QSPI DMA Control Register Bit Fields
 * For PIO mode: Only set IE_TX/IE_RX, NOT DMA_EN
 * For DMA mode: Set DMA_EN along with IE_TX/IE_RX
 *
 * Based on kernel spi-tegra114.c analysis:
 * - PIO mode uses only IE_TX/IE_RX interrupt enables
 * - DMA_EN is ONLY for actual DMA transfers
 */
#define QSPI_DMA_CTL_TX_TRIG_1          (0U << 15)
#define QSPI_DMA_CTL_TX_TRIG_4          (1U << 15)
#define QSPI_DMA_CTL_TX_TRIG_8          (2U << 15)
#define QSPI_DMA_CTL_TX_TRIG_16         (3U << 15)
#define QSPI_DMA_CTL_TX_TRIG_SHIFT      15U
#define QSPI_DMA_CTL_TX_TRIG_MASK       (0x3U << QSPI_DMA_CTL_TX_TRIG_SHIFT)
#define QSPI_DMA_CTL_RX_TRIG_1          (0U << 19)
#define QSPI_DMA_CTL_RX_TRIG_4          (1U << 19)
#define QSPI_DMA_CTL_RX_TRIG_8          (2U << 19)
#define QSPI_DMA_CTL_RX_TRIG_16         (3U << 19)
#define QSPI_DMA_CTL_RX_TRIG_SHIFT      19U
#define QSPI_DMA_CTL_RX_TRIG_MASK       (0x3U << QSPI_DMA_CTL_RX_TRIG_SHIFT)
#define QSPI_DMA_CTL_IE_TX              (1U << 28)  /* TX interrupt enable - per spi-tegra114.c SPI_IE_TX */
#define QSPI_DMA_CTL_IE_RX              (1U << 29)  /* RX interrupt enable - per spi-tegra114.c SPI_IE_RX */
#define QSPI_DMA_CTL_CONT               (1U << 30)  /* Continuous mode - per spi-tegra114.c SPI_CONT */
#define QSPI_DMA_CTL_DMA_EN             (1U << 31)  /* DMA enable - per spi-tegra114.c SPI_DMA */

/*
 * DMA Block Size Register (0x024)
 * Per spi-tegra114.c line 143-144: SPI_DMA_BLK, SPI_DMA_BLK_SET
 * Value is (number_of_words - 1), so for 1 byte transfer, set to 0
 */
#define QSPI_DMA_BLK_SET(x)             (((x) & 0xFFFFU) << 0)

/*
 * SPI_MISC register (standard SPI)
 * Per spi-tegra114.c line 155
 */
#define QSPI_MISC_REG                   0x194U

/*
 * NOTE: QSPI Combined Sequence Mode registers (0x19C-0x1AC) removed.
 * These only exist on QSPI controllers (spi-tegra210-quad.c).
 * The standard SPI controller (spi-tegra114.c) does not have them.
 */

/*
 * SPI Command Register Additional Bit Fields for Transfer Control
 * Per spi-tegra114.c lines 27-63
 */
#define QSPI_CMD_PACKED                 (1U << 5)   /* Packed mode - per kernel line 29 */
#define QSPI_CMD_TX_EN                  (1U << 11)  /* TX enable - per kernel line 30 */
#define QSPI_CMD_RX_EN                  (1U << 12)  /* RX enable - per kernel line 31 */
#define QSPI_CMD_BOTH_EN_BYTE           (1U << 13)  /* UNUSED in kernel - do not set! */
#define QSPI_CMD_BOTH_EN_BIT            (1U << 14)  /* Dual-SPI only - clear for standard SPI */
#define QSPI_CMD_LSBYTE_FE              (1U << 15)  /* LSB byte first - per kernel line 34 */
#define QSPI_CMD_LSBIT_FE               (1U << 16)  /* LSB bit first - per kernel line 35 */
#define QSPI_CMD_BIDIROE                (1U << 17)  /* Bidirectional IO enable (3-wire) - per kernel line 36 */
#define QSPI_CMD_M_S                    (1U << 30)  /* Master/Slave select (1=master) - per kernel line 62 */
#define QSPI_CMD_PIO                    (1U << 31)  /* PIO mode enable - starts transfer - per kernel line 63 */
#define QSPI_CMD_GO                     QSPI_CMD_PIO /* Alias: GO == PIO for transfer start */

/*
 * IMPORTANT: Per kernel tegra_spi_setup_transfer_one() lines 852-860:
 * - SPI_LSBIT_FE must be CLEARED for MSB-first (TPM uses MSB-first)
 * - SPI_BIDIROE must be CLEARED for standard 4-wire SPI (not 3-wire mode)
 * These bits MUST be explicitly cleared when setting up command1_reg.
 */

/* SPI Mode definitions */
#define QSPI_MODE_0                     0U  /* CPOL=0, CPHA=0 */
#define QSPI_MODE_1                     1U  /* CPOL=0, CPHA=1 */
#define QSPI_MODE_2                     2U  /* CPOL=1, CPHA=0 */
#define QSPI_MODE_3                     3U  /* CPOL=1, CPHA=1 */

/* Transfer direction */
#define QSPI_XFER_TX                    0U
#define QSPI_XFER_RX                    1U

/* Timeout values in microseconds */
#define QSPI_XFER_TIMEOUT_US            1000000U  /* 1 second */
#define QSPI_POLL_DELAY_US              10U

/* Maximum transfer size per transaction */
#define QSPI_MAX_XFER_SIZE              4096U

/* FIFO depth in bytes */
#define QSPI_FIFO_DEPTH                 64U

/**
 * SPI platform parameters
 * SECURITY: All parameters must be validated before use
 */
struct tegra_spi_params {
    uint64_t base_addr;         /* SPI controller base address */
    uint32_t instance;          /* SPI instance number */
    uint32_t chip_select;       /* Chip select number (0-3) */
    uint8_t  spi_mode;          /* SPI mode (0-3) */
    bool     cs_active_low;     /* Chip select polarity */
    uint8_t  tx_clk_tap_delay;  /* TX clock tap delay bits [11:6], 0-63 */
    uint8_t  rx_clk_tap_delay;  /* RX clock tap delay bits [5:0], 0-63 */
};

/**
 * SPI handle structure
 * SECURITY: Contains sensitive state, must be protected
 *
 * This structure embeds the OP-TEE standard spi_chip structure
 * to allow use with both the standard interface and our
 * extended TPM-specific functions.
 */
struct tegra_spi_handle {
    struct spi_chip chip;       /* OP-TEE standard SPI chip interface */
    vaddr_t  va_base;           /* Virtual address of SPI controller */
    uint64_t pa_base;           /* Physical address of SPI controller */
    uint32_t instance;          /* SPI instance number */
    uint32_t chip_select;       /* Active chip select */
    uint8_t  spi_mode;          /* Configured SPI mode */
    bool     cs_active_low;     /* Chip select polarity */
    uint8_t  tx_clk_tap_delay;  /* TX clock tap delay */
    uint8_t  rx_clk_tap_delay;  /* RX clock tap delay */
    bool     initialized;       /* Initialization status */
};

/**
 * Helper macro to get tegra_spi_handle from spi_chip pointer
 */
#define to_tegra_spi_handle(c) \
    container_of((c), struct tegra_spi_handle, chip)

/**
 * @brief Initialize the SPI driver for TPM communication
 *
 * SECURITY: Validates all parameters and maps controller memory securely.
 * Only allows access to authorized SPI instances.
 *
 * @param[in]  params  Platform parameters for SPI initialization
 * @param[out] handle  SPI handle for subsequent operations
 *
 * @return TEE_SUCCESS on success
 *         TEE_ERROR_BAD_PARAMETERS if params or handle is NULL or invalid
 *         TEE_ERROR_ACCESS_DENIED if SPI instance not authorized
 *         TEE_ERROR_GENERIC on hardware initialization failure
 */
TEE_Result tegra_spi_init(const struct tegra_spi_params *params,
                          struct tegra_spi_handle *handle);

/**
 * @brief Close the SPI driver and release resources
 *
 * SECURITY: Securely clears handle state after closing.
 *
 * @param[in,out] handle  SPI handle to close
 *
 * @return TEE_SUCCESS on success
 *         TEE_ERROR_BAD_PARAMETERS if handle is NULL
 */
TEE_Result tegra_spi_close(struct tegra_spi_handle *handle);

/**
 * @brief Perform a SPI transfer (TX or RX)
 *
 * SECURITY: Validates buffer pointers and sizes, protects against
 * buffer overflow. Uses mutex to ensure exclusive bus access.
 *
 * @param[in]     handle     SPI handle
 * @param[in,out] data_buf   Data buffer for TX or RX
 * @param[in]     data_size  Size of data to transfer (max QSPI_MAX_XFER_SIZE)
 * @param[in]     direction  Transfer direction (QSPI_XFER_TX or QSPI_XFER_RX)
 *
 * @return TEE_SUCCESS on success
 *         TEE_ERROR_BAD_PARAMETERS if parameters are invalid
 *         TEE_ERROR_BAD_STATE if handle not initialized
 *         TEE_ERROR_COMMUNICATION on transfer failure
 *         TEE_ERROR_TIMEOUT on transfer timeout
 */
TEE_Result tegra_spi_transfer(struct tegra_spi_handle *handle,
                              uint8_t *data_buf,
                              uint32_t data_size,
                              uint8_t direction);

/**
 * @brief Perform a combined SPI transfer with command and address
 *
 * SECURITY: This is the primary interface for TPM TIS protocol.
 * Validates all inputs and ensures atomic transaction.
 * Transfer direction is derived from cmd bit 7 (0x80 = RX, 0x00 = TX)
 * per TCG PTP SPI specification.
 *
 * @param[in]     handle     SPI handle
 * @param[in,out] data_buf   Data buffer for TX or RX
 * @param[in]     data_size  Size of data to transfer
 * @param[in]     cmd        SPI command byte (bit 7 encodes direction)
 * @param[in]     addr       24-bit address
 *
 * @return TEE_SUCCESS on success
 *         TEE_ERROR_* on failure
 */
TEE_Result tegra_spi_transfer_combined(struct tegra_spi_handle *handle,
                                       uint8_t *data_buf,
                                       uint32_t data_size,
                                       uint8_t cmd,
                                       uint32_t addr);

/**
 * @brief Assert chip select
 *
 * @param[in] handle  SPI handle
 *
 * @return TEE_SUCCESS on success
 */
TEE_Result tegra_spi_cs_assert(struct tegra_spi_handle *handle);

/**
 * @brief Deassert chip select
 *
 * @param[in] handle  SPI handle
 *
 * @return TEE_SUCCESS on success
 */
TEE_Result tegra_spi_cs_deassert(struct tegra_spi_handle *handle);

/*
 * ============================================================================
 * OP-TEE Standard SPI Interface (spi.h) Implementation
 * ============================================================================
 *
 * The following functions implement the standard OP-TEE SPI interface
 * as defined in core/include/spi.h. This allows the Tegra SPI driver
 * to be used with any code that expects the standard interface.
 *
 * Usage:
 *   struct tegra_spi_handle handle;
 *   tegra_spi_init(&params, &handle);
 *
 *   // Use standard interface
 *   handle.chip.ops->configure(&handle.chip);
 *   handle.chip.ops->start(&handle.chip);
 *   handle.chip.ops->txrx8(&handle.chip, tx_buf, rx_buf, len);
 *   handle.chip.ops->end(&handle.chip);
 */

/**
 * @brief Get the OP-TEE standard SPI ops structure
 *
 * @return Pointer to static spi_ops structure for Tegra SPI
 */
const struct spi_ops *tegra_spi_get_ops(void);

#endif /* TEGRA_DRIVER_SPI_H */
