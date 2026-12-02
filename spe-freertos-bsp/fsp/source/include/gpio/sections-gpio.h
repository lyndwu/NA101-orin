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

#ifndef GPIO__SECTIONS_GPIO_H
#define GPIO__SECTIONS_GPIO_H

/* Compiler headers */

/* Early FSP headers */
#include <misc/ct-assert.h>                // for CT_ASSERT

/* Hardware headers */

/* Late FSP headers */
#include <misc/attributes.h>               // for SECTION
#include <misc/macros.h>                   // for START_RFD_BLOCK, END_RFD_BLOCK, INLINE_RFD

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
CT_ASSERT(FSP__MISC__ATTRIBUTES_H, "Header file missing or invalid.")
CT_ASSERT(FSP__MISC__MACROS_H, "Header file missing or invalid.")

/*
 * Define the section name string.  The ARM and GNU tools optimize sections
 *  differently based on the section naming conventions.  If the correct section
 *  naming convention isn't used, the linker will fail to remove unused sections.
 *
 * When compiling with ARM tools, section name should be: NAME.TYPE
 * When compiling with GNU tools, section name should be: TYPE.NAME
 */
/*                                      SECTION_BUILDER(NAME                    TYPE)   */
#define SECTION_NAME_GPIO_DATA          SECTION_BUILDER(gpio,                   data)
#define SECTION_NAME_GPIO_RODATA        SECTION_BUILDER(gpio,                   rodata)
#define SECTION_NAME_GPIO_TEXT          SECTION_BUILDER(gpio,                   text)
#define SECTION_NAME_GPIO_INIT_DATA     SECTION_BUILDER(init.gpio,              data)
#define SECTION_NAME_GPIO_INIT_TEXT     SECTION_BUILDER(init.gpio,              text)

#define SECTION_STR_GPIO_TEXT           STR(SECTION_NAME_GPIO_TEXT)
#define SECTION_STR_GPIO_RODATA         STR(SECTION_NAME_GPIO_RODATA)
#define SECTION_STR_GPIO_DATA           STR(SECTION_NAME_GPIO_DATA)
#define SECTION_STR_GPIO_INIT_TEXT      STR(SECTION_NAME_GPIO_INIT_TEXT)
#define SECTION_STR_GPIO_INIT_DATA      STR(SECTION_NAME_GPIO_INIT_DATA)

#define SECTION_GPIO_TEXT               SECTION(SECTION_STR_GPIO_TEXT)
#define SECTION_GPIO_RODATA             SECTION(SECTION_STR_GPIO_RODATA)
#define SECTION_GPIO_DATA               SECTION(SECTION_STR_GPIO_DATA)
#define SECTION_GPIO_INIT_TEXT          SECTION(SECTION_STR_GPIO_INIT_TEXT)
#define SECTION_GPIO_INIT_DATA          SECTION(SECTION_STR_GPIO_INIT_DATA)

#endif

