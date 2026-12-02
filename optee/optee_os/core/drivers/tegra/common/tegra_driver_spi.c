// SPDX-License-Identifier: BSD-2-Clause
/*
 * SPDX-FileCopyrightText: Copyright (c) 2022-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 */

/*
 * SECURITY: Tegra SPI Driver Implementation for OP-TEE Secure World
 * - Implements SPI interface for discrete TPM communication
 * - All operations protected by mutex for exclusive access
 * - Comprehensive input validation and error handling
 * - Secure memory mapping and access
 */

#include <io.h>
#include <kernel/mutex.h>
#include <kernel/delay.h>
#include <mm/core_memprot.h>
#include <mm/core_mmu.h>
#include <string.h>
#include <trace.h>
#include <util.h>
#include <spi.h>

#include <tegra_driver_spi.h>

/*
 * ============================================================================
 * OP-TEE Standard SPI Interface (spi_ops) Implementation
 * ============================================================================
 *
 * ARCHITECTURE NOTE: This driver provides two interfaces:
 *
 * 1. Standard OP-TEE spi_ops (below):
 *    - Generic low-level SPI operations (configure, start, txrx8/16, end)
 *    - Provided for OP-TEE framework compliance and potential non-TPM use
 *    - NOT used by TPM TIS layer due to protocol limitations (see below)
 *
 * 2. TPM-specific tegra_spi_transfer_combined() function:
 *    - Used by tpm_tis_spi.c for all TPM communication
 *    - Required because TPM TIS over SPI (TCG PTP specification) needs:
 *      a) Atomic command+address+data transfers within single CS assertion
 *      b) Wait-state handling (TPM can insert 0x00 stall bytes)
 *      c) TPM-specific header format (direction bit + size encoding)
 *      d) 24-bit addressing with 0xD4 prefix
 *
 *    The generic spi_ops interface cannot provide atomic multi-phase transfers:
 *    - start() + txrx8(header) + txrx8(data) + end() = multiple CS assertions
 *    - TPM requires: CS_assert -> header -> wait -> data -> CS_deassert (atomic)
 *
 * The spi_ops hooks remain for:
 *    - OP-TEE driver convention compliance
 *    - Future use cases requiring this SPI controller for non-TPM SPI devices
 *    - Framework compatibility if abstraction layer is added later
 */

/* Forward declarations for standard SPI ops */
static void tegra_spi_op_configure(struct spi_chip *chip);
static void tegra_spi_op_start(struct spi_chip *chip);
static enum spi_result tegra_spi_op_txrx8(struct spi_chip *chip, uint8_t *wdat,
                                          uint8_t *rdat, size_t num_pkts);
static enum spi_result tegra_spi_op_txrx16(struct spi_chip *chip, uint16_t *wdat,
                                           uint16_t *rdat, size_t num_pkts);
static void tegra_spi_op_end(struct spi_chip *chip);
static void tegra_spi_op_flushfifo(struct spi_chip *chip);

/* Standard OP-TEE SPI ops structure (see architecture note above) */
static const struct spi_ops tegra_spi_ops = {
    .configure = tegra_spi_op_configure,
    .start = tegra_spi_op_start,
    .txrx8 = tegra_spi_op_txrx8,
    .txrx16 = tegra_spi_op_txrx16,
    .end = tegra_spi_op_end,
    .flushfifo = tegra_spi_op_flushfifo,
};

/* Module identifier for tracing */
#define SPI_TRACE_LEVEL TRACE_DEBUG

/* Mutex for exclusive SPI bus access */
static struct mutex spi_mutex = MUTEX_INITIALIZER;

/* Static helper to read SPI register */
static inline uint32_t spi_read32(struct tegra_spi_handle *handle, uint32_t offset)
{
    uint32_t value;

    value = io_read32(handle->va_base + offset);
    DMSG("SPI read32 at 0x%x: 0x%08x", offset, value);
    return value;
}

/**
 * Static helper to write SPI register
 *
 * CRITICAL FIX: Per kernel spi-tegra114.c tegra_spi_writel() (lines 244-252),
 * we MUST read back a register after every write (except TX_FIFO) to ensure
 * the write is committed before proceeding. Without this, the SPI controller
 * state may be "in flight" when subsequent operations depend on it.
 *
 * This was identified as a potential root cause for the "first transaction
 * works, subsequent fail" issue.
 */
static inline void spi_write32(struct tegra_spi_handle *handle, uint32_t offset,
                               uint32_t value)
{
    io_write32(handle->va_base + offset, value);

    /*
     * Read back COMMAND1 to ensure write completed (kernel behavior).
     * Per spi-tegra114.c: "Read back register to make sure that register
     * writes completed" - this synchronizes the PPSB (Peripheral Port
     * Secondary Bus) write queue.
     *
     * Skip readback for TX_FIFO writes as they are performance-critical
     * and the FIFO handles its own synchronization.
     */
    if (offset != QSPI_TX_FIFO_REG) {
        (void)io_read32(handle->va_base + QSPI_COMMAND_REG);
    }
}

/**
 * @brief Wait for SPI transfer to complete
 *
 * IMPORTANT: Caller must clear the RDY bit (via spi_clear_status) BEFORE
 * starting the PIO transfer. Otherwise this function may see a stale RDY
 * from the previous sub-transfer and return immediately.
 *
 * SECURITY: Implements timeout to prevent infinite loops.
 */
static TEE_Result spi_wait_ready(struct tegra_spi_handle *handle,
                                 uint32_t timeout_us)
{
    uint32_t elapsed = 0;
    uint32_t status;

    while (elapsed < timeout_us) {
        status = spi_read32(handle, QSPI_XFER_STATUS_REG);
        if (status & QSPI_XFER_STS_RDY) {
            return TEE_SUCCESS;
        }
        udelay(QSPI_POLL_DELAY_US);
        elapsed += QSPI_POLL_DELAY_US;
    }

    EMSG("SPI transfer timeout after %u us", timeout_us);
    return TEE_ERROR_TIMEOUT;
}

/**
 * @brief Clear SPI status registers
 *
 * Based on kernel spi-tegra114.c tegra_spi_clear_status():
 * 1. Clear TRANS_STATUS by writing back its value (W1C bits)
 * 2. Clear FIFO_STATUS errors if any
 *
 * This should be called at the start of each message/transaction.
 */
/*
 * Comprehensive SPI state dump for debugging TPM communication.
 * Logs ALL relevant registers to identify state leakage between transactions.
 * Bit positions from spi-tegra114.c kernel driver.
 */
static void __maybe_unused spi_dump_state(struct tegra_spi_handle *handle, const char *label)
{
    uint32_t cmd = spi_read32(handle, QSPI_COMMAND_REG);
    uint32_t fifo = spi_read32(handle, QSPI_FIFO_STATUS_REG);
    uint32_t xfer = spi_read32(handle, QSPI_XFER_STATUS_REG);
    uint32_t dma_ctl = spi_read32(handle, QSPI_DMA_CTL_REG);
    uint32_t dma_blk = spi_read32(handle, QSPI_DMA_BLK_SIZE_REG);
    uint32_t intr_mask = spi_read32(handle, QSPI_INTR_MASK_REG);

    IMSG("[STATE] %s:", label);
    /* COMMAND1 bits per spi-tegra114.c lines 30-63 */
    IMSG("  CMD=0x%08x (TX_EN=%d RX_EN=%d PIO=%d CS_SW_VAL=%d CS_SW_HW=%d M_S=%d)",
         cmd,
         (cmd >> 11) & 1,  /* SPI_TX_EN - bit 11 */
         (cmd >> 12) & 1,  /* SPI_RX_EN - bit 12 */
         (cmd >> 31) & 1,  /* SPI_PIO - bit 31 */
         (cmd >> 20) & 1,  /* SPI_CS_SW_VAL - bit 20 */
         (cmd >> 21) & 1,  /* SPI_CS_SW_HW - bit 21 */
         (cmd >> 30) & 1); /* SPI_M_S - bit 30 */
    /* FIFO_STATUS bits per spi-tegra114.c lines 103-117 */
    IMSG("  FIFO=0x%08x (RX_EMPTY=%d RX_FULL=%d TX_EMPTY=%d TX_FULL=%d ERR=%d)",
         fifo,
         (fifo >> 0) & 1,  /* SPI_RX_FIFO_EMPTY - bit 0 */
         (fifo >> 1) & 1,  /* SPI_RX_FIFO_FULL - bit 1 */
         (fifo >> 2) & 1,  /* SPI_TX_FIFO_EMPTY - bit 2 */
         (fifo >> 3) & 1,  /* SPI_TX_FIFO_FULL - bit 3 */
         (fifo >> 8) & 1); /* SPI_ERR - bit 8 */
    /* TRANS_STATUS bits per spi-tegra114.c lines 97-100 */
    IMSG("  XFER=0x%08x (RDY=%d BLK_CNT=%u)",
         xfer,
         (xfer >> 30) & 1, /* SPI_RDY - bit 30 */
         xfer & 0xFFFF);   /* SPI_BLK_CNT - bits [15:0] */
    /* DMA_CTL bits per spi-tegra114.c lines 126-141 */
    IMSG("  DMA_CTL=0x%08x (IE_TX=%d IE_RX=%d DMA=%d) DMA_BLK=0x%08x",
         dma_ctl,
         (dma_ctl >> 28) & 1,  /* SPI_IE_TX - bit 28 */
         (dma_ctl >> 29) & 1,  /* SPI_IE_RX - bit 29 */
         (dma_ctl >> 31) & 1,  /* SPI_DMA - bit 31 */
         dma_blk);
    IMSG("  INTR_MASK=0x%08x", intr_mask);
}

static void spi_clear_status(struct tegra_spi_handle *handle)
{
    uint32_t val;

    /* Write 1 to clear status register bits (W1C) */
    val = spi_read32(handle, QSPI_XFER_STATUS_REG);
    spi_write32(handle, QSPI_XFER_STATUS_REG, val);

    /* Clear FIFO status errors if any */
    val = spi_read32(handle, QSPI_FIFO_STATUS_REG);
    if (val & QSPI_FIFO_STS_ERR) {
        /* Write back error bits to clear them (W1C) */
        spi_write32(handle, QSPI_FIFO_STATUS_REG,
                    QSPI_FIFO_STS_ERR |
                    QSPI_FIFO_STS_RX_FIFO_UNF | QSPI_FIFO_STS_RX_FIFO_OVF |
                    QSPI_FIFO_STS_TX_FIFO_UNF | QSPI_FIFO_STS_TX_FIFO_OVF);
    }
}

/**
 * @brief Flush TX and RX FIFOs (conditional, matching kernel behavior)
 *
 * CRITICAL FIX: Per kernel spi-tegra114.c tegra_spi_flush_fifos() (lines 522-544),
 * we should ONLY flush if FIFOs are NOT already empty. The kernel checks the
 * FIFO_EMPTY bits first and skips flush if already empty.
 *
 * Additionally, the kernel OR-s the flush bits with the existing status value
 * rather than writing only the flush bits.
 *
 * SECURITY: Clears potentially stale data from FIFOs
 * Implements timeout to prevent infinite loop on hardware failure
 */
static void spi_flush_fifos(struct tegra_spi_handle *handle)
{
    uint32_t status;
    uint32_t timeout = 1000;  /* 1ms timeout (1000 x 1us) */

    /* Define FIFO empty mask (both TX and RX empty) */
    #define SPI_FIFO_EMPTY (QSPI_FIFO_STS_RX_FIFO_EMPTY | QSPI_FIFO_STS_TX_FIFO_EMPTY)

    /* Read current FIFO status */
    status = spi_read32(handle, QSPI_FIFO_STATUS_REG);

    /*
     * KERNEL BEHAVIOR: Only flush if FIFOs are NOT already empty.
     * Per spi-tegra114.c line 528:
     *   if ((status & SPI_FIFO_EMPTY) != SPI_FIFO_EMPTY) {
     *       status |= SPI_RX_FIFO_FLUSH | SPI_TX_FIFO_FLUSH;
     *       ...
     *   }
     */
    if ((status & SPI_FIFO_EMPTY) != SPI_FIFO_EMPTY) {
        DMSG("[DIAG] FIFOs not empty (status=0x%08x), flushing...", status);

        /* OR flush bits with existing status (kernel behavior) */
        status |= QSPI_FIFO_STS_TX_FIFO_FLUSH | QSPI_FIFO_STS_RX_FIFO_FLUSH;
        spi_write32(handle, QSPI_FIFO_STATUS_REG, status);

        /* Wait for flush to complete with timeout */
        do {
            status = spi_read32(handle, QSPI_FIFO_STATUS_REG);
            if (timeout-- == 0) {
                EMSG("FIFO flush timeout - hardware may be stuck");
                break;
            }
            udelay(1);
        } while ((status & SPI_FIFO_EMPTY) != SPI_FIFO_EMPTY);

        DMSG("[DIAG] FIFO flush complete, status=0x%08x", status);
    } else {
        DMSG("[DIAG] FIFOs already empty (status=0x%08x), skipping flush", status);
    }

    #undef SPI_FIFO_EMPTY

    /*
     * Clear any FIFO error flags by writing 1 to them (W1C bits)
     * Error bits: RX_UNF(4), RX_OVF(5), TX_UNF(6), TX_OVF(7), ERR(8)
     */
    status = spi_read32(handle, QSPI_FIFO_STATUS_REG);
    if (status & QSPI_FIFO_STS_ERR) {
        EMSG("[DIAG] FIFO errors detected: status=0x%08x", status);
        /* Write back the error bits to clear them */
        spi_write32(handle, QSPI_FIFO_STATUS_REG,
                    status & (QSPI_FIFO_STS_RX_FIFO_UNF | QSPI_FIFO_STS_RX_FIFO_OVF |
                              QSPI_FIFO_STS_TX_FIFO_UNF | QSPI_FIFO_STS_TX_FIFO_OVF |
                              QSPI_FIFO_STS_ERR));
    }
}

/**
 * @brief Configure SPI controller for operation
 *
 * This configuration matches the bootloader's qspi_controller_init() to
 * ensure consistent behavior when transitioning from bootloader to OP-TEE.
 *
 * FIXES APPLIED (aligned with kernel spi-tegra114.c):
 * 1. Register write readback - all writes synced via COMMAND1 readback
 * 2. Conditional FIFO flush - only flush if FIFOs not already empty
 * 3. Enhanced diagnostics - verify writes took effect
 */
static TEE_Result spi_configure(struct tegra_spi_handle *handle)
{
    uint32_t cmd_reg = 0;
    uint32_t cmd2_reg = 0;
    uint32_t __maybe_unused test_val;
    uint32_t verify_val;

    DMSG("====================================================");
    DMSG("[DIAG] SPI DRIVER FIXES APPLIED (kernel spi-tegra114.c aligned):");
    DMSG("[DIAG]   1. Register write readback after every write");
    DMSG("[DIAG]   2. Conditional FIFO flush (only if not empty)");
    DMSG("[DIAG]   3. Write verification diagnostics");
    DMSG("====================================================");

    DMSG("[DIAG] spi_configure: Starting configuration at VA 0x%" PRIxVA,
         handle->va_base);

    /*
     * DIAGNOSTIC: Try to read a register first to check if controller is accessible.
     * If the clock is not enabled or controller is in reset, this will hang.
     *
     * NOTE: Clock should be enabled and reset deasserted through BPMP before
     * this function is called. If the system hangs here, check dTPM BPMP
     * clock/reset preparation.
     */
    DMSG("[DIAG] spi_configure: About to read COMMAND reg after BPMP clock/reset preparation");
    DMSG("[DIAG] spi_configure: Reading COMMAND reg at offset 0x%x...", QSPI_COMMAND_REG);

    test_val = spi_read32(handle, QSPI_COMMAND_REG);
    DMSG("[DIAG] spi_configure: Read COMMAND reg = 0x%08x (controller accessible!)", test_val);

    /* Set as master (matches bootloader: M_S = MASTER) */
    cmd_reg |= QSPI_CMD_M_S;

    /* Configure SPI mode (matches bootloader: MODE = Mode0 by default) */
    cmd_reg |= ((handle->spi_mode & 0x3U) << QSPI_CMD_MODE_SHIFT);

    /* Select chip select (matches bootloader: CS_SEL = CS0/CS1/CS2/CS3) */
    cmd_reg |= ((handle->chip_select & 0x3U) << QSPI_CMD_CS_SEL_SHIFT);

    /*
     * Configure chip select polarity (CS_POL_INACTIVE bit)
     * This bit indicates what the INACTIVE state of CS should be.
     *
     * From kernel spi-tegra114.c:
     *   if (spi->mode & SPI_CS_HIGH)  // active HIGH
     *       val &= ~SPI_CS_POL_INACTIVE(n)  // inactive = LOW
     *   else  // active LOW (default)
     *       val |= SPI_CS_POL_INACTIVE(n)   // inactive = HIGH
     *
     * So for active-low CS (TPM default):
     *   - Set CS_POL_INACTIVE = 1 (inactive state is HIGH)
     * For active-high CS:
     *   - Clear CS_POL_INACTIVE = 0 (inactive state is LOW)
     *
     * CRITICAL: Use the CORRECT chip select number, not hardcoded CS0!
     */
    if (handle->cs_active_low) {
        cmd_reg |= QSPI_CMD_CS_POL_INACTIVE(handle->chip_select);  /* CSn inactive = HIGH */
    }
    /* else: inactive = LOW (bit already 0) */

    /* Use software controlled CS (matches bootloader: CS_SW_HW = SOFTWARE) */
    cmd_reg |= QSPI_CMD_CS_SW_HW;

    /*
     * Set initial CS value - deasserted state
     * (matches bootloader: CS_SW_VAL based on cs_active_low)
     * For cs_active_low=true: deasserted = HIGH
     * For cs_active_low=false: deasserted = LOW
     */
    if (handle->cs_active_low) {
        cmd_reg |= QSPI_CMD_CS_SW_VAL;   /* Drive CS high (deasserted) */
    }
    /* else: CS_SW_VAL=0, Drive CS low (deasserted for active-high) */

    /* Set IDLE_SDA to drive low (matches bootloader: IDLE_SDA = DRIVE_LOW) */
    cmd_reg |= QSPI_CMD_IDLE_SDA_DRIVE_LOW;

    /* Set 8-bit transfers (bit_length = 7 for 8 bits) */
    cmd_reg |= (7U & QSPI_CMD_BIT_LENGTH_MASK);

    /* Write command register */
    DMSG("[DIAG] spi_configure: Writing COMMAND reg = 0x%08x", cmd_reg);
    spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

    /* SOLUTION 3: Verify write took effect */
    verify_val = spi_read32(handle, QSPI_COMMAND_REG);
    if (verify_val != cmd_reg) {
        EMSG("[DIAG] COMMAND write verification FAILED! Wrote 0x%08x, read back 0x%08x",
             cmd_reg, verify_val);
    } else {
        DMSG("[DIAG] spi_configure: COMMAND write verified OK (0x%08x)", verify_val);
    }

    /* Flush FIFOs before starting (matches bootloader) */
    DMSG("[DIAG] spi_configure: Flushing FIFOs...");
    spi_flush_fifos(handle);
    DMSG("[DIAG] spi_configure: FIFOs flushed OK");

    /*
     * Program COMMAND2 register with tap delay values for signal integrity
     * Per spi-tegra114.c lines 66-71:
     *   TX_TAP_DELAY: bits [11:6], 6 bits, shift 6
     *   RX_TAP_DELAY: bits [5:0], 6 bits, shift 0
     */
    cmd2_reg = ((uint32_t)(handle->tx_clk_tap_delay & 0x3FU) << QSPI_CMD2_TX_CLK_TAP_DELAY_SHIFT) |
               ((uint32_t)(handle->rx_clk_tap_delay & 0x3FU) << QSPI_CMD2_RX_CLK_TAP_DELAY_SHIFT);
    DMSG("[DIAG] spi_configure: Writing COMMAND2 reg = 0x%08x", cmd2_reg);
    spi_write32(handle, QSPI_COMMAND2_REG, cmd2_reg);

    /* SOLUTION 3: Verify COMMAND2 write took effect */
    verify_val = spi_read32(handle, QSPI_COMMAND2_REG);
    if (verify_val != cmd2_reg) {
        EMSG("[DIAG] COMMAND2 write verification FAILED! Wrote 0x%08x, read back 0x%08x",
             cmd2_reg, verify_val);
    } else {
        DMSG("[DIAG] spi_configure: COMMAND2 write verified OK (0x%08x)", verify_val);
    }

    /*
     * NOTE: This is a standard SPI controller (tegra234-spi/tegra210-spi),
     * NOT a QSPI controller. Per the device tree, the controller at
     * 0x810c590000 uses "nvidia,tegra234-spi" compatible and is handled
     * by spi-tegra114.c in the kernel.
     *
     * Standard SPI does NOT have QSPI_GLOBAL_CONFIG or Combined Sequence Mode.
     * We use pure software flow control like kernel's tpm_tis_spi_transfer_full().
     */

    DMSG("[DIAG] spi_configure: Standard SPI configuration complete");

    return TEE_SUCCESS;
}

/**
 * @brief Validate SPI parameters
 *
 * SECURITY: Comprehensive parameter validation to prevent
 * unauthorized access or buffer overflows
 */
static TEE_Result validate_params(const struct tegra_spi_params *params)
{
    if (!params) {
        EMSG("NULL params");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* Validate base address is one of the allowed SPI controllers */
    if (params->base_addr != TEGRA_T264_SPI1_BASE &&
        params->base_addr != TEGRA_T264_SPI3_BASE) {
        EMSG("Invalid SPI base address: 0x%" PRIx64, params->base_addr);
        return TEE_ERROR_ACCESS_DENIED;
    }

    /* Validate chip select */
    if (params->chip_select > 3U) {
        EMSG("Invalid chip select: %u", params->chip_select);
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* Validate SPI mode */
    if (params->spi_mode > QSPI_MODE_3) {
        EMSG("Invalid SPI mode: %u", params->spi_mode);
        return TEE_ERROR_BAD_PARAMETERS;
    }

    return TEE_SUCCESS;
}

TEE_Result tegra_spi_init(const struct tegra_spi_params *params,
                          struct tegra_spi_handle *handle)
{
    TEE_Result res;
    uint32_t size;

    /* SECURITY: Validate input parameters */
    res = validate_params(params);
    if (res != TEE_SUCCESS) {
        return res;
    }

    if (!handle) {
        EMSG("NULL handle");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    /* SECURITY: Clear handle before initialization */
    memset(handle, 0, sizeof(*handle));

    mutex_lock(&spi_mutex);

    /* Determine register space size based on base address */
    if (params->base_addr == TEGRA_T264_SPI1_BASE) {
        size = TEGRA_T264_SPI1_SIZE;
        DMSG("[DIAG] SPI init: Using SPI1 base 0x%" PRIx64, params->base_addr);
    } else {
        size = TEGRA_T264_SPI3_SIZE;
        DMSG("[DIAG] SPI init: Using SPI3 base 0x%" PRIx64, params->base_addr);
    }

    DMSG("[DIAG] SPI init: instance=%u cs=%u mode=%u",
         params->instance, params->chip_select, params->spi_mode);

    /*
     * SECURITY: Map SPI controller registers as device memory
     * This ensures the memory is mapped as non-cacheable and
     * prevents speculative access.
     */
    handle->va_base = (vaddr_t)core_mmu_add_mapping(MEM_AREA_IO_SEC,
                                                    params->base_addr,
                                                    size);
    if (!handle->va_base) {
        EMSG("[DIAG] SPI init FAILED: Could not map registers at 0x%" PRIx64, params->base_addr);
        EMSG("[DIAG] Check: Is this address in OP-TEE's allowed memory regions?");
        mutex_unlock(&spi_mutex);
        return TEE_ERROR_GENERIC;
    }

    DMSG("[DIAG] SPI init: Mapped PA 0x%" PRIx64 " (size 0x%x) to VA 0x%" PRIxVA,
         params->base_addr, size, handle->va_base);

    /*
     * DEBUG: Verify we can actually access the SPI controller registers.
     * If access is blocked (firewall, wrong mapping, clock off), reads may
     * return fixed patterns (0x00, 0xff, 0xf8) and writes won't stick.
     */
    {
        uint32_t cmd1_orig, cmd1_read1, cmd1_read2;
        uint32_t __maybe_unused cmd2, fifo_sts, xfer_sts;
        const uint32_t test_val1 = QSPI_CMD_M_S;  /* 0x40000000 - master mode only */
        const uint32_t test_val2 = QSPI_CMD_M_S | 7U;  /* M_S + bit_length 7 */
        bool access_ok = true;

        DMSG("[DIAG] SPI controller access verification start (PA=0x%" PRIx64 ")",
             params->base_addr);

        /* Read all key registers before any write */
        cmd1_orig = spi_read32(handle, QSPI_COMMAND_REG);
        cmd2 = spi_read32(handle, QSPI_COMMAND2_REG);
        fifo_sts = spi_read32(handle, QSPI_FIFO_STATUS_REG);
        xfer_sts = spi_read32(handle, QSPI_XFER_STATUS_REG);

        DMSG("[DIAG] SPI access verify - Initial register dump:");
        DMSG("  COMMAND1=0x%08x  COMMAND2=0x%08x", cmd1_orig, cmd2);
        DMSG("  FIFO_STATUS=0x%08x  XFER_STATUS=0x%08x", fifo_sts, xfer_sts);

        /* Check for suspicious fixed patterns (suggests access failure) */
        if (cmd1_orig == 0x00000000 || cmd1_orig == 0xFFFFFFFF ||
            cmd1_orig == 0xF8F8F8F8 || (cmd1_orig & 0xFF) == 0xF8) {
            EMSG("[DIAG] WARNING: COMMAND1 has suspicious value 0x%08x", cmd1_orig);
            EMSG("  (0x00/0xFF/0xF8 pattern may indicate blocked or no access)");
        }

        /* Write-readback test 1: Write M_S only */
        spi_write32(handle, QSPI_COMMAND_REG, test_val1);
        cmd1_read1 = spi_read32(handle, QSPI_COMMAND_REG);
        if (cmd1_read1 != test_val1) {
            EMSG("[DIAG] FAIL: COMMAND1 write-readback mismatch!");
            EMSG("  Wrote 0x%08x, read 0x%08x", test_val1, cmd1_read1);
            access_ok = false;
        } else {
            DMSG("[DIAG] COMMAND1 write-readback OK (0x%08x)", test_val1);
        }

        /* Write-readback test 2: Different pattern */
        spi_write32(handle, QSPI_COMMAND_REG, test_val2);
        cmd1_read2 = spi_read32(handle, QSPI_COMMAND_REG);
        if (cmd1_read2 != test_val2) {
            EMSG("[DIAG] FAIL: COMMAND1 write-readback mismatch (test 2)!");
            EMSG("  Wrote 0x%08x, read 0x%08x", test_val2, cmd1_read2);
            access_ok = false;
        }

        /* Restore original COMMAND1 (don't leave controller in undefined state) */
        spi_write32(handle, QSPI_COMMAND_REG, cmd1_orig);

        /* Verify DMA_CTL and DMA_BLK are readable (don't change them) */
        (void)spi_read32(handle, QSPI_DMA_CTL_REG);
        (void)spi_read32(handle, QSPI_DMA_BLK_SIZE_REG);

        if (!access_ok) {
            EMSG("[DIAG] SPI controller access verification FAILED");
            EMSG("  Possible causes: BPMP SPI clock/reset preparation failed, firewall block, wrong PA/MMIO region");
            mutex_unlock(&spi_mutex);
            return TEE_ERROR_GENERIC;
        }

        DMSG("[DIAG] SPI controller access verification PASSED");
    }

    /*
     * SPI clock and reset are prepared by the dTPM PTA through BPMP before the
     * TPM driver touches the controller:
     *   1. Set SPI clock rate
     *   2. Enable SPI clock
     *   3. Deassert SPI controller reset
     *
     * See: dtpm_prepare_spi_controller().
     */

    /*
     * NOTE: Debug code to read PMC scratch registers was removed.
     *
     * In virtualized environments (e.g., VM 8001), PMC registers at 0x0c360000
     * are not mapped in Stage-2 page tables. Attempting to access them causes
     * a Stage-2 page fault:
     *   "Stage-2 page fault: ipaddr=0xc360158"
     *
     * The bootloader clock enable verification is no longer performed here.
     * If SPI clock issues occur, check:
     *   1. dTPM BPMP clock/reset preparation logs
     *   2. OP-TEE SPI1 MMIO memory region
     *   3. SPI1 firewall policy
     */

    /* Store configuration */
    handle->pa_base = params->base_addr;
    handle->instance = params->instance;
    handle->chip_select = params->chip_select;
    handle->spi_mode = params->spi_mode;
    handle->cs_active_low = params->cs_active_low;
    handle->tx_clk_tap_delay = params->tx_clk_tap_delay;
    handle->rx_clk_tap_delay = params->rx_clk_tap_delay;

    /* Configure the SPI controller */
    res = spi_configure(handle);
    if (res != TEE_SUCCESS) {
        EMSG("[DIAG] SPI init FAILED: spi_configure returned 0x%x", res);
        mutex_unlock(&spi_mutex);
        return res;
    }

    DMSG("[DIAG] SPI init: Controller configured successfully");

    /* Hook up the standard OP-TEE SPI ops */
    handle->chip.ops = &tegra_spi_ops;

    handle->initialized = true;

    DMSG("[DIAG] SPI init SUCCESS: instance=%u VA=0x%" PRIxVA,
         handle->instance, handle->va_base);

    mutex_unlock(&spi_mutex);
    return TEE_SUCCESS;
}

TEE_Result tegra_spi_close(struct tegra_spi_handle *handle)
{
    if (!handle) {
        return TEE_ERROR_BAD_PARAMETERS;
    }

    mutex_lock(&spi_mutex);

    if (handle->initialized) {
        /* Deassert CS before closing */
        tegra_spi_cs_deassert(handle);

        /* Flush FIFOs */
        spi_flush_fifos(handle);

        /*
         * Note: We don't unmap the memory here as core_mmu_add_mapping
         * mappings are typically persistent. The handle will be cleared.
         */

        DMSG("SPI instance %u closed", handle->instance);
    }

    /* SECURITY: Clear handle to prevent use-after-close */
    memset(handle, 0, sizeof(*handle));

    mutex_unlock(&spi_mutex);
    return TEE_SUCCESS;
}

TEE_Result tegra_spi_cs_assert(struct tegra_spi_handle *handle)
{
    uint32_t cmd_reg;

    if (!handle || !handle->initialized) {
        return TEE_ERROR_BAD_PARAMETERS;
    }

    cmd_reg = spi_read32(handle, QSPI_COMMAND_REG);

    /* Ensure SW CS control is enabled */
    cmd_reg |= QSPI_CMD_CS_SW_HW;

    /* Assert CS (active low = drive low, active high = drive high) */
    if (handle->cs_active_low) {
        cmd_reg &= ~QSPI_CMD_CS_SW_VAL;  /* Drive CS low */
    } else {
        cmd_reg |= QSPI_CMD_CS_SW_VAL;   /* Drive CS high */
    }

    spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

    /* Verify CS was set correctly */
    cmd_reg = spi_read32(handle, QSPI_COMMAND_REG);
    DMSG("[DIAG] CS assert: COMMAND=0x%08x (CS_SW_VAL=%u, CS_SW_HW=%u)",
         cmd_reg,
         (cmd_reg & QSPI_CMD_CS_SW_VAL) ? 1 : 0,
         (cmd_reg & QSPI_CMD_CS_SW_HW) ? 1 : 0);

    return TEE_SUCCESS;
}

TEE_Result tegra_spi_cs_deassert(struct tegra_spi_handle *handle)
{
    uint32_t cmd_reg;

    if (!handle || !handle->initialized) {
        return TEE_ERROR_BAD_PARAMETERS;
    }

    cmd_reg = spi_read32(handle, QSPI_COMMAND_REG);

    /* Deassert CS (active low = drive high, active high = drive low) */
    if (handle->cs_active_low) {
        cmd_reg |= QSPI_CMD_CS_SW_VAL;   /* Drive CS high */
    } else {
        cmd_reg &= ~QSPI_CMD_CS_SW_VAL;  /* Drive CS low */
    }

    spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

    /*
     * TPM requires minimum CS high time between transactions.
     * Per Infineon SLB9672 datasheet, t_CS_high (min) = 100ns.
     */
    udelay(5);

    return TEE_SUCCESS;
}

/**
 * @brief Perform PIO write to TX FIFO
 *
 * Based on kernel spi-tegra114.c tegra_spi_start_transfer_one +
 * tegra_spi_start_cpu_based_transfer sequence:
 *
 * 1. Configure COMMAND register (TX_EN, without GO) - line 942
 * 2. Flush FIFOs - line 948
 * 3. Fill TX FIFO with data - line 647
 * 4. Set DMA_BLK (number of words - 1) - line 651
 * 5. Set DMA_CTL with IE_TX only - line 654-661
 * 6. Set GO/PIO bit to start - line 666-668
 *
 * KEY: Kernel writes COMMAND first, flushes, fills FIFO, then DMA_BLK, DMA_CTL, GO
 */
static TEE_Result spi_pio_write(struct tegra_spi_handle *handle,
                                const uint8_t *tx_buf,
                                uint32_t len,
                                uint32_t base_cmd)
{
    uint32_t i;
    uint32_t cmd_reg;
    TEE_Result res;
    uint32_t timeout;
    uint32_t tx_dma_words;
    bool use_packed = (len > 3);

    /*
     * CRITICAL: Clear RDY bit before starting new transfer!
     * Kernel does this via tegra_spi_clear_status() for each transfer.
     */
    spi_clear_status(handle);

    /*
     * Step 1: Configure COMMAND register for TX transfer (without GO yet).
     * This matches kernel line 942 in tegra_spi_start_transfer_one.
     * Per kernel lines 281-288: Use PACKED mode when len > 3 for 8-bit transfers
     */
    cmd_reg = base_cmd;
    cmd_reg &= ~(QSPI_CMD_TX_EN | QSPI_CMD_RX_EN);  /* Clear direction first (kernel line 931) */
    cmd_reg &= ~QSPI_CMD_BOTH_EN_BIT;   /* Not dual-SPI */

    if (use_packed) {
        cmd_reg |= QSPI_CMD_PACKED;     /* Packed mode for len > 3 (kernel line 927) */
    } else {
        cmd_reg &= ~QSPI_CMD_PACKED;    /* Unpacked mode for len <= 3 */
    }

    cmd_reg |= QSPI_CMD_TX_EN;          /* Enable TX */
    spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

    /*
     * CRITICAL: Kernel flushes FIFOs for EACH transfer within the message!
     * Per spi-tegra114.c tegra_spi_start_transfer_one() line 948.
     */
    spi_flush_fifos(handle);

    /*
     * Step 3: Fill TX FIFO with data (kernel line 647).
     * This happens AFTER COMMAND setup and FIFO flush.
     */
    if (use_packed) {
        /*
         * PACKED mode: Pack multiple bytes into 32-bit words (kernel lines 323-328)
         */
        uint32_t num_words = (len + 3) / 4;
        uint32_t bytes_written = 0;

        for (i = 0; i < num_words && bytes_written < len; i++) {
            uint32_t tx_word = 0;
            uint32_t k;

            for (k = 0; k < 4 && bytes_written < len; k++, bytes_written++) {
                tx_word |= ((uint32_t)tx_buf[bytes_written]) << (k * 8);
            }

            /* Wait if TX FIFO is full */
            timeout = 10000;
            while ((spi_read32(handle, QSPI_FIFO_STATUS_REG) & QSPI_FIFO_STS_TX_FIFO_FULL) && timeout--) {
                udelay(1);
            }
            if (timeout == 0) {
                EMSG("TX FIFO full timeout at word %u", i);
                return TEE_ERROR_COMMUNICATION;
            }

            spi_write32(handle, QSPI_TX_FIFO_REG, tx_word);
        }
    } else {
        /* Unpacked mode: One byte per FIFO entry */
        for (i = 0; i < len; i++) {
            /* Wait if TX FIFO is full with timeout */
            timeout = 10000;  /* 10ms timeout */
            while ((spi_read32(handle, QSPI_FIFO_STATUS_REG) & QSPI_FIFO_STS_TX_FIFO_FULL) && timeout--) {
                udelay(1);
            }

            if (timeout == 0) {
                EMSG("TX FIFO full timeout at byte %u/%u", i, len);
                return TEE_ERROR_COMMUNICATION;
            }

            /* Write byte to TX FIFO */
            spi_write32(handle, QSPI_TX_FIFO_REG, tx_buf[i]);
        }
    }

    /*
     * Step 4: Set DMA block size (kernel line 651-652).
     * This is AFTER filling the TX FIFO.
     *
     * BUG FIX: DMA_BLK_SIZE depends on packed vs unpacked mode!
     * PACKED: DMA_BLK_SIZE = (len + 3) / 4 - 1 (number of 32-bit words - 1)
     * UNPACKED: DMA_BLK_SIZE = len - 1 (number of bytes - 1)
     */
    tx_dma_words = use_packed ? ((len + 3) / 4) : len;
    spi_write32(handle, QSPI_DMA_BLK_SIZE_REG, tx_dma_words - 1);

    /*
     * Step 5: Set DMA_CTL for PIO mode - only IE_TX, NOT DMA_EN!
     * Kernel lines 654-661.
     */
    spi_write32(handle, QSPI_DMA_CTL_REG, QSPI_DMA_CTL_IE_TX);

    /*
     * Step 6: Start transfer by setting GO (PIO) bit.
     * Kernel lines 666-668.
     */
    cmd_reg |= QSPI_CMD_GO;
    spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

    /* Wait for transfer complete */
    res = spi_wait_ready(handle, QSPI_XFER_TIMEOUT_US);
    if (res != TEE_SUCCESS) {
        EMSG("TX transfer failed");
        /* Clear DMA_CTL and GO on failure */
        spi_write32(handle, QSPI_DMA_CTL_REG, 0);
        cmd_reg &= ~QSPI_CMD_GO;
        spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);
        return res;
    }

    /* Clear DMA_CTL after successful transfer */
    spi_write32(handle, QSPI_DMA_CTL_REG, 0);

    /* Clear GO and TX_EN bits - keep other bits including CS */
    cmd_reg &= ~(QSPI_CMD_GO | QSPI_CMD_TX_EN);
    spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

    return TEE_SUCCESS;
}

/**
 * @brief Perform PIO read from RX FIFO
 *
 * Based on kernel spi-tegra114.c tegra_spi_start_transfer_one +
 * tegra_spi_start_cpu_based_transfer sequence:
 *
 * 1. Clear stale status (required by spi_wait_ready)
 * 2. Configure COMMAND register (RX_EN, without GO)
 * 3. Set DMA_BLK (number of packets - 1)
 * 4. Set DMA_CTL with IE_RX only
 * 5. Set GO/PIO bit to start
 * 6. Read received data from RX FIFO
 *
 * FIFOs are NOT flushed here — the caller (tegra_spi_transfer_combined)
 * flushes once before CS assertion.  The kernel does NOT fill TX FIFO
 * for RX-only transfers; the controller generates clock based on
 * DMA_BLK_SIZE.
 */
static TEE_Result spi_pio_read(struct tegra_spi_handle *handle,
                               uint8_t *rx_buf,
                               uint32_t len,
                               uint32_t base_cmd)
{
    uint32_t i;
    uint32_t cmd_reg;
    TEE_Result res;
    uint32_t timeout;

    /*
     * Clear stale RDY before starting — matches spi_pio_write() and
     * satisfies the spi_wait_ready() precondition.
     *
     * Note: do NOT flush FIFOs here.  This function is called from
     * tegra_spi_transfer_combined() with CS already asserted; a FIFO
     * flush mid-transaction would corrupt the SPI state machine.
     * FIFOs are flushed once in tegra_spi_transfer_combined() before
     * CS assertion.
     */
    spi_clear_status(handle);

    /*
     * Step 1: Configure COMMAND register for RX-only transfer (without GO yet).
     */
    cmd_reg = base_cmd;
    cmd_reg &= ~QSPI_CMD_PACKED;   /* Unpacked mode for byte transfers */
    cmd_reg &= ~QSPI_CMD_TX_EN;    /* TX_EN OFF for RX-only */
    cmd_reg |= QSPI_CMD_RX_EN;     /* Enable RX to capture MISO */
    spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

    /*
     * Step 2: Set DMA block size (number of packets - 1).
     * For RX-only, no TX FIFO fill needed.
     */
    spi_write32(handle, QSPI_DMA_BLK_SIZE_REG, len - 1);

    /*
     * Step 3: Set DMA_CTL for PIO mode - only IE_RX, NOT DMA_EN!
     */
    spi_write32(handle, QSPI_DMA_CTL_REG, QSPI_DMA_CTL_IE_RX);

    /*
     * Step 4: Start transfer by setting GO (PIO) bit.
     */
    cmd_reg |= QSPI_CMD_GO;
    spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

    /* Wait for transfer complete */
    res = spi_wait_ready(handle, QSPI_XFER_TIMEOUT_US);
    if (res != TEE_SUCCESS) {
        EMSG("RX transfer failed");
        goto err_cleanup;
    }

    /* Read data from RX FIFO */
    for (i = 0; i < len; i++) {
        timeout = 10000;  /* 10ms timeout */
        while ((spi_read32(handle, QSPI_FIFO_STATUS_REG) & QSPI_FIFO_STS_RX_FIFO_EMPTY) && timeout--) {
            udelay(1);
        }

        if (timeout == 0) {
            uint32_t fifo_sts = spi_read32(handle, QSPI_FIFO_STATUS_REG);
            EMSG("RX FIFO empty timeout at byte %u/%u, FIFO_STS=0x%08x", i, len, fifo_sts);
            res = TEE_ERROR_COMMUNICATION;
            goto err_cleanup;
        }

        rx_buf[i] = (uint8_t)spi_read32(handle, QSPI_RX_FIFO_REG);
    }

    /* Clear DMA_CTL after successful transfer */
    spi_write32(handle, QSPI_DMA_CTL_REG, 0);

    /* Clear GO and RX_EN bits - keep other bits including CS */
    cmd_reg &= ~(QSPI_CMD_GO | QSPI_CMD_RX_EN);
    spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

    return TEE_SUCCESS;

err_cleanup:
    spi_write32(handle, QSPI_DMA_CTL_REG, 0);
    cmd_reg &= ~(QSPI_CMD_GO | QSPI_CMD_RX_EN);
    spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);
    return res;
}

TEE_Result tegra_spi_transfer(struct tegra_spi_handle *handle,
                              uint8_t *data_buf,
                              uint32_t data_size,
                              uint8_t direction)
{
    TEE_Result res;
    uint32_t base_cmd;

    /* SECURITY: Validate parameters */
    if (!handle) {
        EMSG("NULL handle");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    if (!handle->initialized) {
        EMSG("Handle not initialized");
        return TEE_ERROR_BAD_STATE;
    }

    if (!data_buf) {
        EMSG("NULL data buffer");
        return TEE_ERROR_BAD_PARAMETERS;
    }

    if (data_size == 0 || data_size > QSPI_MAX_XFER_SIZE) {
        EMSG("Invalid data size: %u", data_size);
        return TEE_ERROR_BAD_PARAMETERS;
    }

    if (direction != QSPI_XFER_TX && direction != QSPI_XFER_RX) {
        EMSG("Invalid transfer direction: %u", direction);
        return TEE_ERROR_BAD_PARAMETERS;
    }

    mutex_lock(&spi_mutex);

    /* Read current COMMAND register as base for PIO operations */
    base_cmd = spi_read32(handle, QSPI_COMMAND_REG);

    /* Perform the transfer based on direction */
    if (direction == QSPI_XFER_TX) {
        res = spi_pio_write(handle, data_buf, data_size, base_cmd);
    } else {
        res = spi_pio_read(handle, data_buf, data_size, base_cmd);
    }

    if (res != TEE_SUCCESS) {
        /* Check for FIFO errors */
        if (spi_read32(handle, QSPI_FIFO_STATUS_REG) & QSPI_FIFO_STS_ERR) {
            EMSG("SPI FIFO error detected");
            spi_flush_fifos(handle);
        }
    }

    mutex_unlock(&spi_mutex);
    return res;
}

/*
 * NOTE: Removed tegra_spi_transfer_hw_flow() - it was dead code that used
 * QSPI Combined Sequence Mode registers (CMB_SEQ_CMD, CMB_SEQ_ADDR, etc.)
 * which don't exist on the standard SPI controller (tegra234-spi/tegra210-spi).
 *
 * The controller at 0x810c590000 is standard SPI per device tree, handled
 * by spi-tegra114.c in the kernel, NOT spi-tegra210-quad.c (QSPI).
 */

static const uint32_t tegra_spi_tpm_retry         = 50U;
static const uint32_t tegra_spi_fc_pio_timeout_us  = 10000U;   /* 10 ms per 1-byte PIO */
static const uint32_t tegra_spi_fc_total_timeout_us = 2000000U; /* 2 s absolute cap */

/**
 * @brief Perform SPI transfer for TPM using software flow control
 *
 * ALIGNED WITH KERNEL: tpm_tis_spi_main.c tpm_tis_spi_transfer_full()
 *
 * Key design principles from kernel:
 * 1. Single CS assertion for entire transaction (header + FC + data)
 * 2. Full-duplex header transfer, check last RX byte for early ready
 * 3. If not ready, poll with single-byte RX transfers until ready
 * 4. Immediately transfer data after ready detected
 * 5. 5μs delay after CS deassert (kernel spi_xfer.delay)
 *
 * TCG PTP SPI Flow Control (Section 6.4):
 * - TPM holds MISO LOW (wait state) until ready
 * - TPM drives MISO HIGH (bit 0 = 1) when ready
 * - Data transfer must begin on next clock cycle after ready
 */
TEE_Result tegra_spi_transfer_combined(struct tegra_spi_handle *handle,
                                       uint8_t *data_buf,
                                       uint32_t data_size,
                                       uint8_t cmd,
                                       uint32_t addr)
{
    TEE_Result res = TEE_SUCCESS;
    uint8_t header[4];
    uint8_t cmd_byte;
    uint32_t command1_reg;
    static uint32_t txn_counter = 0;
    uint32_t txn_num;
    /* Derive direction from cmd bit 7 per TCG PTP SPI spec */
    const bool is_rx = (cmd & 0x80U) != 0;

    /*
     * Kernel's def_command1_reg from probe (spi-tegra114.c line 1460):
     * tspi->def_command1_reg = SPI_M_S;
     */
    const uint32_t def_command1_reg = QSPI_CMD_M_S;

    /*
     * Flow control retry limit per TCG spec (tegra_spi_tpm_retry = 50 matches
     * kernel).  Each single-byte PIO transfer completes in ~8 µs on
     * the wire at 1 MHz, so use a short per-iteration timeout and cap
     * the total FC loop at 2 seconds to prevent pathological stalls
     * while holding spi_mutex.
     */

    /* SECURITY: Validate parameters */
    if (!handle || !handle->initialized) {
        return TEE_ERROR_BAD_PARAMETERS;
    }
    if (!data_buf && data_size > 0) {
        return TEE_ERROR_BAD_PARAMETERS;
    }
    if (data_size == 0 || data_size > QSPI_FIFO_DEPTH) {
        EMSG("data_size %u exceeds PIO FIFO depth %u", data_size, QSPI_FIFO_DEPTH);
        return TEE_ERROR_BAD_PARAMETERS;
    }

    mutex_lock(&spi_mutex);
    txn_num = ++txn_counter;

    DMSG("TXN %u: dir=%s addr=0x%06x size=%u",
         txn_num, is_rx ? "RD" : "WR", addr, data_size);

    /*
     * Step 1: Clear status and flush FIFOs BEFORE CS assertion
     */
    spi_clear_status(handle);
    spi_flush_fifos(handle);

    /*
     * Step 2: Configure COMMAND1 for TPM transfer
     * Per kernel tegra_spi_setup_transfer_one() lines 838-860
     */
    command1_reg = def_command1_reg;
    command1_reg |= (7U << QSPI_CMD_BIT_LENGTH_SHIFT);  /* 8-bit */
    command1_reg &= ~QSPI_CMD_MODE_MASK;               /* Mode 0 (CPOL=0, CPHA=0) */
    command1_reg &= ~QSPI_CMD_LSBIT_FE;                /* MSB first */
    command1_reg &= ~QSPI_CMD_BIDIROE;                 /* 4-wire SPI */
    command1_reg &= ~QSPI_CMD_PACKED;                  /* Unpacked mode */
    command1_reg |= QSPI_CMD_CS_SW_HW;                 /* Software CS control */

    /*
     * CRITICAL: Select correct chip select and set its polarity
     * Per kernel spi-tegra114.c:
     *   SPI_CS_SEL(x) = (x << 26)     - bits [27:26] select CS0-CS3
     *   SPI_CS_POL_INACTIVE(n) = (1 << (22+n)) - CSn inactive = high
     */
    command1_reg &= ~QSPI_CMD_CS_SEL_MASK;             /* Clear CS select bits */
    command1_reg |= ((handle->chip_select & 0x3U) << QSPI_CMD_CS_SEL_SHIFT);  /* Select CS */
    if (handle->cs_active_low) {
        command1_reg |= QSPI_CMD_CS_POL_INACTIVE(handle->chip_select);  /* CS inactive = high */
    } else {
        command1_reg &= ~QSPI_CMD_CS_POL_INACTIVE(handle->chip_select); /* CS inactive = low */
    }

    /*
     * Step 4: Assert CS
     * Kernel: tegra_spi_setup_transfer_one() line 884
     */
    if (handle->cs_active_low) {
        command1_reg &= ~QSPI_CMD_CS_SW_VAL;  /* Drive CS low (assert active-low) */
    } else {
        command1_reg |= QSPI_CMD_CS_SW_VAL;   /* Drive CS high (assert active-high) */
    }
    spi_write32(handle, QSPI_COMMAND_REG, command1_reg);

    /*
     * Step 5: Build and send TPM header (4 bytes, full-duplex)
     * Format per TCG PTP SPI spec and kernel tpm_tis_spi_main.c:
     *   byte[0]: direction (0x80=read) | (size-1)
     *   byte[1]: addr[23:16]  (always 0xD4 for TPM 2.0)
     *   byte[2]: addr[15:8]   (locality-qualified register)
     *   byte[3]: addr[7:0]
     */
    cmd_byte = (cmd & 0x80U) | ((data_size - 1U) & 0x7FU);
    header[0] = cmd_byte;
    header[1] = (uint8_t)((addr >> 16) & 0xFFU);
    header[2] = (uint8_t)((addr >> 8) & 0xFFU);
    header[3] = (uint8_t)(addr & 0xFFU);

    {
        uint32_t cmd_reg;
        uint32_t i;
        uint8_t rx_buf[4] = {0};
        bool tpm_ready = false;

        /* Configure for full-duplex header transfer */
        cmd_reg = command1_reg;
        cmd_reg |= QSPI_CMD_TX_EN | QSPI_CMD_RX_EN;
        spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

        /* Fill TX FIFO with 4-byte header */
        for (i = 0; i < 4; i++) {
            spi_write32(handle, QSPI_TX_FIFO_REG, header[i]);
        }

        /* Configure transfer: 4 bytes */
        spi_write32(handle, QSPI_DMA_BLK_SIZE_REG, 3);  /* 4-1 */
        spi_write32(handle, QSPI_DMA_CTL_REG, QSPI_DMA_CTL_IE_TX | QSPI_DMA_CTL_IE_RX);

        /* Start transfer */
        cmd_reg |= QSPI_CMD_PIO;
        spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

        /* Wait for completion */
        res = spi_wait_ready(handle, QSPI_XFER_TIMEOUT_US);
        if (res != TEE_SUCCESS) {
            EMSG("TXN %u: Header transfer failed", txn_num);
            goto exit_deassert_cs;
        }

        /* Read RX FIFO (received during header TX) */
        {
            uint32_t __maybe_unused fifo_sts = spi_read32(handle, QSPI_FIFO_STATUS_REG);
            uint32_t __maybe_unused rx_count = QSPI_RX_FIFO_FULL_COUNT(fifo_sts);

            DMSG("TXN %u: After header: FIFO_STS=0x%08x RX_COUNT=%u",
                 txn_num, fifo_sts, rx_count);
        }

        {
            uint32_t raw_fifo[4];
            for (i = 0; i < 4; i++) {
                raw_fifo[i] = spi_read32(handle, QSPI_RX_FIFO_REG);
                rx_buf[i] = (uint8_t)(raw_fifo[i] & 0xFFU);
            }

            DMSG("TXN %u: HDR TX=[%02x %02x %02x %02x] RX=[%02x %02x %02x %02x]",
                 txn_num, header[0], header[1], header[2], header[3],
                 rx_buf[0], rx_buf[1], rx_buf[2], rx_buf[3]);
            DMSG("TXN %u: HDR RAW FIFO=[0x%08x 0x%08x 0x%08x 0x%08x]",
                 txn_num, raw_fifo[0], raw_fifo[1], raw_fifo[2], raw_fifo[3]);
        }

        /*
         * Step 6: Check flow control
         * Per kernel tpm_tis_spi_flow_control():
         * Check byte[3] (last RX byte during header) for ready bit
         */
        if ((rx_buf[3] & 0x01) != 0) {
            tpm_ready = true;
            DMSG("TXN %u: TPM ready in header (rx[3]=0x%02x)", txn_num, rx_buf[3]);
        }

        /*
         * Step 7: Poll for ready if not already ready.
         * Per kernel tpm_tis_spi_flow_control(): single-byte RX-only
         * transfers until bit[0] = 1, up to tegra_spi_tpm_retry iterations.
         *
         * We also enforce an absolute wall-clock cap (tegra_spi_fc_total_timeout_us)
         * so a stuck controller cannot hold spi_mutex for 50 × 1 s.
         */
        if (!tpm_ready) {
            uint8_t fc_byte;
            uint32_t fc_elapsed = 0;

            DMSG("TXN %u: TPM not ready in header (rx[3]=0x%02x), polling FC...",
                 txn_num, rx_buf[3]);

            for (i = 0; i < tegra_spi_tpm_retry && fc_elapsed < tegra_spi_fc_total_timeout_us; i++) {
                spi_clear_status(handle);

                /* Configure RX-only transfer (1 byte) */
                cmd_reg = command1_reg;
                cmd_reg |= QSPI_CMD_RX_EN;
                cmd_reg &= ~QSPI_CMD_TX_EN;
                spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

                spi_write32(handle, QSPI_DMA_BLK_SIZE_REG, 0);  /* 1-1 */
                spi_write32(handle, QSPI_DMA_CTL_REG, QSPI_DMA_CTL_IE_RX);

                cmd_reg |= QSPI_CMD_PIO;
                spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

                res = spi_wait_ready(handle, tegra_spi_fc_pio_timeout_us);
                if (res != TEE_SUCCESS) {
                    EMSG("TXN %u: FC poll %u PIO timeout", txn_num, i);
                    goto exit_deassert_cs;
                }

                fc_elapsed += tegra_spi_fc_pio_timeout_us;

                {
                    uint32_t raw_fc = spi_read32(handle, QSPI_RX_FIFO_REG);
                    fc_byte = (uint8_t)(raw_fc & 0xFFU);

                    if ((fc_byte & 0x01) != 0) {
                        tpm_ready = true;
                        DMSG("TXN %u: TPM ready after %u FC polls (fc=0x%02x)",
                             txn_num, i + 1, fc_byte);
                        break;
                    }

                    if (i < 5 || i == tegra_spi_tpm_retry - 1) {
                        DMSG("TXN %u: FC poll[%u] = 0x%02x (raw=0x%08x)",
                             txn_num, i, fc_byte, raw_fc);
                    }
                }
            }

            if (!tpm_ready) {
                EMSG("TXN %u: TPM flow control timeout after %u polls (~%u us)",
                     txn_num, i, fc_elapsed);
                res = TEE_ERROR_TIMEOUT;
                goto exit_deassert_cs;
            }
        }

        /*
         * Step 8: Transfer data IMMEDIATELY after ready
         * This is critical - kernel does this in same spi_sync_locked() call
         */
        if (is_rx) {
            /*
             * CRITICAL: Clear RDY before starting data PIO transfer.
             * Same reason as FC polls - prevent stale RDY detection.
             */
            spi_clear_status(handle);

            /* RX-only transfer */
            cmd_reg = command1_reg;
            cmd_reg |= QSPI_CMD_RX_EN;
            cmd_reg &= ~QSPI_CMD_TX_EN;
            spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

            spi_write32(handle, QSPI_DMA_BLK_SIZE_REG, data_size - 1);
            spi_write32(handle, QSPI_DMA_CTL_REG, QSPI_DMA_CTL_IE_RX);

            cmd_reg |= QSPI_CMD_PIO;
            spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

            res = spi_wait_ready(handle, QSPI_XFER_TIMEOUT_US);
            if (res != TEE_SUCCESS) {
                EMSG("TXN %u: Data RX failed", txn_num);
                goto exit_deassert_cs;
            }

            /* Verify RX FIFO has expected data before reading */
            {
                uint32_t fifo_sts = spi_read32(handle, QSPI_FIFO_STATUS_REG);
                uint32_t rx_count = QSPI_RX_FIFO_FULL_COUNT(fifo_sts);

                DMSG("TXN %u: After data RX: FIFO_STS=0x%08x RX_COUNT=%u (expect %u)",
                     txn_num, fifo_sts, rx_count, data_size);

                if (rx_count == 0) {
                    EMSG("TXN %u: RX FIFO EMPTY after data transfer!", txn_num);
                    EMSG("  => Transfer completed but no data received");
                    EMSG("  => Check if RDY was stale (not cleared between sub-transfers)");
                }
            }

            /* Read data from RX FIFO - log raw 32-bit values for LA correlation */
            {
                uint32_t raw_data[4] = {0};
                for (i = 0; i < data_size; i++) {
                    raw_data[i < 4 ? i : 3] = spi_read32(handle, QSPI_RX_FIFO_REG);
                    data_buf[i] = (uint8_t)(raw_data[i < 4 ? i : 3] & 0xFFU);
                }

                DMSG("TXN %u: RX data[%u]=%s%02x%s%02x%s%02x%s%02x%s",
                     txn_num, data_size,
                     data_size >= 1 ? " " : "", data_size >= 1 ? data_buf[0] : 0,
                     data_size >= 2 ? " " : "", data_size >= 2 ? data_buf[1] : 0,
                     data_size >= 3 ? " " : "", data_size >= 3 ? data_buf[2] : 0,
                     data_size >= 4 ? " " : "", data_size >= 4 ? data_buf[3] : 0,
                     data_size > 4 ? " ..." : "");
                DMSG("TXN %u: RX RAW FIFO[%u]=%s0x%08x%s0x%08x%s0x%08x%s0x%08x",
                     txn_num, data_size,
                     data_size >= 1 ? " " : "", data_size >= 1 ? raw_data[0] : 0,
                     data_size >= 2 ? " " : "", data_size >= 2 ? raw_data[1] : 0,
                     data_size >= 3 ? " " : "", data_size >= 3 ? raw_data[2] : 0,
                     data_size >= 4 ? " " : "", data_size >= 4 ? raw_data[3] : 0);
            }
        } else {
            /* CRITICAL: Clear RDY before starting data TX PIO transfer */
            spi_clear_status(handle);

            /* TX-only transfer */
            cmd_reg = command1_reg;
            cmd_reg |= QSPI_CMD_TX_EN;
            cmd_reg &= ~QSPI_CMD_RX_EN;
            spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

            /* Fill TX FIFO */
            for (i = 0; i < data_size; i++) {
                spi_write32(handle, QSPI_TX_FIFO_REG, data_buf[i]);
            }

            spi_write32(handle, QSPI_DMA_BLK_SIZE_REG, data_size - 1);
            spi_write32(handle, QSPI_DMA_CTL_REG, QSPI_DMA_CTL_IE_TX);

            cmd_reg |= QSPI_CMD_PIO;
            spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

            res = spi_wait_ready(handle, QSPI_XFER_TIMEOUT_US);
            if (res != TEE_SUCCESS) {
                EMSG("TXN %u: Data TX failed", txn_num);
                goto exit_deassert_cs;
            }

            if (data_size >= 4) {
                DMSG("TXN %u: TX data=[%02x %02x %02x %02x ...]",
                     txn_num, data_buf[0], data_buf[1], data_buf[2], data_buf[3]);
            }
        }
    }

exit_deassert_cs:
    /*
     * Step 9: Deassert CS and cleanup.
     * Clear DMA_CTL first — error paths may jump here with IE_TX/IE_RX
     * still set.  Then deassert CS and restore the default command register
     * (per kernel tegra_spi_transfer_end() lines 1043-1061).
     */
    spi_write32(handle, QSPI_DMA_CTL_REG, 0);

    if (handle->cs_active_low) {
        command1_reg |= QSPI_CMD_CS_SW_VAL;   /* CS HIGH (deassert active-low) */
    } else {
        command1_reg &= ~QSPI_CMD_CS_SW_VAL;  /* CS LOW (deassert active-high) */
    }
    spi_write32(handle, QSPI_COMMAND_REG, command1_reg);

    spi_write32(handle, QSPI_COMMAND_REG, def_command1_reg);

    /*
     * Step 10: Post-transaction delay
     * Per kernel spi_xfer.delay = 5μs
     */
    udelay(5);

    DMSG("TXN %u: %s", txn_num, res == TEE_SUCCESS ? "OK" : "FAIL");

    mutex_unlock(&spi_mutex);
    return res;
}

/*
 * ============================================================================
 * OP-TEE Standard SPI Interface (spi.h) Implementation
 * ============================================================================
 */

/**
 * @brief Get the OP-TEE standard SPI ops structure
 */
const struct spi_ops *tegra_spi_get_ops(void)
{
    return &tegra_spi_ops;
}

/**
 * @brief Configure the SPI controller (standard interface)
 */
static void tegra_spi_op_configure(struct spi_chip *chip)
{
    struct tegra_spi_handle *handle = to_tegra_spi_handle(chip);

    if (!handle || !handle->initialized) {
        EMSG("Invalid handle in configure");
        return;
    }

    mutex_lock(&spi_mutex);
    spi_configure(handle);
    mutex_unlock(&spi_mutex);
}

/**
 * @brief Start SPI transaction - assert chip select (standard interface)
 */
static void tegra_spi_op_start(struct spi_chip *chip)
{
    struct tegra_spi_handle *handle = to_tegra_spi_handle(chip);

    if (!handle || !handle->initialized) {
        EMSG("Invalid handle in start");
        return;
    }

    tegra_spi_cs_assert(handle);
}

/**
 * @brief Perform 8-bit SPI transfer (standard interface)
 *
 * This implements simultaneous TX/RX as per the spi.h interface.
 * For TPM use, typically only TX or RX is used at a time.
 */
static enum spi_result tegra_spi_op_txrx8(struct spi_chip *chip, uint8_t *wdat,
                                          uint8_t *rdat, size_t num_pkts)
{
    struct tegra_spi_handle *handle = to_tegra_spi_handle(chip);
    TEE_Result res;
    size_t i;
    uint32_t cmd_reg;

    if (!handle || !handle->initialized) {
        EMSG("Invalid handle in txrx8");
        return SPI_ERR_CFG;
    }

    if (num_pkts == 0) {
        return SPI_OK;
    }

    if (num_pkts > QSPI_FIFO_DEPTH) {
        EMSG("txrx8: size %zu exceeds FIFO depth %u", num_pkts, QSPI_FIFO_DEPTH);
        return SPI_ERR_PKTCNT;
    }

    mutex_lock(&spi_mutex);
    /*
     * Full-duplex PIO transfer following the kernel sequence:
     * 1. Clear status and flush FIFOs
     * 2. Configure COMMAND (TX_EN | RX_EN, unpacked, 8-bit)
     * 3. Fill TX FIFO
     * 4. Set DMA_BLK_SIZE = num_pkts - 1
     * 5. Set DMA_CTL with IE_TX | IE_RX
     * 6. Set PIO bit to start
     * 7. Wait ready, drain RX FIFO
     */
    spi_clear_status(handle);
    spi_flush_fifos(handle);

    cmd_reg = spi_read32(handle, QSPI_COMMAND_REG);
    cmd_reg &= ~(QSPI_CMD_TX_EN | QSPI_CMD_RX_EN | QSPI_CMD_PACKED);
    cmd_reg |= QSPI_CMD_TX_EN | QSPI_CMD_RX_EN;
    spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

    for (i = 0; i < num_pkts; i++) {
        spi_write32(handle, QSPI_TX_FIFO_REG, wdat ? wdat[i] : 0xFFU);
    }

    spi_write32(handle, QSPI_DMA_BLK_SIZE_REG, (uint32_t)num_pkts - 1U);
    spi_write32(handle, QSPI_DMA_CTL_REG,
                QSPI_DMA_CTL_IE_TX | QSPI_DMA_CTL_IE_RX);

    cmd_reg |= QSPI_CMD_PIO;
    spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

    res = spi_wait_ready(handle, QSPI_XFER_TIMEOUT_US);
    if (res != TEE_SUCCESS) {
        EMSG("txrx8: transfer failed");
        spi_write32(handle, QSPI_DMA_CTL_REG, 0);
        cmd_reg &= ~QSPI_CMD_PIO;
        spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);
        mutex_unlock(&spi_mutex);
        return SPI_ERR_GENERIC;
    }

    for (i = 0; i < num_pkts; i++) {
        uint32_t val = spi_read32(handle, QSPI_RX_FIFO_REG);

        if (rdat) {
            rdat[i] = (uint8_t)(val & 0xFFU);
        }
    }

    spi_write32(handle, QSPI_DMA_CTL_REG, 0);
    cmd_reg &= ~(QSPI_CMD_PIO | QSPI_CMD_TX_EN | QSPI_CMD_RX_EN);
    spi_write32(handle, QSPI_COMMAND_REG, cmd_reg);

    mutex_unlock(&spi_mutex);
    return SPI_OK;
}

/**
 * @brief Perform 16-bit SPI transfer (standard interface)
 *
 * Note: TPM TIS over SPI uses 8-bit transfers, so this is
 * provided for interface completeness but not typically used.
 */
static enum spi_result tegra_spi_op_txrx16(struct spi_chip *chip, uint16_t *wdat,
                                           uint16_t *rdat, size_t num_pkts)
{
    struct tegra_spi_handle *handle = to_tegra_spi_handle(chip);

    if (!handle || !handle->initialized) {
        EMSG("Invalid handle in txrx16");
        return SPI_ERR_CFG;
    }

    /* TPM uses 8-bit transfers; 16-bit not implemented for TPM use case */
    EMSG("16-bit SPI transfer not supported for TPM");
    return SPI_ERR_CFG;
}

/**
 * @brief End SPI transaction - deassert chip select (standard interface)
 */
static void tegra_spi_op_end(struct spi_chip *chip)
{
    struct tegra_spi_handle *handle = to_tegra_spi_handle(chip);

    if (!handle || !handle->initialized) {
        EMSG("Invalid handle in end");
        return;
    }

    tegra_spi_cs_deassert(handle);
}

/**
 * @brief Flush SPI FIFOs (standard interface)
 */
static void tegra_spi_op_flushfifo(struct spi_chip *chip)
{
    struct tegra_spi_handle *handle = to_tegra_spi_handle(chip);

    if (!handle || !handle->initialized) {
        EMSG("Invalid handle in flushfifo");
        return;
    }

    mutex_lock(&spi_mutex);
    spi_flush_fifos(handle);
    mutex_unlock(&spi_mutex);
}
