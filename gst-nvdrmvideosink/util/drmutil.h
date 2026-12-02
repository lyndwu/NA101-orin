/*
 * SPDX-FileCopyrightText: Copyright (c) 2017-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *  * Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *  * Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *  * Neither the name of NVIDIA CORPORATION nor the names of its
 *    contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT OWNER OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
 * PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
 * OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _DRMUTIL_H
#define _DRMUTIL_H

#include <stdint.h>

#include "vt_switch.h"

#include "xf86drm.h"
#include "xf86drmMode.h"

struct drm_util_bo
{
  uint32_t bo_handle;
  int width;
  int height;
  int pitch;
  uint8_t *data;
  size_t size;
};

struct drm_util_fb
{
  uint32_t fb_id;
  int width;
  int height;
  int format;
  struct drm_util_bo bo[4];
  int num_buffers;
};

// Fill drm dumb buffer with a test pattern
int drm_util_fill_data (struct drm_util_fb *util_fb, uint8_t * p,
    uint32_t sizeInput);

/* Open /dev/dri/cardN, set atomic + universal plane caps, return fd + resources.
 * Caller owns res_info and must drmModeFreeResources() it once done with the
 * per-connector setup loop below.
 *
 * Returns 1 on success, 0 on failure. */
int drm_util_open_device (int *fd, drmModeRes **res_info,
                          struct vt_info *vtinfo, int do_vtswitch,
                          int *is_nvidia_drm, int *is_tegra_drm);

/* For one connector index, look up its encoder, CRTC and a usable plane.
 * Reuses an already-open fd + resources from drm_util_open_device.
 *
 * conn_index:
 *     INT_MAX as a sentinel means "auto-pick the first connected connector".
 *     Otherwise it's the index into res_info->connectors[].
 *     Writes back the resolved connector id via *conn_id.
 * requested_plane_index:
 *     0 = "first compatible plane for this CRTC that is not in used_plane_mask"
 *     N = "Nth such plane" (same semantics as the original scalar plane_id).
 * used_crtc_mask:
 *     Bitmask of CRTC indices (into res_info->crtcs[], max 64) already
 *     claimed by previous calls. This call skips them and updates the
 *     mask on success. Required when driving multiple connectors from one
 *     fd: encoders behind an MST hub or sharing an SoC display engine can
 *     report the same default crtc_id, which without this mask would yield
 *     the same CRTC for multiple outputs.
 * used_plane_mask:
 *     Bitmask of plane indices (into res_info's plane list, max 64) already
 *     claimed by previous calls. This call skips them and updates the mask
 *     on success.
 *
 * Returns 1 on success, 0 on failure. */
int drm_util_setup_connector (int fd, drmModeRes *res_info,
                              int conn_index,
                              drmModeConnector **conn_info,
                              int *conn_id, int *crtc_id,
                              int requested_plane_index,
                              int *plane_id_out,
                              uint64_t *used_crtc_mask,
                              uint64_t *used_plane_mask);

// Returns a DRM buffer_object handle allocated of size (w,h)
int drm_util_create_dumb_bo (int fd, int w, int h,
    int bpp, struct drm_util_bo *util_bo);

uint8_t *drm_util_mmap_dumb_bo (int fd, __u32 handle, __u64 size);

// Set gem buffer parameters
int gem_set_params (int fd, uint32_t nvhandle, uint32_t nvblocksize);

// Returns a DRM framebuffer ID allocated of size (w,h)
int drm_util_create_dumb_fb (int fd, int w, int h,
                             int drm_format, struct drm_util_fb *util_fb);

int count_format_types(void);

// Close GEM buffers
int drm_util_close_gem_bo (int fd, uint32_t bo_handle);

// Destroy an FB and its BOs
int drm_util_destroy_dumb_bo (int fd, struct drm_util_bo *util_bo);
int drm_util_destroy_dumb_fb (int fd, struct drm_util_fb *util_fb);
#endif
