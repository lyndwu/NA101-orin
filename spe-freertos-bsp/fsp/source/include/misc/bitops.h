/*
 * SPDX-FileCopyrightText: Copyright (c) 2016-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 */

#ifndef MISC__BITOPS_H
#define MISC__BITOPS_H
#define FSP__MISC__BITOPS_H                             1

#ifndef __ASSEMBLER__
/* Compiler headers */
#include <stdint.h>
#include <stdbool.h>

/* Early FSP headers */

/* Hardware headers */
#include <misc/ct-assert.h>
#include <misc/macros.h>         // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

/* Late FSP headers */

/* Module-specific FSP headers */

#ifndef DOXYGEN_SHOULD_SKIP_THIS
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
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")

/**
 * @file bitops.h
 * @brief functions and macros that provide bit manipulation support.
 */
#endif /* DOXYGEN_SHOULD_SKIP_THIS */

/**
 * @file bitops.h
 * @brief functions and macros that provide bit manipulation support.
 */

/**
 * @brief define a bit mask for the 16-bit value
 *
 * This macro will set a bit represented by the bit-index in a half word.
 *
 * @param[in] \_b\_ 16-bit immediate value [0, UINT16_MAX]
 *
 * @retval 16-bit value with the input bit-index set to 1.
 */
#define BIT16(_b_)  ((uint16_t)(((uint16_t)1U) << (_b_)))

/**
 * @brief define a bit mask for the 16-bit value
 *
 * This macro will set a bit represented by the bit-index in a half word.
 *
 * @param[in] varbit 16-bit variable [0, UINT16_MAX]
 *
 * @retval 16-bit value with the input bit-index set to 1.
 */
static inline uint16_t BIT16_FN(uint16_t varbit)
{
    uint16_t retval = 0U;
    if(varbit < 16U) {
        retval = (uint16_t)((uint16_t)1U << varbit);
    }
    return retval;
}

/**
 * @brief create bit mask of a specific field in a 16-bit value
 *
 * This macro will create the bit mask of a field specified by msb and lsb
 * indices in a 16-bit value.
 *
 * @param[in] \_msb\_ msb index [0, UINT16_MAX]
 * @param[in] \_lsb\_ lsb index [0, UINT16_MAX]
 *
 * @retval bit mask of the field specified by msb and lsb indices.
 */
#define MASK16(_msb_, _lsb_)                                                    \
    (((uint16_t)(BIT16(_msb_) - (uint16_t)1U) | BIT16(_msb_)) &                 \
     ((uint16_t)~(BIT16(_lsb_) - (uint16_t)1U)))

/**
 * @brief Extract a field specified by start and end bit in a 16-bit value
 *
 * This macro will extract the bit-field specified by msb and lsb
 * indices in a 16-bit value.
 *
 * @param[in] \_x\_ 16-bit value [0, UINT16_MAX]
 * @param[in] \_msb\_ msb index [0, UINT16_MAX]
 * @param[in] \_lsb\_ lsb index [0, UINT16_MAX]
 * @param[in] \_type\_ return data type
 *
 * @retval field specified by [msb, lsb] casted to return data type.
 */
#define EXTRACT16(_x_, _msb_, _lsb_, _type_)                                    \
    ((_type_)((_type_)((_x_) & MASK16(_msb_, _lsb_)) >> (_lsb_)))

/**
 * @brief Write to a specific field in a 16-bit value
 *
 * This macro will write to a bit-field specified by msb and lsb
 * indices in a 16-bit value.
 *
 * @param[in] \_x\_ 16-bit value [0, UINT16_MAX]
 * @param[in] \_msb\_ msb index [0, UINT16_MAX]
 * @param[in] \_lsb\_ lsb index [0, UINT16_MAX]
 * @param[in] \_value\_ value to be written to the specific field
 *
 * @retval 16-bit value with the modified field specified by msb and lsb indices.
 */
#define INSERT16(_x_, _msb_, _lsb_, _value_)                                    \
    ((((uint16_t)_x_) & ((uint16_t)~MASK16(_msb_, _lsb_)))                      \
     | ((((uint16_t)_value_) << _lsb_) & MASK16(_msb_, _lsb_)))

/**
 * @brief define a bit mask for the 32-bit value
 *
 * This macro will set a bit represented by the bit-index in a word.
 *
 * @param[in] \_b\_ 32-bit immediate value [0, UINT32_MAX]
 *
 * @retval 32-bit value with the input bit-index set to 1.
 */
#define BIT32(_b_)  ((uint32_t)(((uint32_t)1U) << (_b_)))

/**
 * @brief define a bit mask for the 32-bit value
 *
 * This macro will set a bit represented by the bit-index in a word.
 *
 * @param[in] varbit 32-bit variable [0, UINT32_MAX]
 *
 * @retval 32-bit value with the input bit-index set to 1.
 */
static inline uint32_t BIT32_FN(uint32_t varbit)
{
    uint32_t retval = 0U;
    if(varbit < 32U) {
        retval = (uint32_t)((uint32_t)1U << varbit);
    }
    return retval;
}

/**
 * @brief create bit mask of a specific field in a 32-bit value
 *
 * This macro will create the bit mask of a field specified by msb and lsb
 * indices in a 32-bit value.
 *
 * @param[in] \_msb\_ msb index [0, UINT32_MAX]
 * @param[in] \_lsb\_ lsb index [0, UINT32_MAX]
 *
 * @retval bit mask of the field specified by msb and lsb indices.
 */
#define MASK32(_msb_, _lsb_)                                                    \
    (((uint32_t)(BIT32(_msb_) - (uint32_t)1U) | BIT32(_msb_)) & ((uint32_t)~(BIT32(_lsb_) - (uint32_t)1U)))

/**
 * @brief Extract a field specified by start and end bit in a 32-bit value
 *
 * This macro will extract the bit-field specified by msb and lsb
 * indices in a 32-bit value.
 *
 * @param[in] \_x\_ 32-bit value [0, UINT32_MAX]
 * @param[in] \_msb\_ msb index [0, UINT32_MAX]
 * @param[in] \_lsb\_ lsb index [0, UINT32_MAX]
 * @param[in] \_type\_ return data type
 *
 * @retval field specified by [msb, lsb] casted to return data type.
 */
#define EXTRACT32(_x_, _msb_, _lsb_, _type_)                                    \
    ((_type_)((_type_)((_x_) & (uint32_t)MASK32(_msb_, _lsb_)) >> (_lsb_)))

/**
 * @brief Write to a specific field in a 32-bit value
 *
 * This macro will write to a bit-field specified by msb and lsb
 * indices in a 32-bit value.
 *
 * @param[in] \_x\_ 32-bit value [0, UINT32_MAX]
 * @param[in] \_msb\_ msb index [0, UINT32_MAX]
 * @param[in] \_lsb\_ lsb index [0, UINT32_MAX]
 * @param[in] \_value\_ value to be written to the specific field
 *
 * @retval 32-bit value with the modified field specified by msb and lsb indices.
 */
#define INSERT32(_x_, _msb_, _lsb_, _value_)                                    \
    ((((uint32_t)_x_) & ((uint32_t)~MASK32(_msb_, _lsb_)))                      \
     | ((((uint32_t)_value_) << _lsb_) & MASK32(_msb_, _lsb_)))

/*
 * Aliases for 32-bit operations
 */
/**
 * @brief define a bit mask for the 32-bit value
 *
 * This is a wrapper macro for BIT32.
 *
 * @param[in] \_x\_ 32-bit immediate value [0, UINT32_MAX]
 *
 * @retval 32-bit value with the input bit-index set to 1.
 */
#define BIT(_x_)                            BIT32(_x_)

/**
 * @brief create bit mask of a specific field in a 32-bit value
 *
 * This is a wrapper macro for MASK32
 *
 * @param[in] \_msb\_ msb index [0, UINT32_MAX]
 * @param[in] \_lsb\_ lsb index [0, UINT32_MAX]
 *
 * @retval bit mask of the field specified by msb and lsb indices.
 */
#define MASK(_msb_, _lsb_)                  MASK32(_msb_, _lsb_)

/**
 * @brief Extract a field specified by start and end bit in a 32-bit value
 *
 * This is a wrapper macro for EXTRACT32
 *
 * @param[in] \_x\_ 32-bit value [0, UINT32_MAX]
 * @param[in] \_msb\_ msb index [0, UINT32_MAX]
 * @param[in] \_lsb\_ lsb index [0, UINT32_MAX]
 * @param[in] \_type\_ return data type
 *
 * @retval field specified by [msb, lsb] casted to return data type.
 */
#define EXTRACT(_x_, _msb_, _lsb_, _type_)  EXTRACT32(_x_, _msb_, _lsb_, _type_)

/**
 * @brief Write to a specific field in a 32-bit value
 *
 * This is a wrapper macro for INSERT32
 *
 * @param[in] \_x\_ 32-bit value [0, UINT32_MAX]
 * @param[in] \_msb\_ msb index [0, UINT32_MAX]
 * @param[in] \_lsb\_ lsb index [0, UINT32_MAX]
 * @param[in] \_value\_ value to be written to the specific field
 *
 * @retval 32-bit value with the modified field specified by msb and lsb indices.
 */
#define INSERT(_x_, _msb_, _lsb_, _value_)  INSERT32(_x_, _msb_, _lsb_, _value_)

/**
 * @brief define a bit mask for the 64-bit value
 *
 * This macro will set a bit represented by the bit-index in a 64-bit value.
 *
 * @param[in] \_b\_ 64-bit immediate value [0, UINT64_MAX]
 *
 * @retval 64-bit value with the input bit-index set to 1.
 */
#define BIT64(_b_)  ((uint64_t)(((uint64_t)1U) << (_b_)))

/**
 * @brief define a bit mask for the 64-bit value
 *
 * This macro will set a bit represented by the bit-index in a 64-bit value.
 *
 * @param[in] varbit 64-bit variable [0, UINT64_MAX]
 *
 * @retval 64-bit value with the input bit-index set to 1.
 */
static inline uint64_t BIT64_FN(uint64_t varbit)
{
    uint64_t retval = 0U;
    if(varbit < 64U) {
        retval = (uint64_t)((uint64_t)1U << varbit);
    }
    return retval;
}

/**
 * @brief create bit mask of a specific field in a 64-bit value
 *
 * This macro will create the bit mask of a field specified by msb and lsb
 * indices in a 64-bit value.
 *
 * @param[in] \_msb\_ msb index [0, UINT64_MAX]
 * @param[in] \_lsb\_ lsb index [0, UINT64_MAX]
 *
 * @retval bit mask of the field specified by msb and lsb indices.
 */
#define MASK64(_msb_, _lsb_)                                                    \
    (((uint64_t)(BIT64(_msb_) - (uint64_t)1U) | BIT64(_msb_)) & ((uint64_t)~(BIT64(_lsb_) - (uint64_t)1U)))

/**
 * @brief Extract a field specified by start and end bit in a 64-bit value
 *
 * This macro will extract the bit-field specified by msb and lsb
 * indices in a 64-bit value.
 *
 * @param[in] \_x\_ 64-bit value [0, UINT64_MAX]
 * @param[in] \_msb\_ msb index [0, UINT64_MAX]
 * @param[in] \_lsb\_ lsb index [0, UINT64_MAX]
 * @param[in] \_type\_ return data type
 *
 * @retval field specified by [msb, lsb] casted to return data type.
 */
#define EXTRACT64(_x_, _msb_, _lsb_, _type_)                                    \
    ((_type_)((_type_)((_x_) & MASK64(_msb_, _lsb_)) >> (_lsb_)))

/**
 * @brief Write to a specific field in a 64-bit value
 *
 * This macro will write to a bit-field specified by msb and lsb
 * indices in a 64-bit value.
 *
 * @param[in] \_x\_ 64-bit value [0, UINT64_MAX]
 * @param[in] \_msb\_ msb index [0, UINT64_MAX]
 * @param[in] \_lsb\_ lsb index [0, UINT64_MAX]
 * @param[in] \_value\_ value to be written to the specific field
 *
 * @retval 64-bit value with the modified field specified by msb and lsb indices.
 */
#define INSERT64(_x_, _msb_, _lsb_, _value_)                                    \
    ((((uint64_t)_x_) & ((uint64_t)~MASK64(_msb_, _lsb_)))                      \
     | ((((uint64_t)_value_) << _lsb_) & MASK64(_msb_, _lsb_)))

/**
 * @brief Pack a 64-bit value from upper & lower 32-bit values
 *
 * This macro creates the 64-bit value resulting from the MSW(upper 32-bit)
 * and LSW(lower 32-bit) values.
 *
 * @param[in] \_h\_ upper 32-bit value [0, UINT32_MAX]
 * @param[in] \_l\_ lower 32-bit value [0, UINT32_MAX]
 *
 * @retval 64-bit value resulting from the MSW and LSW.
 */
#define PACK64(_l_, _h_)        ((((uint64_t)(_h_)) << 32) | (_l_))

/**
 * @brief Fetch the Most Significant Word from 64-bit value
 *
 * This macro will fetch the Most Significant Word (upper 32-bits)
 * from a 64-bit value.
 *
 * @param[in] \_x\_ 64-bit value [0, UINT64_MAX]
 *
 * @retval Most Significant Word (upper 32-bits).
 */
#define HI32(_x_)               ((uint32_t)(((_x_) >> 32U) & 0xFFFFFFFFU))

/**
 * @brief Fetch the Least Significant Word from 64-bit value
 *
 * This macro will fetch the Least Significant Word (lower 32-bits)
 * from a 64-bit value.
 *
 * @param[in] \_x\_ 64-bit value [0, UINT64_MAX]
 *
 * @retval Least Significant Word (lower 32-bits).
 */
#define LOW32(_x_)              ((uint32_t)((_x_) & 0xFFFFFFFFU))

#if __GNUC__ > 0
    #ifdef __riscv
    #define HAS_BUILTIN_CTZ         0
    #else
    #define HAS_BUILTIN_CTZ         1
    #endif
#else
    #ifndef _MSC_VER
        #if __has_builtin(__builtin_ctz)
        #define HAS_BUILTIN_CTZ     1
        #else
        #define HAS_BUILTIN_CTZ     0
        #endif
    #endif
#endif

/**
 * @brief Compute the set bit index from the least significant bit
 *
 * This function will fetch the bit index of the set bit from the LSB. In
 * other words, counts the number of trailing zeroes.
 *
 * @param[in] value 32-bit value [0, UINT32_MAX]
 *
 * @retval number of trailing zeroes or index of the bit set from LSB.
 */
static inline uint32_t bit_number(uint32_t value)
{
#if HAS_BUILTIN_CTZ == 1
        int32_t ret;
        uint32_t n = 0;
        ret = (int32_t)__builtin_ctz((unsigned int)value);
        if (ret > 0) {
                n = (uint32_t)ret;
        }

        return n;
#else

        uint32_t lsb_only = (value == 0U) ? value : (value & ~(value - 1U));
        uint32_t n = 0;

        if (0U == lsb_only)
	{ 
                n += 32U;
	}
        if (0U != (lsb_only & 0xffff0000U))
	{
                n += 16U;
	}
        if (0U != (lsb_only & 0xff00ff00U))
	{
                n += 8U;
	}
        if (0U != (lsb_only & 0xf0f0f0f0U))
	{ 
                n += 4U;
	}
        if (0U != (lsb_only & 0xccccccccU))
	{
		n += 2U;
	}
        if (0U != (lsb_only & 0xaaaaaaaaU))
	{
	       n += 1U;
	}

        return n;
#endif
}

#ifndef DOXYGEN_SHOULD_SKIP_THIS
/**
 * @brief Get immediate set/clear bit in an array of words
 *
 * @param[in] firstbit Bit number to start the search from [0, UINT32_MAX]
 * @param[in] nbits    Upperbound on the number of bits to be checked
 *                     from the firstbit [0, UINT32_MAX]
 * @param[in] words    Array of words [UINT32 array]
 * @param[in] invert   Value to decide the search for bit value 0 or 1. Set it to 0 if the set bit is
 *                     searched. Else set it to ~0U [0, UINT32_MAX]
 *
 * @retval value Next bit number on success
 * @retval nbits If no bit found in the range matching the input criteria.
 */
#endif /* DOXYGEN_SHOULD_SKIP_THIS */
static inline uint32_t next_bit(
        uint32_t firstbit,
        uint32_t nbits,
        const uint32_t words[],
        uint32_t invert)
{
        uint32_t word;
        uint32_t lsb_only;
        uint32_t fbit = firstbit;
        uint32_t ret;

        for (;;) {
                if (fbit >= nbits) {
                        ret = nbits;
                        goto out;
                }

                word = words[fbit / 32U] ^ invert;

                /* Mask before firstbit */
                word &= (uint32_t)((~((1UL << (fbit % 32UL)) - 1UL)) & 0xFFFFFFFFUL);

                if (0U != word) {
                        break;
                }

                fbit = (fbit + 32U) & ~31U;
        }

        lsb_only = word & ~(word - 1U);

        fbit = (fbit & ~31U) + bit_number(lsb_only);

        if (fbit >= nbits) {
                ret = nbits;
                goto out;
        }

        ret = fbit;

out:
        return ret;
}

/**
 * @brief Get immediate bit set to 1 in an array of words
 *
 * @param[in] firstbit Bitnumber to start the search from [0, UINT32_MAX]
 * @param[in] nbits    Upperbound on the number of bits to be checked
 *                     from the firstbit [0, UINT32_MAX]
 * @param[in] words    Array of words [UINT32 array]
 *
 * @retval value Bit number corresponding to the 1 value from the firstbit
 * @retval nbits If no bit with value 1 found in the range
 */
static inline uint32_t next_one(
        uint32_t firstbit,
        uint32_t nbits,
        const uint32_t words[])
{
        return next_bit(firstbit, nbits, words, 0U);
}

/**
 * @brief Get immediate bit set to 0 in an array of words
 *
 * @param[in] firstbit Bitnumber to start the search from [0, UINT32_MAX]
 * @param[in] nbits    Upperbound on the number of bits to be checked
 *                     from the firstbit [0, UINT32_MAX]
 * @param[in] words    Array of words [UINT32 array]
 *
 * @retval value Bit number corresponding to the 0 value from the firstbit
 * @retval nbits If no bit with value 0 found in the range
 */
static inline uint32_t next_zero(
        uint32_t firstbit,
        uint32_t nbits,
        const uint32_t words[])
{
        return next_bit(firstbit, nbits, words, ~0U);
}

/**
 * @brief create a 64-bit value from MSW & LSW
 *
 * This function creates the 64-bit value resulting from the MSW(upper 32-bit)
 * and LSW(lower 32-bit) values.
 *
 * @param[in] hi32 upper 32-bit value [0, UINT32_MAX]
 * @param[in] lo32 lower 32-bit value [0, UINT32_MAX]
 *
 * @retval 64-bit value resulting from the MSW and LSW.
 */
static inline uint64_t hilo_to_64(
        uint32_t hi32,
        uint32_t lo32)
{
#if defined(__BYTE_ORDER__)
        union {
                struct {
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
                        uint32_t lo32, hi32;
#else
                        uint32_t hi32, lo32;
#endif
                } value32;
                uint64_t value64;
        } value = { .value32 = { .hi32 = hi32, .lo32 = lo32 }};

        return value.value64;
#else
        return ((uint64_t)hi32 << 32) | lo32;
#endif
}

#endif

#endif /* MISC__BITOPS_H */
