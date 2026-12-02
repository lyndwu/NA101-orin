/*
 * SPDX-FileCopyrightText: Copyright (c) 2023-2025 NVIDIA Corporation & AFFILIATES. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

//** Introduction
// This file contains the structure definitions used for ECC in the MbedTLS
// version of the code. These definitions would change, based on the library.
// The ECC-related structures that cross the TPM interface are defined
// in TpmTypes.h
//

#ifndef _BN_TO_MBEDTLS_MATH_H_
#define _BN_TO_MBEDTLS_MATH_H_

#ifndef BN_MATH_LIB_DEFINED
#define BN_MATH_LIB_DEFINED

#define BN_MATH_LIB_MBEDTLS
#define MATH_LIB_MBEDTLS

#include <tomcrypt_private.h>
#include <mbedtls/bignum.h>

#define MPI_VAR(name)                                       \
        mbedtls_mpi     _##name;                            \
        mbedtls_mpi     *name = MpiInitialize(&_##name);

// Allocate a mbedtls_mpi and initialize with the values in a mbedtls_mpi* initializer
#define MPI_INITIALIZED(name, initializer)                  \
        MPI_VAR(name);                                      \
        BnToMbedtls(name, initializer);

#define MPI_FREE(name)                                      \
        mbedtls_mpi_free(name);

#define POINT_CREATE(name, initializer)                     \
        ecc_point   *name = EcPointInitialized(initializer);

#define POINT_DELETE(name)                                  \
        EcPointFree(name);                                  \
        name = NULL;

// Note that this declaration results in Crypt_EccCurve being a pointer (and the
// usual usage oc Crypt_EccCurve* being a pointer-to-a-pointer). The extra
// indirection is allows CRYPT_CURVE_TYPE(b) to have consistent behavior so each
// sub-library doesn't need to implement separate CRYPT_CURVE_INITIALIZED macros, and
// it would be wasteful to create copies of the full TPMBN_ECC_CURVE_CONSTANTS
// structure for each usage.
typedef const TPMBN_ECC_CURVE_CONSTANTS*    bigCurveData;

TPM_INLINE const TPMBN_ECC_CURVE_CONSTANTS* AccessCurveConstants(const bigCurveData* E)
{
    return *E;
}

// This definition would change if there were something to report
#define MathLibSimulationEnd()

#endif // BN_MATH_LIB_DEFINED
#endif // _BN_TO_MBEDTLS_MATH_H_
