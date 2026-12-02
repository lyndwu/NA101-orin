/*
 * SPDX-FileCopyrightText: Copyright (c) 2023-2025 NVIDIA Corporation & AFFILIATES. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _TPM_TO_MBEDTLS_MATH_FP_H_
#define _TPM_TO_MBEDTLS_MATH_FP_H_

#ifdef MATH_LIB_MBEDTLS

//*** BnFromMbedtls()
// This function converts a mbedtls_mpi to a TPM bignum. In this implementation
// it is assumed that Mbedtls used the same format for a big number as does the
// TPM -- an array of native-endian words in little-endian order.
void BnFromMbedtls(bigNum bn, mbedtls_mpi *mbedBn);

//*** BnToMbedtls()
// This function converts a TPM bignum to a mbedtls_mpi, and has the same
// assumptions as made by BnFromMbedtls()
void BnToMbedtls(mbedtls_mpi *toInit, bigConst initializer);

//*** MpiInitialize()
// This function initializes an Mbedtls mbedtls_mpi.
mbedtls_mpi* MpiInitialize(mbedtls_mpi *toInit);

#if LIBRARY_COMPATIBILITY_CHECK
//** MathLibraryCompatibilityCheck()
// This function is only used during development to make sure that the library
// that is being referenced is using the same size of data structures as the TPM.
BOOL MathLibraryCompatibilityCheck(void);
#endif

//*** BnModMult()
// Does multiply and divide returning the remainder of the divide.
LIB_EXPORT BOOL BnModMult(bigNum result, bigConst op1, bigConst op2, bigConst modulus);

//*** BnMult()
// Multiplies two numbers
LIB_EXPORT BOOL BnMult(bigNum result, bigConst multiplicand, bigConst multiplier);

//*** BnDiv()
// This function divides two bigNum values. The function returns FALSE if
// there is an error in the operation.
LIB_EXPORT BOOL BnDiv(bigNum quotient, bigNum remainder, bigConst dividend, bigConst divisor);

#if ALG_ECC
//*** PointFromMbedtls()
// Function to copy the point result from a mbedtls_mpi to a bigNum
void PointFromMbedtls(bigPoint pOut, ecc_point *pIn);

//*** PointToMbedtls()
// Function to copy the point result from a bigNum to a mbedtls_mpi
void PointToMbedtls(ecc_point *pOut, pointConst pIn);

#endif // TPM_ALG_ECC
#endif // MATH_LIB_MBEDTLS

#endif // _TPM_TO_MBEDTLS_MATH_FP_H_
