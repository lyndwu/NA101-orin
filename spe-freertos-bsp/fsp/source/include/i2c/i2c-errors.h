/*
 * SPDX-FileCopyrightText: Copyright (c) 2019-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef I2C__I2C_ERRORS_H
#define I2C__I2C_ERRORS_H
#define FSP__I2C__I2C_ERRORS_H                          1

/* Compiler headers */

/* Early FSP headers */
#include <misc/ct-assert.h>

/* Hardware headers */

/* Late FSP headers */
#include <base/module-id.h>	// IWYU pragma: export
                                // IWYU pragma: no_include "base/module-id.h"
#include <misc/macros.h>        // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Module-specific FSP headers */

/** @file i2c-errors.h */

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
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")
#endif

/**
 * @defgroup I2C_ERRORS Error IDs for I2C specific failures
 *
 * @brief Defines I2C unit specific errors.
 * @{
 */
/** Arbitration error happened during data transfer. */
#define E_I2C_ARB_LOST                   MODULE_ERROR(I2C, 1UL)
/** Slave device has not acknowledged the transfer. */
#define E_I2C_NACK                       MODULE_ERROR(I2C, 2UL)
/** IO error happened during I2C function execution. */
#define E_I2C_IO                         MODULE_ERROR(I2C, 3UL)
/** HW specific operations are invalid. */
#define E_I2C_INVALID_OPS                MODULE_ERROR(I2C, 4UL)
/** RX Fifo underflow during a transaction. */
#define E_I2C_RX_FIFO_UNDERFLOW          MODULE_ERROR(I2C, 5UL)
/** TX Fifo overflow during a transaction. */
#define E_I2C_TX_FIFO_OVERFLOW           MODULE_ERROR(I2C, 6UL)
/** msg complete signal failed. */
#define E_I2C_EVENT_SIGNAL_FAIL          MODULE_ERROR(I2C, 7UL)
/** I2C SCL HW bus line is busy. */
#define E_I2C_SCL_BUSY                   MODULE_ERROR(I2C, 8UL)
/** I2C SDA HW bus line is busy. */
#define E_I2C_SDA_BUSY                   MODULE_ERROR(I2C, 9UL)
/** I2C HW bus line is busy. Transaction in progress. */
#define E_I2C_BUS_BUSY                   MODULE_ERROR(I2C, 10UL)
/** Stale data present in FIFOs */
#define E_I2C_FIFO_STATUS                MODULE_ERROR(I2C, 11UL)
/** Stale interrupt from previous transfer */
#define E_I2C_STALE_INT                  MODULE_ERROR(I2C, 12UL)
/** Transfer complete IRQ before actual data transfer */
#define E_I2C_XFER_COMPLETE              MODULE_ERROR(I2C, 13UL)
/** SW mismatch in data length and data buffer */
#define E_I2C_RX_FIFO_ERROR              MODULE_ERROR(I2C, 14UL)
/** @} */

#endif
