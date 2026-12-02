/*
 * SPDX-FileCopyrightText: Copyright (c) 2023-2025 NVIDIA Corporation & AFFILIATES. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

//** Introduction
//
// The functions in this file are used for initialization of the interface to the
// MbedTLS library.

//** Defines and Includes

#include <Tpm.h>

#if defined(HASH_LIB_MBEDTLS) || defined(MATH_LIB_MBEDTLS) || defined(SYM_LIB_MBEDTLS)

//*** BnSupportLibInit()
// This does any initialization required by the support library.
LIB_EXPORT int BnSupportLibInit(void)
{
#if LIBRARY_COMPATIBILITY_CHECK
    BnMathLibraryCompatibilityCheck();
#endif
    return TRUE;
}

#if CRYPTO_LIB_REPORTING

#if defined(SYM_LIB_MBEDTLS)
//*** _crypto_GetSymImpl()
// Report the version of OpenSSL being used for symmetric crypto.
void _crypto_GetSymImpl(_CRYPTO_IMPL_DESCRIPTION* result)
{
    snprintf(result->name, sizeof(result->name), "MbedTLS");
    snprintf(result->version, sizeof(result->version), "3.6.0");
}
#endif // defined(SYM_LIB_MBEDTLS)

#if defined(HASH_LIB_MBEDTLS)
//*** _crypto_GetHashImpl()
// Report the version of OpenSSL being used for hashing.
void _crypto_GetHashImpl(_CRYPTO_IMPL_DESCRIPTION* result)
{
    snprintf(result->name, sizeof(result->name), "MbedTLS");
    snprintf(result->version, sizeof(result->version), "3.6.0");
}
#endif // defined(HASH_LIB_MBEDTLS)

//** BnGetImplementation()
// This function reports the underlying library being used for bignum operations.
void BnGetImplementation(_CRYPTO_IMPL_DESCRIPTION* result)
{
    snprintf(result->name, sizeof(result->name), "MbedTLS");
    snprintf(result->version, sizeof(result->version), "3.6.0");
}

#endif // CRYPTO_LIB_REPORTING

#endif // HASH_LIB_MBEDTLS || MATH_LIB_MBEDTLS || SYM_LIB_MBEDTLS
