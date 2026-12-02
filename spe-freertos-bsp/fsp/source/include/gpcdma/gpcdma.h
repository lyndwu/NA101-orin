/*
 * SPDX-FileCopyrightText: Copyright (c) 2020-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef GPCDMA__GPCDMA_H
#define GPCDMA__GPCDMA_H
#define FSP__GPCDMA__GPCDMA_H                      1

/**
 * @file gpcdma.h
 * @brief functions for performing DMA operations.
 */

/* Compiler headers */
#include <stdbool.h>
#include <stdint.h>
                                        // IWYU pragma: no_include <errno.h>

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <error/common-errors.h>        // for error_t, FSP__ERROR__COMMON...
#include <misc/macros.h>                // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/*
 * Compile-time check for FSP header files
 *   Each FSP header file contains a signature unique to that file, and the
 *   FSP project.  The CT_ASSERT macro (contained in misc/ct-assert.h) can
 *   check for this signature.  If it does not exist, then the build will
 *   abort.
 *
 *   This is a trap for projects which have their own include files of the
 *   same names, but different contents.  This trap ensures that only the
 *   files from the FSP project, are built into the FSP source code.
 */
#ifndef DOXYGEN_SHOULD_SKIP_THIS
CT_ASSERT(FSP__ERROR__COMMON_ERRORS_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
#endif

/*
 * These values will be returned by DMA driver function which initiated DMA
 * transfers. For asynchronous transfers, the value returned represents the
 * status of submitting the request to the hardware. For synchronous
 * transfers, the value returned represents the overall status of the
 * transaction.
 *
 * For asynchronous transfers, these values will also be passed to the caller-
 * supplied completion callback.
 *
 *                Ret async    Ret sync    Async callback
 * NOT_INITIATED: Y            Y           N
 * EXECUTING:     Y            N           N
 * COMPLETE:      N            Y           Y
 * ABORTED:       N            N           Y
 * TIMEOUT:       N            Y           N
 *
 */
typedef uint32_t dma_status;

/**
 * @defgroup DMA transfer completion status
 * @{
 */
/** DMA transfer not initiated */
#define DMA_STATUS_NOT_INITIATED    0x0UL
/** DMA transfer is in progress */
#define DMA_STATUS_EXECUTING        0x1UL
/** DMA transfer completed */
#define DMA_STATUS_COMPLETE         0x2UL
/** DMA transfer aborted */
#define DMA_STATUS_ABORTED          0x3UL
/** DMA transfer timeout */
#define DMA_STATUS_TIMEOUT          0x4UL
/** @} */

/*
 * The function is called whenever a DMA transfer has completed.
 *
 *param[in] callback_param 	A copy of a value passed to the DMA driver function
 * 								that initiated the transfer. Clients may used this
 *								to pass context to the DMA completion callback.
 *param[in ]status Status of the transfer.
 *
 *return None
 */

typedef void dma_callback(void *callback_param, dma_status status);

/* Supported DMA transfer combinations */
typedef uint32_t gpcdma_transfer_direction;


/**
 * @defgroup Supported DMA transfer direction
 * @{
 */
/** Memory to IO transfer */
#define GPCDMA_XFER_DIR_MEM_TO_IO   0x0UL
/**	IO to memory transfer */
#define GPCDMA_XFER_DIR_IO_TO_MEM   0x1UL
/**	Memory to memory transfer */
#define GPCDMA_XFER_DIR_MEM_TO_MEM  0x2UL
/** @} */

/* Supported IO bus widths for DMA transfers */
typedef uint32_t gpcdma_bus_width;

/**
 * @defgroup IO bus widths for DMA transfers
 * @{
 */
/** IO bus width is 8 bit */
#define GPCDMA_IO_BUS_WIDTH_8       0x0UL
/** IO bus width is 16 bit */
#define GPCDMA_IO_BUS_WIDTH_16      0x1UL
/** IO bus width is 32 bit */
#define GPCDMA_IO_BUS_WIDTH_32      0x2UL
/** @} */

#ifndef DOXYGEN_SHOULD_SKIP_THIS
#endif

/**
 * @struct gpcdma_xfer
 * @brief GPCDMA transfer structure
 *
 * @{
 */
typedef struct gpcdma_xfer {
	/** A valid gpcdma_transfer_direction value */
    gpcdma_transfer_direction  direction;
	/** IO buswidth. A valid gpcdma_bus_width value */
    gpcdma_bus_width           bus_width;
	/** The number of words to transfer in each burst. Valid for both tx/rx transfers */
    uint32_t                   burst_size;
	/** The source address to read from */
    uint64_t                   src_addr;
	/** The number of word transfers to make before wrapping
	 * the src address. 0 represents no wrap. Legal values for
	 * io addr wrap are 2^n with n from 0 through 6. Legal values
	 * for mc addr wrap are 2^n with n from 5 through 11
	 */
    uint32_t                   src_addr_wrap;
	/** The target address to write to */
    uint64_t                   dst_addr;
	/** The number of word transfers to make before wrapping
	 * the mc address. 0 represents no wrap. Legal values for
	 * io addr wrap are 2^n with n from 0 through 6.
	 */
    uint32_t                   dst_addr_wrap;
	/** Used in continuous mode, callback will be called at
	 * every period_len byte transfers. It has to be word
	 * aligned and value must be in bytes
	 */
    uint32_t                   period_len;
	/** The number of bytes to be transferred. The value must
	 * be word aligned. If continuous mode is used, this value
	 * must be multiple of period_len parameter
	 */
    uint32_t                   xfer_count;
	/** Timeout for synchronous transfers */
    uint32_t                   timeout;
	/** A function to execute once the transfer is done.
	 * Callback is valid only for asynchronous transfers.
	 */
    dma_callback               *callback;
	/** Data to be passed as context to the callback function */
    void                       *callback_param;
	/** HW specific slave request select value. Used for both
	 * rx/tx transfers.
	 */
    uint8_t                    slave_req;
	/** Source stream id */
    uint8_t                    src_sid;
	/** Destination stream id */
    uint8_t                    dst_sid;
	/** Use rx/tx slave request or not */
    bool                       en_flow_ctrl;
	/** Execute a synchronous transfer or not.
	 * If true, wait till DMA transfer is done and return status.
	 * If false, return after starting DMA transfer and execute
	 * the provided callback upon transfer completion.
	 */
    bool                       synchronous;
	/** Set the DMA continuous transfer mode. This option is
	 * mutually exclusive with synchronous option above.
	 */
    bool                       continuous;
}gpcdma_xfer;
/** @} */

/* The identity of GPCDMA controller instance */
// IWYU pragma: no_forward_declare gpcdma_id_s
struct gpcdma_id_s;

/**
 * @brief global initialization of the GPCDMA controller.
 *
 * @pre None
 *
 * @param[in] id        DMA controller context
 *
 * @retval E_SUCCESS                        indicates success
 * @retval E_GPCDMA_NULL_PTR                invalid id paramter passed
 * @retval E_GPCDMA_INVALID_PARAM           invalid controller base address
 * @retval E_GPCDMA_PORT_INIT_FAIL          port specific init failed
 * @retval E_GPCDMA_PORT_CHAN_SETUP_FAIL    port specific channel setup failed
 */
error_t gpcdma_init(struct gpcdma_id_s *id);

/**
 * @brief Execute DMA transfer on the specified channel.
 *
 * For synchronous transfers, transfer status would be returned.
 * For asynchronous transfers, provided callback would be executed upon
 * transfer completion.
 *
 * @pre the function gpcdma_init() has been called
 *
 * @param[in] id        DMA controller context
 * @param[in] chan_num  DMA channel id of the controller
 * @param[in] xfer      DMA transfer details
 *
 * @retval E_SUCCESS                     indicates success
 * @retval E_GPCDMA_NULL_PTR             invalid id paramter passed
 * @retval E_GPCDMA_INVALID_PARAM        invalid DMA channel id
 * @retval E_GPCDMA_CHAN_BUSY            DMA channel is busy
 * @retval E_GPCDMA_INVALID_XFER_DIR     invalid transfer direction
 * @retval E_GPCDMA_NO_CALLBACK_ASYNC    No callback provided for asynchrous
 *                                       transfer
 * @retval E_GPCDMA_INVALID_XFER_SIZE    invalid transfer size
 * @retval E_GPCDMA_INVALID_XFER_SIZE_IO invalid transfer size for IO<->MEM
 * @retval E_GPCDMA_UNALIGNED_SRC        unaligned source address
 * @retval E_GPCDMA_UNALIGNED_DST        unaligned destination address
 * @retval E_GPCDMA_INVALID_FC_REQ_ID    invalid flow control slave request id
 * @retval E_GPCDMA_INVALID_ADDR_WRAP    invalid source/dest address wrap
 * @retval E_GPCDMA_PORT_SYNC_TIMEOUT    timed out for synchronous transfers
 */
error_t gpcdma_transfer(const struct gpcdma_id_s *id,
                        uint32_t chan_num,
                        struct gpcdma_xfer const *xfer);

/**
 * @brief get transferred size of the transfer in progress
 *
 * This function is used to fetch the number of bytes transferred
 * successfully using DMA.
 *
 * @pre the function gpcdma_init() has been called
 *
 * @param[in]  id         DMA controller context
 * @param[in]  chan_num   DMA channel id of the controller
 * @param[out] xfer_count Total bytes transferred so far
 *
 * @retval E_SUCCESS indicates successful DMA transfer
 * @retval E_GPCDMA_NULL_PTR indicates invalid id parameter passed
 * @retval E_GPCDMA_INVALID_PARAM indicates invalid DMA channel id
 * @retval E_GPCDMA_INVALID_XFER_MODE indicates invalid transfer mode
 * @retval E_GPCDMA_CHAN_BUSY indicates DMA channel is busy
 * @retval E_GPCDMA_INVALID_XFER_DIR indicates invalid transfer direction
 * @retval E_GPCDMA_NO_CALLBACK_ASYNC indicates No callback provided for asynchronous transfer
 * @retval E_GPCDMA_INVALID_XFER_SIZE indicates invalid transfer size
 * @retval E_GPCDMA_INVALID_XFER_SIZE_IO indicates invalid transfer size for IO<->MEM
 * @retval E_GPCDMA_UNALIGNED_SRC indicates unaligned source address
 * @retval E_GPCDMA_UNALIGNED_DST indicates unaligned destination address
 * @retval E_GPCDMA_INVALID_FC_REQ_ID indicates invalid flow control slave request id
 * @retval E_GPCDMA_INVALID_ADDR_WRAP indicates invalid source/destination address wrap
 * @retval E_GPCDMA_PORT_SYNC_TIMEOUT indicates timed out for synchronous transfers

 */
error_t gpcdma_get_bytes_xferred(const struct gpcdma_id_s *id,
                                 uint32_t chan_num,
                                 uint64_t *xfer_count);

/**
 * @brief Abort the DMA transfer in progress.
 *
 * This function is used to abort the ongoing transfer on a dma channel.
 *
 * @pre the function gpcdma_init() has been called
 *
 * @param[in] id        DMA controller context
 * @param[in] chan_num  DMA channel id of the controller
 *
 * @retval E_SUCCESS                        indicates success
 * @retval E_GPCDMA_NULL_PTR                invalid id paramter passed
 * @retval E_GPCDMA_INVALID_PARAM           invalid controller base address
 */
error_t gpcdma_abort(const struct gpcdma_id_s *id,
                     uint32_t chan_num);

/**
 * @brief GPCDMA channel irq handler.
 *
 * This function gets called whenever a DMA transfer is completed.
 *
 * @pre the function gpcdma_init() has been called
 *
 * @param[in] data pointer for GPCDMA channel context.
 *
 * @return None
 */
void gpcdma_chan_irq(void *data);

#endif
