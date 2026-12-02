/*
 * SPDX-FileCopyrightText: Copyright (c) 2023-2025 NVIDIA Corporation & AFFILIATES. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef    _BN_TO_MBEDTLS_SUPPORT_FP_H_
#define    _BN_TO_MBEDTLS_SUPPORT_FP_H_

#if defined(HASH_LIB_MBEDTLS) || defined(MATH_LIB_MBEDTLS) || defined(SYM_LIB_MBEDTLS)

//*** BnSupportLibInit()
// This does any initialization required by the support library.
LIB_EXPORT int BnSupportLibInit(void);

#endif // HASH_LIB_MBEDTLS || MATH_LIB_MBEDTLS || SYM_LIB_MBEDTLS

#endif  // _BN_TO_MBEDTLS_SUPPORT_FP_H_
