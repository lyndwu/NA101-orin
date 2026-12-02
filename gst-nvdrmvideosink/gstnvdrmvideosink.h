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

#ifndef __GST_NVDRMVIDEOSINK_H__
#define __GST_NVDRMVIDEOSINK_H__

#include <gst/gst.h>
#include "drmutil.h"

#include "vt_switch.h"

/* Multi-output support: maximum simultaneously-driven display connectors.
 * Jetson Orin / Thor display engines top out around 4 active heads. */
#define NV_DRM_MAX_OUTPUTS 4

G_BEGIN_DECLS
/* #defines don't like whitespacey bits */
#define GST_TYPE_NVDRMVIDEOSINK \
  (gst_nv_drm_video_sink_get_type())
#define GST_NVDRMVIDEOSINK(obj) \
  (G_TYPE_CHECK_INSTANCE_CAST((obj),GST_TYPE_NVDRMVIDEOSINK,GstNvDrmVideoSink))
#define GST_NVDRMVIDEOSINK_CLASS(klass) \
  (G_TYPE_CHECK_CLASS_CAST((klass),GST_TYPE_NVDRMVIDEOSINK,GstNvDrmVideoSinkClass))
#define GST_IS_NVDRMVIDEOSINK(obj) \
  (G_TYPE_CHECK_INSTANCE_TYPE((obj),GST_TYPE_NVDRMVIDEOSINK))
#define GST_IS_NVDRMVIDEOSINK_CLASS(klass) \
  (G_TYPE_CHECK_CLASS_TYPE((klass),GST_TYPE_NVDRMVIDEOSINK))
typedef struct _GstNvDrmVideoSink GstNvDrmVideoSink;
typedef struct _GstNvDrmVideoSinkClass GstNvDrmVideoSinkClass;

struct _GstNvDrmVideoSink
{
  GstVideoSink parent;
  GstPad *sinkpad;
  GstCaps *outcaps;
  gint width;
  gint height;
  gint fps_n;
  gint fps_d;
  GstVideoFormat videoFormat;
  struct drm_util_fb fb[2];

  /* Multi-output state. When multi_display is FALSE the sink runs in
   * single-output mode (num_outputs == 1) using conn_ids[0] / plane_ids[0]
   * — same as the stock plugin's conn_id / plane_id behavior. When
   * multi_display is TRUE the sink walks drmModeGetResources at start()
   * time, picks every connected connector with a non-empty mode list, and
   * mirrors the same frame to all of them (up to NV_DRM_MAX_OUTPUTS). */
  gboolean multi_display;
  gint num_outputs;
  gint conn_ids[NV_DRM_MAX_OUTPUTS];
  gint crtc_ids[NV_DRM_MAX_OUTPUTS];
  gint plane_ids[NV_DRM_MAX_OUTPUTS];
  drmModeConnector *conn_infos[NV_DRM_MAX_OUTPUTS];
  drmModeCrtcPtr default_crtcProps[NV_DRM_MAX_OUTPUTS];
  struct drm_util_fb dumbs[NV_DRM_MAX_OUTPUTS];

  gint offset_x;
  gint offset_y;
  gint color_range;
  guint buf_id[2];
  gint using_NVMM;
  gint frame_count;
  gint fd;
  gint is_drc_on;
  gboolean set_mode;
  drmModeModeInfoPtr mode;
  gint num_modes;
  gint drm_format;
  GstBuffer *last_buf;
  gint drm_bo_handles[2][4];
  struct vt_info vtinfo;
  gint do_vtswitch;
  gboolean nvbuf_api_version_new;
  gint is_nvidia_drm;
  gint is_tegra_drm;
};

struct _GstNvDrmVideoSinkClass
{
  GstVideoSinkClass parent_class;
};

GType gst_nv_drm_video_sink_get_type (void);

G_END_DECLS
#endif /* __GST_NVDRMVIDEOSINK_H__ */
