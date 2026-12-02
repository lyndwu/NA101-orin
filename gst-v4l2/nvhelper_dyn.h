/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: LicenseRef-NvidiaProprietary
 *
 * NVIDIA CORPORATION, its affiliates and licensors retain all intellectual
 * property and proprietary rights in and to this material, related
 * documentation and any modifications thereto. Any use, reproduction,
 * disclosure or distribution of this material and related documentation
 * without an express license agreement from NVIDIA CORPORATION or
 * its affiliates is strictly prohibited.
 *
 * Dynamic loading wrapper for libgstnvdsseimeta and libgstnvcustomhelper
 *
 */

#ifndef __NVHELPER_DYN_H__
#define __NVHELPER_DYN_H__

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Initialize dynamic loading of helper libraries.
 * Call this once at plugin init time.
 */
void nvhelper_dyn_init(void);

/*
 * Cleanup dynamically loaded libraries.
 * Called automatically when the shared library is unloaded.
 */
void nvhelper_dyn_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* __NVHELPER_DYN_H__ */
