/*
 * SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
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

#ifndef __GST_NVSIPL_H__
#define __GST_NVSIPL_H__

#include <gst/gst.h>
#include <gst/video/video.h>
#include <vector>
#include <memory>
#include <atomic>

#include "nvbufsurface.h"
#include "nvbufsurftransform.h"
#include "NvSiplCameraInterface.h"

// Forward declaration to avoid circular includes
class NvSiplCameraInterface;

using namespace nvsipl;

G_BEGIN_DECLS

#define GST_TYPE_NVSIPL (gst_nvsipl_get_type())
#define GST_NVSIPL(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj),GST_TYPE_NVSIPL,GstNvSipl))
#define GST_NVSIPL_CLASS(klass) (G_TYPE_CHECK_CLASS_CAST((klass),GST_TYPE_NVSIPL,GstNvSiplClass))
#define GST_IS_NVSIPL(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj),GST_TYPE_NVSIPL))
#define GST_IS_NVSIPL_CLASS(klass) (G_TYPE_CHECK_CLASS_TYPE((klass),GST_TYPE_NVSIPL))

#define GST_NVSIPL_MEMORY_TYPE "nvsiplmem"
#define GST_TYPE_NVSIPL_MEMORY_ALLOCATOR (gst_nvsipl_memory_allocator_get_type())
#define GST_NVSIPL_MEMORY_ALLOCATOR(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj),GST_TYPE_NVSIPL_MEMORY_ALLOCATOR,GstNvSiplMemoryAllocator))

#define MAX_ISP_BUFFERS 64U
#define MAX_CAPTURE_BUFFERS 4U
#define CAPTURE_TIMEOUT_MS 2000U
#define MAX_SENSORS 8

// Forward declarations
typedef struct _GstNvSipl GstNvSipl;
typedef struct _GstNvSiplClass GstNvSiplClass;

// Memory structures similar to nvarguscamera
typedef struct _GstNvSiplMemory GstNvSiplMemory;
typedef struct _GstNvSiplMemoryAllocator GstNvSiplMemoryAllocator;
typedef struct _GstNvSiplMemoryAllocatorClass GstNvSiplMemoryAllocatorClass;

struct _GstNvSiplBufferPool
{
    GstBufferPool bufferpool;

    GstAllocator *allocator;
    GstElement *owner;
    guint buffer_count;
};

struct _GstNvSiplBufferPoolClass
{
    GstBufferPoolClass parent_class;
};

typedef struct _GstNvSiplBufferPool GstNvSiplBufferPool;
typedef struct _GstNvSiplBufferPoolClass GstNvSiplBufferPoolClass;

struct _GstNvSiplClass {
    GstElementClass parent_class;
};

// Function declarations for memory allocator
GType gst_nvsipl_memory_allocator_get_type(void);
GType gst_nvsipl_get_type(void);

typedef struct _NvSiplBufferQueue {
    GQueue *queue;                  // GLib queue for thread-safe operations
    GMutex mutex;                   // Mutex for thread synchronization
    GCond condition;                // Condition variable for signaling
    gboolean shutdown;              // Flag to indicate shutdown
    guint max_queue_size;           // Maximum queue size (backpressure)
    guint current_size;             // Current queue size
} NvSiplBufferQueue;

typedef struct _NvSiplAuxData {
    gint64 frame_num;
    gint64 timestamp;
} NvSiplAuxData;

typedef struct _NvSiplMMBufferInfo {
    GstBuffer *gst_buffer;          // NVMM buffer from pool
    NvBufSurface *nvmm_nvbuf_surf;  // NVMM NvBufSurface
    guint64 frame_number;           // Frame number for tracking
    guint64 timestamp;              // Timestamp
    gboolean is_valid;              // Validity flag
} NvSiplMMBufferInfo;

// Custom memory allocator structures
typedef struct _GstNvSiplCameraSrcBuffer {
    gint dmabuf_fd;
    GstBuffer *gst_buf;
    NvBufSurface *surf;
} GstNvSiplCameraSrcBuffer;

// Custom memory allocator
struct _GstNvSiplMemory {
    GstMemory mem;
    GstNvSiplCameraSrcBuffer *nvcam_buf;
    NvSiplAuxData auxData;
};

struct _GstNvSiplMemoryAllocator {
    GstAllocator parent;
    GstNvSipl *owner;
    guint pad_index;        // which pad this allocator serves (for per-pad dimensions)
};

struct _GstNvSiplMemoryAllocatorClass {
    GstAllocatorClass parent_class;
};

typedef struct _NvSiplBufferQueue NvSiplBufferQueue;

/**
 * @brief Per-pad context — one per discovered sensor
 *
 * Each pad has its own buffer pool, buffer queue, and push thread.
 * The push thread pops NVMM buffers from the queue and calls gst_pad_push().
 * The queue is filled by the per-sensor readyFrameCallback from NvSiplCameraInterface.
 */
typedef struct _NvSiplPadContext {
    GstPad *srcpad;                     // src_0, src_1, ...
    GstBufferPool *pool;                // per-pad NVMM buffer pool
    NvSiplBufferQueue *buffer_queue;    // per-pad ISP0 buffer queue (producer-consumer)
    GThread *push_thread;               // per-pad push thread (pops queue → gst_pad_push)
    gint active;                        // atomic flag (g_atomic_int_get/set) — controls push thread
    guint64 pad_frame_count;            // per-pad frame counter for num-buffers limit
    guint sensor_id;                    // SIPL sensor ID this pad serves
    gint width, height;                 // sensor resolution (immutable after pad creation)
    gint fps_n, fps_d;                  // sensor framerate (immutable after pad creation)
} NvSiplPadContext;

struct _GstNvSipl {
    GstElement parent;                  // multi-pad push source (NOT GstBaseSrc)

    NvSiplCameraInterface *camera_interface;
    NvSiplCameraConfig *config;

    // Configuration properties (set via GStreamer properties)
    guint num_allocated_surfaces;
    gboolean bl_output;
    gchar *jsonFile;
    gchar *config_name;                 // Platform config name (e.g., "NOVA0", "VB1940")
    gchar *link_mask_str;               // GMSL link mask (e.g., "0001") — required for GMSL

    // Multi-sensor pad contexts — one per discovered sensor
    NvSiplPadContext pads[MAX_SENSORS];
    guint num_sensors;                  // number of pads created (set during NULL→READY)

    // Shared state
    gboolean cameras_discovered;        // cache flag for sensor discovery
    gboolean capture_started;           // set on first PLAYING transition
    guint64 frame_count;                // total frames across all pads
    gint num_buffers;                   // max frames to push per pad (-1 = unlimited)
    GMutex cleanup_mutex;
    gboolean cleanup_done;
};

// Buffer queue management functions
NvSiplBufferQueue* nvsipl_buffer_queue_new(guint max_size);

void nvsipl_buffer_queue_free(NvSiplBufferQueue *queue);

gboolean nvsipl_buffer_queue_push(NvSiplBufferQueue *queue,
    NvSiplMMBufferInfo *buffer_info, guint timeout_ms);

NvSiplMMBufferInfo* nvsipl_buffer_queue_pop(NvSiplBufferQueue *queue,
    guint timeout_ms);

void nvsipl_buffer_queue_flush(NvSiplBufferQueue *queue);

guint nvsipl_buffer_queue_get_size(NvSiplBufferQueue *queue);

void nvsipl_buffer_info_free(NvSiplMMBufferInfo *buffer_info);

G_END_DECLS

#endif /* __GST_NVSIPL_H__ */
