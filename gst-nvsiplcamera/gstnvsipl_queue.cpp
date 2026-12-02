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

#include "gstnvsipl.h"
#include <glib.h>
#include <iostream>
#include <chrono>

// SIPL includes for C++ interoperability
#include "NvSIPLClient.hpp"
#include "nvbufsurface.h"
#include "nvbufsurface_nvscibuf.h"

using namespace nvsipl;

// Forward declaration for NVMM buffer info (defined in gstnvsipl.h)
typedef struct _NvSiplMMBufferInfo NvSiplMMBufferInfo;

// **BUFFER QUEUE MANAGEMENT IMPLEMENTATION**

/**
 * Create a new buffer queue for producer-consumer pattern
 */
NvSiplBufferQueue* nvsipl_buffer_queue_new(guint max_size)
{
    NvSiplBufferQueue *queue = g_new0(NvSiplBufferQueue, 1);

    queue->queue = g_queue_new();
    g_mutex_init(&queue->mutex);
    g_cond_init(&queue->condition);
    queue->shutdown = FALSE;
    queue->max_queue_size = max_size;
    queue->current_size = 0;

    return queue;
}

/**
 * Free the buffer queue and all remaining buffers
 */
void nvsipl_buffer_queue_free(NvSiplBufferQueue *queue)
{
    if (!queue) return;

    g_mutex_lock(&queue->mutex);

    queue->shutdown = TRUE;
    g_cond_broadcast(&queue->condition);

    g_mutex_unlock(&queue->mutex);

    g_queue_free(queue->queue);
    g_mutex_clear(&queue->mutex);
    g_cond_clear(&queue->condition);
    g_free(queue);
}

/**
 * Push a buffer to the queue (producer side - ISP0 thread)
 */
gboolean nvsipl_buffer_queue_push(NvSiplBufferQueue *queue, NvSiplMMBufferInfo *buffer_info, guint timeout_ms)
{
    if (!queue || !buffer_info) return FALSE;

    if (!buffer_info->is_valid) {
        g_warning("NVSIPL: Buffer is not valid");
        return FALSE;
    }

    g_mutex_lock(&queue->mutex);

    if (queue->shutdown) {
        g_mutex_unlock(&queue->mutex);
        return FALSE;
    }

    // Wait for space in queue if it's full (backpressure)
    if (queue->current_size >= queue->max_queue_size) {
        gint64 end_time = g_get_monotonic_time() + (timeout_ms * 1000);

        while (queue->current_size >= queue->max_queue_size && !queue->shutdown) {
            if (!g_cond_wait_until(&queue->condition, &queue->mutex, end_time)) {
                g_mutex_unlock(&queue->mutex);
                g_warning("NVSIPL: Buffer queue push timeout after %u ms", timeout_ms);
                return FALSE;
            }
        }

        if (queue->shutdown) {
            g_mutex_unlock(&queue->mutex);
            return FALSE;
        }
    }

    // Add buffer to queue
    g_queue_push_tail(queue->queue, buffer_info);
    queue->current_size++;

    g_cond_signal(&queue->condition);
    g_mutex_unlock(&queue->mutex);

    return TRUE;
}

/**
 * Pop a buffer from the queue (consumer side - GStreamer _create call)
 */
NvSiplMMBufferInfo* nvsipl_buffer_queue_pop(NvSiplBufferQueue *queue, guint timeout_ms)
{
    if (!queue) return NULL;

    g_mutex_lock(&queue->mutex);

    // Wait for buffers to be available
    if (g_queue_is_empty(queue->queue) && !queue->shutdown) {
        gint64 end_time = g_get_monotonic_time() + (timeout_ms * 1000);

        while (g_queue_is_empty(queue->queue) && !queue->shutdown) {
            if (!g_cond_wait_until(&queue->condition, &queue->mutex, end_time)) {
                g_mutex_unlock(&queue->mutex);
                return NULL;
            }
        }
    }

    // Check if queue is shutdown
    if (queue->shutdown) {
        g_mutex_unlock(&queue->mutex);
        return NULL;
    }

    NvSiplMMBufferInfo *buffer_info = (NvSiplMMBufferInfo*)g_queue_pop_head(queue->queue);
    if (buffer_info) {
        queue->current_size--;
        g_cond_signal(&queue->condition);
    }

    g_mutex_unlock(&queue->mutex);

    return buffer_info;
}

/**
 * Flush all buffers from the queue
 */
void nvsipl_buffer_queue_flush(NvSiplBufferQueue *queue)
{
    if (!queue || !queue->queue) return;

    g_mutex_lock(&queue->mutex);

    guint flushed_count = 0;
    while (!g_queue_is_empty(queue->queue)) {
        NvSiplMMBufferInfo *nvmm_buffer_info = (NvSiplMMBufferInfo*)g_queue_pop_head(queue->queue);

        if (nvmm_buffer_info) {
            if (nvmm_buffer_info->is_valid && nvmm_buffer_info->gst_buffer) {
                g_info("NVSIPL: Releasing NVMM buffer during flush (frame %lu)", nvmm_buffer_info->frame_number);
                // Release the GstBuffer - no SIPL buffer release needed (interface handles that)
                gst_buffer_unref(nvmm_buffer_info->gst_buffer);
                nvmm_buffer_info->gst_buffer = nullptr;
                nvmm_buffer_info->is_valid = FALSE;
            }
            // Free the NVMM buffer info structure itself
            g_free(nvmm_buffer_info);
        }

        flushed_count++;
    }

    queue->current_size = 0;
    g_cond_broadcast(&queue->condition);

    g_mutex_unlock(&queue->mutex);
}

/**
 * Get current queue size
 */
guint nvsipl_buffer_queue_get_size(NvSiplBufferQueue *queue)
{
    if (!queue) return 0;

    g_mutex_lock(&queue->mutex);
    guint size = queue->current_size;
    g_mutex_unlock(&queue->mutex);

    return size;
}

/**
 * Clean up buffer info structure (SIPL release handled by buffer pool)
 */
void nvsipl_buffer_info_free(NvSiplMMBufferInfo *buffer_info)
{
    if (!buffer_info) return;

    // Clear NvBufSurface reference (actual surface cleanup handled by allocator)
    if (buffer_info->nvmm_nvbuf_surf) {
        buffer_info->nvmm_nvbuf_surf = nullptr;
    }

    buffer_info->is_valid = FALSE;
    buffer_info->frame_number = 0;
    buffer_info->timestamp = 0;

}
