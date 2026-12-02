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

#ifndef GPCDMA_HW_H
#define GPCDMA_HW_H
#define FSP__PROCESSOR__GPCDMA_HW_H                  1

/* Compiler headers */

/* Early FSP headers */

/* Hardware headers */

/* Late FSP headers */

/*
 * Compile-time check for FSP header files
 *   Each FSP header file contains a signature unique to that file, and the
 *   FSP project.  The CT_ASSERT macro (contained in misc/macros.h) can
 *   check for this signature.  If it does not exist, then the build will
 *   abort.
 *
 *   This is a trap for projects which have their own include files of the
 *   same names, but different contents.  This trap ensures that only the
 *   files from the FSP project, are built into the FSP source code.
 */

#define GPCDMA_CHAN0    gpcdma_chan0
#define GPCDMA_CHAN1    gpcdma_chan1
#define GPCDMA_CHAN2    gpcdma_chan2
#define GPCDMA_CHAN3    gpcdma_chan3
#define GPCDMA_CHAN4    gpcdma_chan4
#define GPCDMA_CHAN5    gpcdma_chan5
#define GPCDMA_CHAN6    gpcdma_chan6
#define GPCDMA_CHAN7    gpcdma_chan7

#ifndef __ASSEMBLER__

extern struct gpcdma_id_s gpcdma_id_rce;
extern struct gpcdma_channel gpcdma_chan0;
extern struct gpcdma_channel gpcdma_chan1;
extern struct gpcdma_channel gpcdma_chan2;
extern struct gpcdma_channel gpcdma_chan3;
extern struct gpcdma_channel gpcdma_chan4;
extern struct gpcdma_channel gpcdma_chan5;
extern struct gpcdma_channel gpcdma_chan6;
extern struct gpcdma_channel gpcdma_chan7;

#endif

#endif
