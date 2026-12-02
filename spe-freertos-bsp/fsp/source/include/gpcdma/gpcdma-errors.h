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

#ifndef GPCDMA__GPCDMA_ERRORS_H
#define GPCDMA__GPCDMA_ERRORS_H
#define FSP__GPCDMA__GPCDMA_ERRORS_H                          1

/* Compiler headers */

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
// IWYU pragma: no_include "base/module-id.h"
#include <base/module-id.h>         // IWYU pragma: export
#include <misc/macros.h>            // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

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
CT_ASSERT(FSP__BASE__MODULE_ID_H, "Header file missing or invalid.")
#endif

/**
 * @defgroup GPCDMA error macros
 * @{
 */
/** Error value returned for NULL pointer */
#define E_GPCDMA_NULL_PTR               MODULE_ERROR(GPCDMA, 0UL)
/** Error value returned for invalid input parameter */
#define E_GPCDMA_INVALID_PARAM          MODULE_ERROR(GPCDMA, 1UL)
/** Error value returned for invalid transfer direction */
#define E_GPCDMA_INVALID_XFER_DIR       MODULE_ERROR(GPCDMA, 2UL)
/**	Error value returned requested channel is busy */
#define E_GPCDMA_CHAN_BUSY              MODULE_ERROR(GPCDMA, 3UL)
/**	Error value returned for invalid callback function in asynchronous transfer mode */
#define E_GPCDMA_NO_CALLBACK_ASYNC      MODULE_ERROR(GPCDMA, 4UL)
/**	Error value returned for invalid transfer size */
#define E_GPCDMA_INVALID_XFER_SIZE      MODULE_ERROR(GPCDMA, 5UL)
/**	Error value returned for invalid IO	transfer size */
#define E_GPCDMA_INVALID_XFER_SIZE_IO   MODULE_ERROR(GPCDMA, 6UL)
/**	Error value returned for unaligned source address */
#define E_GPCDMA_UNALIGNED_SRC          MODULE_ERROR(GPCDMA, 7UL)
/** Error value returned for unaligned destination address */
#define E_GPCDMA_UNALIGNED_DST          MODULE_ERROR(GPCDMA, 8UL)
/** Error value returned for invalid FC request ID */
#define E_GPCDMA_INVALID_FC_REQ_ID      MODULE_ERROR(GPCDMA, 9UL)
/** Error value returned for invalid address wrap */
#define E_GPCDMA_INVALID_ADDR_WRAP      MODULE_ERROR(GPCDMA, 10UL)
/** Error value returned for transfer timeout in synchronous transfer mode */
#define E_GPCDMA_PORT_SYNC_TIMEOUT      MODULE_ERROR(GPCDMA, 11UL)
/** Error value returned for failure in port initialize */
#define E_GPCDMA_PORT_INIT_FAIL         MODULE_ERROR(GPCDMA, 12UL)
/** Error value returned for failure in port channel initialize */
#define E_GPCDMA_PORT_CHAN_SETUP_FAIL   MODULE_ERROR(GPCDMA, 13UL)
/** Error value returned when GPCDMA is not initialized */
#define E_GPCDMA_NOT_INITED             MODULE_ERROR(GPCDMA, 14UL)
/** Error value returned when requested channel is busy */
#define E_GPCDMA_CHAN_NOT_BUSY          MODULE_ERROR(GPCDMA, 15UL)
/** Error value returned for invalid transfer mode */
#define E_GPCDMA_INVALID_XFER_MODE      MODULE_ERROR(GPCDMA, 16UL)
/** Error value returned for queue allocation failure */
#define E_GPCDMA_QUEUE_ALLOC_FAIL       MODULE_ERROR(GPCDMA, 17UL)
/** Error value returned for queue operation failure */
#define E_GPCDMA_QUEUE_OP_FAIL          MODULE_ERROR(GPCDMA, 18UL)
/** Error value returned for continuous mode operation failure */
#define E_GPCDMA_CONT_MODE_OP_FAIL      MODULE_ERROR(GPCDMA, 19UL)
/** @} */

#endif  /* GPCDMA__GPCDMA_ERRORS_H */
