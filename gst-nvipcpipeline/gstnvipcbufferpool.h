/*
 * Copyright (c) 2024, NVIDIA CORPORATION. All rights reserved.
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

#ifndef GSTNVIPCBUFFERPOOL_H_
#define GSTNVIPCBUFFERPOOL_H_

#include <gst/gst.h>
#include "nvbufsurface.h"

G_BEGIN_DECLS

typedef struct _GstNvIpcBufferPool GstNvIpcBufferPool;
typedef struct _GstNvIpcBufferPoolClass GstNvIpcBufferPoolClass;
typedef struct _GstNvIpcBufferPoolPrivate GstNvIpcBufferPoolPrivate;

#define GST_TYPE_NVIPC_BUFFER_POOL      (gst_nvipc_buffer_pool_get_type())
#define GST_IS_NVIPC_BUFFER_POOL(obj)   (G_TYPE_CHECK_INSTANCE_TYPE ((obj), GST_TYPE_NVIPC_BUFFER_POOL))
#define GST_NVIPC_BUFFER_POOL(obj)      (G_TYPE_CHECK_INSTANCE_CAST ((obj), GST_TYPE_NVIPC_BUFFER_POOL, GstNvIpcBufferPool))
#define GST_NVIPC_BUFFER_POOL_CAST(obj) ((GstNvIpcBufferPool*)(obj))

#define GST_NVIPC_MEMORY_TYPE "nvipc"
#define GST_BUFFER_POOL_OPTION_NVIPC_META "GstBufferPoolOptionNvIpcMeta"
#define NV_GST_BUFFER_POOL_MAX_SIZE 19

struct _GstNvIpcBufferPool
{
  GstBufferPool bufferpool;

  GstNvIpcBufferPoolPrivate *priv;
  guint num_queued;
};

struct _GstNvIpcBufferPoolClass
{
  GstBufferPoolClass parent_class;
};

GType gst_nvipc_buffer_pool_get_type (void);

GstBufferPool* gst_nvipc_buffer_pool_new (void);

G_END_DECLS

#endif /* GSTNVIPCBUFFERPOOL_H_ */
