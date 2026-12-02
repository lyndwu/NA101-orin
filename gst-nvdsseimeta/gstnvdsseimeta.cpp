/*
 * SPDX-FileCopyrightText: Copyright (c) 2022-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 * list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 * contributors may be used to endorse or promote products derived from
 * this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "gstnvdsseimeta.h"

static gboolean gst_video_sei_meta_init(
    GstVideoSEIMeta *video_sei_meta, gpointer params,
    GstBuffer *buffer) {
  video_sei_meta->sei_metadata_size = 0;
  video_sei_meta->sei_metadata_ptr = NULL;
  return TRUE;
}

static void gst_video_sei_meta_free(
    GstVideoSEIMeta *video_sei_meta, GstBuffer *buffer)
{
  if (video_sei_meta && video_sei_meta->sei_metadata_ptr)
  {
    free(video_sei_meta->sei_metadata_ptr);
    video_sei_meta->sei_metadata_ptr = NULL;
  }
}

static gboolean gst_video_sei_meta_transform(GstBuffer *dest,
                                                  GstMeta *meta,
                                                  GstBuffer *buffer,
                                                  GQuark type, gpointer data)
{
    GstVideoSEIMeta *inmeta, *outmeta;
    inmeta = (GstVideoSEIMeta *) meta;

    outmeta = (GstVideoSEIMeta *)gst_buffer_add_meta(
                dest, GST_VIDEO_SEI_META_INFO, NULL);
    outmeta->sei_metadata_type = GST_USER_SEI_META;
    outmeta->sei_metadata_size = inmeta->sei_metadata_size;
    outmeta->sei_metadata_ptr =
        calloc (inmeta->sei_metadata_size, sizeof(uint8_t));
    memcpy (outmeta->sei_metadata_ptr,
            inmeta->sei_metadata_ptr, inmeta->sei_metadata_size);
    return TRUE;
}

GType gst_video_sei_meta_api_get_type(void) {
  static GType type = 0;
  static const gchar *tags[] = {"nvdssei", NULL};

  if (g_once_init_enter(&type)) {
    GType _type =
        gst_meta_api_type_register("GstVideoSEIMetaAPI", tags);

    g_once_init_leave(&type, _type);
  }
  return type;
}

const GstMetaInfo *gst_video_sei_meta_get_info(void)
{
  static const GstMetaInfo *video_sei_meta_info = NULL;

  if (g_once_init_enter((GstMetaInfo **)&video_sei_meta_info))
  {
    const GstMetaInfo *meta = gst_meta_register(
        GST_VIDEO_SEI_META_API_TYPE, "GstVideoSEIMeta",
        sizeof(GstVideoSEIMeta),
        (GstMetaInitFunction)gst_video_sei_meta_init,
        (GstMetaFreeFunction)gst_video_sei_meta_free,
        (GstMetaTransformFunction)gst_video_sei_meta_transform);

    g_once_init_leave((GstMetaInfo **)&video_sei_meta_info,
                      (GstMetaInfo *)meta);
  }

  return video_sei_meta_info;
}

GstVideoSEIMeta *gst_buffer_add_video_sei_meta(GstBuffer *buffer)
{
  GstVideoSEIMeta *meta;

  g_return_val_if_fail(GST_IS_BUFFER(buffer), NULL);

  GST_MINI_OBJECT_FLAG_SET (buffer, GST_MINI_OBJECT_FLAG_LOCKABLE);
  meta = (GstVideoSEIMeta *) gst_buffer_add_meta(buffer, GST_VIDEO_SEI_META_INFO, NULL);

  if (!meta)
    return NULL;

  GST_MINI_OBJECT_FLAG_UNSET (buffer, GST_MINI_OBJECT_FLAG_LOCKABLE);
  return meta;
}

GstVideoSEIMeta *gst_buffer_get_video_sei_meta(GstBuffer *buffer)
{
  g_return_val_if_fail(GST_IS_BUFFER(buffer), NULL);

  GST_MINI_OBJECT_FLAG_SET (buffer, GST_MINI_OBJECT_FLAG_LOCKABLE);
  GstVideoSEIMeta *meta = (GstVideoSEIMeta *) gst_buffer_get_meta(buffer, GST_VIDEO_SEI_META_API_TYPE);
  GST_MINI_OBJECT_FLAG_UNSET (buffer, GST_MINI_OBJECT_FLAG_LOCKABLE);
  return meta;
}
