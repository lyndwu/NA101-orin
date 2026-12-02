/*
 * SPDX-FileCopyrightText: Copyright (c) 2018-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef BASE__MODULE_ID_H
#define BASE__MODULE_ID_H
#define FSP__BASE__MODULE_ID_H                          1

#include <misc/macros.h>

/*
 * Module IDs are chosen so that when they are combined with a
 * subsystem's local errors, the resultant global value is a negative
 * (as in less than 0) value.
 */

START_RFD_BLOCK(MISRA, DEVIATE, Rule_2_5, "Approval: Bug 3175244, DR: SWE-FSP-013-SWSADR.docx",
                MISRA, DEVIATE, Directive_4_9, "Approval: Bug 200531995, DR: SWE-FSP-012-SWSADR.docx")
#define MODULE_ID_RTOS          0UL
#define MODULE_ID_FDT           1UL
#define MODULE_ID_COMMON        2UL
#define MODULE_ID_ABORT         3UL
#define MODULE_ID_ASSERT        4UL
#define MODULE_ID_VIC           5UL
#define MODULE_ID_TKE           6UL
#define MODULE_ID_WDT           7UL
#define MODULE_ID_WATCHDOG      8UL
#define MODULE_ID_I2C           9UL
#define MODULE_ID_HSP           10UL
#define MODULE_ID_AST           11UL
#define MODULE_ID_LIC           12UL
#define MODULE_ID_TCU           13UL
#define MODULE_ID_SMATH         14UL
#define MODULE_ID_UART          15UL
#define MODULE_ID_GPCDMA        16UL
#define MODULE_ID_GPIO          17UL
#define MODULE_ID_SPI           18UL
#define MODULE_ID_CAR           19UL
#define MODULE_ID_COMB_UART     20UL
#define MODULE_ID_AODMIC        21UL
#define MODULE_ID_ADCC          22UL
#define MODULE_ID_SHA_NVRISCV   23UL
#define MODULE_ID_SCP           24UL
#define MODULE_ID_UTC           25UL
#define MODULE_ID_CPL_NVRISCV   26UL
#define MODULE_ID_IOPMP         27UL


#define MODULE_ID_APPLICATION   64UL

/*
 * Error ID manipulation
 *
 * Note: These can't use the BIT manipulation macros because the compiler
 * will complain about shifts being out of range when used as an initializer
 * index in an array.
 *
 * Negation is equivalent to 2's compliment conversion: -(val) = ~(val) + 1
 */
START_RFD_BLOCK(MISRA, DEVIATE, Rule_20_10, "Approval: Bug 200532008, DR: SWE-FSP-035-SWSADR.docx")
#define MODULE_ERROR_SIZE               (24UL)
#define MODULE_ERROR_ID(_id_)           (((uint32_t)(MODULE_ID_##_id_)) << MODULE_ERROR_SIZE)
#define MODULE_ERROR_VAL(_id_, _code_)  (MODULE_ERROR_ID(_id_) | (uint32_t)(_code_))

#if (!defined(PROJECT_BAREMETAL))
// RTOS requires error codes to be negative
// NOTE: Does LittleKernel need to be included here as well?
#define MODULE_ERROR(_id_, _code_)      ((error_t)-(int32_t)MODULE_ERROR_VAL(_id_, _code_))
#define MODULE_ERROR_CODE_MASK          ((1UL << MODULE_ERROR_SIZE) - 1UL)
#define MODULE_ERROR_ID_MASK            ((1UL << (32UL - MODULE_ERROR_SIZE)) - 1UL)
#define MODULE_ERROR_CODE(_err_)        (((uint32_t)(-(_err_))) & MODULE_ERROR_CODE_MASK)
#define MODULE_ERROR_MODULE(_err_)      ((((uint32_t)(-(_err_))) >> MODULE_ERROR_SIZE) & MODULE_ERROR_ID_MASK)
#else
// Error codes that do not have to be SafeRTOS compatible
#define MODULE_ERROR(_id_, _code_)      ((error_t)MODULE_ERROR_VAL(_id_, _code_))
#define MODULE_ERROR_CODE_MASK          ((1UL << MODULE_ERROR_SIZE) - 1UL)
#define MODULE_ERROR_ID_MASK            ((1UL << (32UL - MODULE_ERROR_SIZE)) - 1UL)
#define MODULE_ERROR_CODE(_err_)        (((uint32_t)(_err_)) & MODULE_ERROR_CODE_MASK)
#define MODULE_ERROR_MODULE(_err_)      ((((uint32_t)(_err_)) >> MODULE_ERROR_SIZE) & MODULE_ERROR_ID_MASK)
#endif

END_RFD_BLOCK(MISRA, DEVIATE, Rule_2_5, "Approval: Bug 3175244, DR: SWE-FSP-013-SWSADR.docx",
              MISRA, DEVIATE, Rule_20_10, "Approval: Bug 200532008, DR: SWE-FSP-035-SWSADR.docx",
              MISRA, DEVIATE, Directive_4_9, "Approval: Bug 200531995, DR: SWE-FSP-012-SWSADR.docx")

#endif /* BASE__MODULE_ID_H */
