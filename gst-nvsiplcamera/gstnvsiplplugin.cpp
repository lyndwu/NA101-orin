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

/*
 * Multi-pad SIPL camera source element (GstElement, push model)
 *
 * Creates one src pad per discovered sensor. Each pad has:
 *   - Its own NVMM buffer pool (NvBufSurfaceAllocate)
 *   - Its own buffer queue (producer-consumer, mutex-protected)
 *   - Its own push thread (pops queue → gst_pad_push)
 *
 * SIPL camera is a singleton — one Init/Start/Stop covers all sensors.
 * Per-sensor ISP0 callbacks route frames to the correct pad's queue.
 *
 * Pipeline usage:
 *   gst-launch-1.0 nvsiplsrc config-name=NOVA0 link-mask=0001 name=cam \
 *     cam.src_0 ! queue ! nv3dsink \
 *     cam.src_1 ! queue ! nv3dsink
 */

#include <gst/gst.h>
#include <gst/video/video.h>
#include <glib.h>
#include <iostream>
#include <chrono>
#include <vector>
#include <memory>
#include <atomic>
#include <algorithm>
#include <string>
#include <variant>

#include "gstnvsipl.h"
#include "NvSiplCameraInterface.h"
#include "NvNvSciBufHelper.h"
#include "nvbufsurface_nvscibuf.h"
#include "NvSiplCoEUtils.hpp"
#include "nvbufsurftransform.h"

using namespace nvsipl;

/* ========================================================================
 * Helpers
 * ======================================================================== */

struct DiscoveredSensor {
    uint32_t sensorId;
    std::string name;
    uint32_t width;
    uint32_t height;
    float fps;
};

/**
 * Iterate modules → sensorConfigs to enumerate all sensors.
 * Works for both CoEModule and GmslModule (std::visit on variant).
 */
static std::vector<DiscoveredSensor>
discover_sensors(const sensorconfig::SensorSystemConfig& config) {
    std::vector<DiscoveredSensor> sensors;
    for (const auto& module : config.modules) {
        std::visit([&](const auto& modType) {
            for (size_t s = 0; s < modType.sensorConfigs.size(); s++) {
                std::visit([&](const auto& sensorCfg) {
                    if (sensorCfg.vcInfoList.empty()) {
                        GST_WARNING("Sensor '%s' (id=%u) has no virtual channels, skipping",
                                    sensorCfg.name.c_str(), sensorCfg.id);
                        return;
                    }
                    DiscoveredSensor ds;
                    ds.sensorId = sensorCfg.id;
                    ds.name = sensorCfg.name;
                    ds.width = sensorCfg.vcInfoList[0].resolution.width;
                    ds.height = sensorCfg.vcInfoList[0].resolution.height;
                    ds.fps = sensorCfg.vcInfoList[0].fps;
                    sensors.push_back(ds);
                }, modType.sensorConfigs[s]);
            }
        }, module.moduleType);
    }
    return sensors;
}

static std::vector<uint32_t> parse_link_mask(const gchar *mask_str) {
    std::vector<uint32_t> masks;
    if (!mask_str || mask_str[0] == '\0') return masks;
    gchar *copy = g_strdup(mask_str);
    gchar *token = strtok(copy, " ,");
    while (token != nullptr) {
        masks.push_back(static_cast<uint32_t>(strtoul(token, nullptr, 16)));
        token = strtok(nullptr, " ,");
    }
    g_free(copy);
    return masks;
}

/* ========================================================================
 * GStreamer boilerplate
 * ======================================================================== */

GST_DEBUG_CATEGORY_STATIC(gst_nvsipl_debug);
#define GST_CAT_DEFAULT gst_nvsipl_debug

#define DEFAULT_NUM_BUFFERS 16
#define MIN_BUFFERS 4
#define MAX_BUFFERS 32
#define ICP_FRAME_DROP_TIMEOUT_SEC 5

#define CAPTURE_CAPS               \
    "video/x-raw(memory:NVMM), "   \
    "width = (int) [ 1, MAX ], "   \
    "height = (int) [ 1, MAX ], "  \
    "format = (string) NV12, " \
    "framerate = (fraction) [ 0, MAX ];"

enum
{
    PROP_0,
    PROP_BL_OUTPUT,
    PROP_JSON_FILE,
    PROP_NUM_ALLOCATED_SURFACES,
    PROP_CONFIG_NAME,
    PROP_LINK_MASK,
    PROP_NUM_BUFFERS,
};

/* Forward declarations */
GType gst_nvsipl_buffer_pool_get_type(void);

G_DEFINE_TYPE(GstNvSipl, gst_nvsipl, GST_TYPE_ELEMENT);
G_DEFINE_TYPE(GstNvSiplMemoryAllocator, gst_nvsipl_memory_allocator, GST_TYPE_ALLOCATOR);
G_DEFINE_TYPE(GstNvSiplBufferPool, gst_nvsipl_buffer_pool, GST_TYPE_BUFFER_POOL);

#define GST_TYPE_NVSIPL_BUFFER_POOL (gst_nvsipl_buffer_pool_get_type())
#define GST_NVSIPL_BUFFER_POOL(pool) ((GstNvSiplBufferPool *)pool)

/* Forward declarations */
static GstStateChangeReturn gst_nvsipl_change_state(GstElement *element, GstStateChange transition);

/* ========================================================================
 * Memory allocator (allocates NVMM NvBufSurface per buffer)
 * ======================================================================== */

static gpointer gst_nvsipl_memory_map(GstMemory *mem, gsize maxsize, GstMapFlags flags)
{
    (void)maxsize; (void)flags;
    GstNvSiplMemory *nv_mem = (GstNvSiplMemory *)mem;
    NvBufSurface *nvbuf_surf = NULL;
    gint ret = NvBufSurfaceFromFd(nv_mem->nvcam_buf->dmabuf_fd, (void **)(&nvbuf_surf));
    if (ret != 0 || nvbuf_surf == NULL) {
        GST_ERROR("NvBufSurfaceFromFd failed (ret=%d)", ret);
        return NULL;
    }
    return (gpointer)(nvbuf_surf);
}

static void gst_nvsipl_memory_unmap(GstMemory *mem) { (void)mem; }

static GstMemory *gst_nvsipl_memory_share(GstMemory *mem, gssize offset, gssize size)
{
    (void)mem; (void)offset; (void)size;
    g_assert_not_reached();
    return NULL;
}

/**
 * Allocate one NVMM buffer. The pad context's width/height are looked up
 * from the owner element's pad array using the pad_index stored during pool creation.
 */
static GstMemory *gst_nvsipl_memory_allocator_alloc(GstAllocator *allocator, gsize size, GstAllocationParams *params)
{
    (void)size; (void)params;
    GstNvSiplMemoryAllocator *nvsipl_allocator = GST_NVSIPL_MEMORY_ALLOCATOR(allocator);
    GstNvSipl *self = nvsipl_allocator->owner;

    if (!self) {
        GST_ERROR("Camera owner not set on allocator");
        return NULL;
    }

    /* Find the pad context for this allocator's pool.
     * The pool's pad_index is stored on the pool struct. */
    guint pad_index = nvsipl_allocator->pad_index;
    if (pad_index >= self->num_sensors) {
        GST_ERROR_OBJECT(self, "Invalid pad_index %u (num_sensors=%u)", pad_index, self->num_sensors);
        return NULL;
    }
    NvSiplPadContext *pad = &self->pads[pad_index];

    GstNvSiplMemory *mem = g_slice_new0(GstNvSiplMemory);
    GstNvSiplCameraSrcBuffer *nvbuf = g_slice_new0(GstNvSiplCameraSrcBuffer);

    NvBufSurfaceAllocateParams input_params = {{0}};
    input_params.params.width = pad->width;
    input_params.params.height = pad->height;
    input_params.params.layout = self->bl_output ? NVBUF_LAYOUT_BLOCK_LINEAR : NVBUF_LAYOUT_PITCH;
    input_params.params.colorFormat = NVBUF_COLOR_FORMAT_NV12_709_ER;
    input_params.params.memType = NVBUF_MEM_SURFACE_ARRAY;
    input_params.memtag = NvBufSurfaceTag_CAMERA;

    gint ret = NvBufSurfaceAllocate(&nvbuf->surf, 1, &input_params);
    if (ret != 0) {
        GST_ERROR_OBJECT(self, "NvBufSurfaceAllocate failed for pad %u: %d", pad_index, ret);
        g_slice_free(GstNvSiplCameraSrcBuffer, nvbuf);
        g_slice_free(GstNvSiplMemory, mem);
        return NULL;
    }

    nvbuf->surf->numFilled = 1;
    nvbuf->dmabuf_fd = nvbuf->surf->surfaceList[0].bufferDesc;

    GstMemoryFlags flags = GST_MEMORY_FLAG_NO_SHARE;
    gst_memory_init(GST_MEMORY_CAST(mem), flags, allocator, NULL,
                   sizeof(NvBufSurface), 0, 0, sizeof(NvBufSurface));
    mem->nvcam_buf = nvbuf;

    GST_DEBUG_OBJECT(self, "Allocated NVMM buffer for pad %u: %dx%d fd=%d",
                     pad_index, pad->width, pad->height, nvbuf->dmabuf_fd);
    return GST_MEMORY_CAST(mem);
}

static void gst_nvsipl_memory_allocator_free(GstAllocator *allocator, GstMemory *mem)
{
    (void)allocator;
    GstNvSiplMemory *nv_mem = (GstNvSiplMemory *)mem;
    GstNvSiplCameraSrcBuffer *nvbuf = nv_mem->nvcam_buf;
    if (nvbuf && nvbuf->surf) {
        NvBufSurfaceDestroy(nvbuf->surf);
        nvbuf->surf = nullptr;
    }
    g_slice_free(GstNvSiplCameraSrcBuffer, nvbuf);
    g_slice_free(GstNvSiplMemory, nv_mem);
}

static void gst_nvsipl_memory_allocator_class_init(GstNvSiplMemoryAllocatorClass *klass)
{
    GstAllocatorClass *allocator_class = (GstAllocatorClass *)klass;
    allocator_class->alloc = gst_nvsipl_memory_allocator_alloc;
    allocator_class->free = gst_nvsipl_memory_allocator_free;
}

static void gst_nvsipl_memory_allocator_init(GstNvSiplMemoryAllocator *allocator)
{
    GstAllocator *alloc = GST_ALLOCATOR_CAST(allocator);
    alloc->mem_type = GST_NVSIPL_MEMORY_TYPE;
    alloc->mem_map = gst_nvsipl_memory_map;
    alloc->mem_unmap = gst_nvsipl_memory_unmap;
    alloc->mem_share = gst_nvsipl_memory_share;
    GST_OBJECT_FLAG_SET(allocator, GST_ALLOCATOR_FLAG_CUSTOM_ALLOC);
}

/* ========================================================================
 * Buffer pool (per-pad — allocates NVMM buffers with pad-specific dimensions)
 * ======================================================================== */

static void gst_nvsipl_buffer_pool_finalize(GObject *object)
{
    GstNvSiplBufferPool *pool = GST_NVSIPL_BUFFER_POOL(object);
    if (pool->owner) {
        gst_object_unref(pool->owner);
        pool->owner = NULL;
    }
    if (pool->allocator) {
        gst_object_unref(pool->allocator);
        pool->allocator = NULL;
    }
    G_OBJECT_CLASS(gst_nvsipl_buffer_pool_parent_class)->finalize(object);
}

static GstFlowReturn
gst_nvsipl_buffer_pool_alloc_buffer(GstBufferPool *bpool,
                                    GstBuffer **buffer, GstBufferPoolAcquireParams *params)
{
    (void)params;
    GstNvSiplBufferPool *pool = GST_NVSIPL_BUFFER_POOL(bpool);
    GstAllocationParams alloc_params = { (GstMemoryFlags)0, 0, 0, 0 };
    GstMemory *mem = gst_nvsipl_memory_allocator_alloc(pool->allocator, sizeof(NvBufSurface), &alloc_params);
    g_return_val_if_fail(mem, GST_FLOW_ERROR);
    GstBuffer *buf = gst_buffer_new();
    gst_buffer_append_memory(buf, mem);
    *buffer = buf;
    return GST_FLOW_OK;
}

static void
gst_nvsipl_buffer_pool_release_buffer(GstBufferPool *bpool, GstBuffer *buffer)
{
    GST_BUFFER_POOL_CLASS(gst_nvsipl_buffer_pool_parent_class)->release_buffer(bpool, buffer);
}

static void gst_nvsipl_buffer_pool_class_init(GstNvSiplBufferPoolClass *klass)
{
    GObjectClass *gobject_class = (GObjectClass *)klass;
    GstBufferPoolClass *gstbufferpool_class = (GstBufferPoolClass *)klass;
    gobject_class->finalize = gst_nvsipl_buffer_pool_finalize;
    gstbufferpool_class->alloc_buffer = gst_nvsipl_buffer_pool_alloc_buffer;
    gstbufferpool_class->release_buffer = gst_nvsipl_buffer_pool_release_buffer;
}

static void gst_nvsipl_buffer_pool_init(GstNvSiplBufferPool *pool)
{
    pool->allocator = (GstAllocator *)g_object_new(gst_nvsipl_memory_allocator_get_type(), NULL);
}

/* ========================================================================
 * Properties
 * ======================================================================== */

static void gst_nvsipl_set_property(GObject *object, guint prop_id,
                                    const GValue *value, GParamSpec *pspec)
{
    GstNvSipl *nvsipl = GST_NVSIPL(object);
    switch (prop_id) {
    case PROP_BL_OUTPUT:
        nvsipl->bl_output = g_value_get_boolean(value);
        break;
    case PROP_JSON_FILE:
        g_free(nvsipl->jsonFile);
        nvsipl->jsonFile = g_value_dup_string(value);
        break;
    case PROP_NUM_ALLOCATED_SURFACES:
        nvsipl->num_allocated_surfaces = g_value_get_uint(value);
        break;
    case PROP_CONFIG_NAME:
        g_free(nvsipl->config_name);
        nvsipl->config_name = g_value_dup_string(value);
        break;
    case PROP_LINK_MASK:
        g_free(nvsipl->link_mask_str);
        nvsipl->link_mask_str = g_value_dup_string(value);
        break;
    case PROP_NUM_BUFFERS:
        nvsipl->num_buffers = g_value_get_int(value);
        break;
    default:
        G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
        break;
    }
}

static void gst_nvsipl_get_property(GObject *object, guint prop_id,
                                    GValue *value, GParamSpec *pspec)
{
    GstNvSipl *nvsipl = GST_NVSIPL(object);
    switch (prop_id) {
    case PROP_BL_OUTPUT:
        g_value_set_boolean(value, nvsipl->bl_output);
        break;
    case PROP_JSON_FILE:
        g_value_set_string(value, nvsipl->jsonFile);
        break;
    case PROP_NUM_ALLOCATED_SURFACES:
        g_value_set_uint(value, nvsipl->num_allocated_surfaces);
        break;
    case PROP_CONFIG_NAME:
        g_value_set_string(value, nvsipl->config_name);
        break;
    case PROP_LINK_MASK:
        g_value_set_string(value, nvsipl->link_mask_str);
        break;
    case PROP_NUM_BUFFERS:
        g_value_set_int(value, nvsipl->num_buffers);
        break;
    default:
        G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
        break;
    }
}

/* ========================================================================
 * Per-sensor frame callback (SIPL ISP0 thread → pad queue)
 * ======================================================================== */

static void nvsipl_sensor_frame_callback(guint sensorIdx, const NvSiplFrame& frame,
                                          GstNvSipl* nvsipl)
{
    NvSiplPadContext *pad = &nvsipl->pads[sensorIdx];

    if (!g_atomic_int_get(&pad->active) || !pad->pool) return;

    NvBufSurface *nvbuf_siplsurf = frame.nvbufSurface;
    if (!nvbuf_siplsurf) {
        GST_ERROR_OBJECT(nvsipl, "Sensor %u: NULL NvBufSurface in frame", sensorIdx);
        return;
    }

    /* Acquire NVMM buffer from this pad's pool */
    GstBuffer *nvmm_gst_buffer = nullptr;
    GstFlowReturn acquire_ret = gst_buffer_pool_acquire_buffer(pad->pool, &nvmm_gst_buffer, NULL);
    if (acquire_ret != GST_FLOW_OK || !nvmm_gst_buffer) {
        GST_WARNING_OBJECT(nvsipl, "Sensor %u: pool acquire failed (%d), dropping frame %u",
                           sensorIdx, acquire_ret, frame.frameNumber);
        return;
    }

    /* Map NVMM buffer to get NvBufSurface for VIC transform */
    GstMemory *nvmm_mem = gst_buffer_peek_memory(nvmm_gst_buffer, 0);
    GstMapInfo map_info;
    if (!nvmm_mem || !gst_memory_map(nvmm_mem, &map_info, GST_MAP_WRITE)) {
        GST_ERROR_OBJECT(nvsipl, "Sensor %u: failed to map NVMM memory", sensorIdx);
        gst_buffer_unref(nvmm_gst_buffer);
        return;
    }

    GstNvSiplMemory *nv_mem = (GstNvSiplMemory *)nvmm_mem;
    NvBufSurface *nvmm_nvbuf_surf = nv_mem->nvcam_buf->surf;
    if (!nvmm_nvbuf_surf) {
        GST_ERROR_OBJECT(nvsipl, "Sensor %u: NULL NVMM NvBufSurface", sensorIdx);
        gst_memory_unmap(nvmm_mem, &map_info);
        gst_buffer_unref(nvmm_gst_buffer);
        return;
    }

    /* VIC transform: SIPL buffer → NVMM buffer
     *
     * NvBufSurfTransform uses the default global VIC session here since no
     * per-thread session is set. The default session has an internal blit_mutex
     * that serializes concurrent transforms across all SIPL callback threads.
     * This is safe but means multi-sensor VIC blits are sequential.
     *
     * If VIC becomes a throughput bottleneck with many sensors, call
     * NvBufSurfTransformSetSessionParams() once per callback thread to give
     * each its own NvVic handle and eliminate the serialization.
     */
    {
        NvBufSurfTransformParams transform_params = {0};
        NvBufSurfTransformRect src_rect = {0}, dest_rect = {0};

        src_rect.width = nvbuf_siplsurf->surfaceList[0].planeParams.width[0];
        src_rect.height = nvbuf_siplsurf->surfaceList[0].planeParams.height[0];
        dest_rect.width = nvmm_nvbuf_surf->surfaceList[0].planeParams.width[0];
        dest_rect.height = nvmm_nvbuf_surf->surfaceList[0].planeParams.height[0];
        transform_params.src_rect = &src_rect;
        transform_params.dst_rect = &dest_rect;

        NvBufSurfTransform_Error transform_err =
            NvBufSurfTransform(nvbuf_siplsurf, nvmm_nvbuf_surf, &transform_params);
        if (transform_err != NvBufSurfTransformError_Success) {
            GST_ERROR_OBJECT(nvsipl, "Sensor %u: NvBufSurfTransform failed (%d), dropping frame",
                             sensorIdx, static_cast<int>(transform_err));
            gst_memory_unmap(nvmm_mem, &map_info);
            gst_buffer_unref(nvmm_gst_buffer);
            return;
        }
    }

    gst_memory_unmap(nvmm_mem, &map_info);

    /* Push NVMM buffer info to pad's queue */
    NvSiplMMBufferInfo *info = g_new0(NvSiplMMBufferInfo, 1);
    info->gst_buffer = nvmm_gst_buffer;
    info->nvmm_nvbuf_surf = nvmm_nvbuf_surf;
    info->frame_number = frame.frameNumber;
    info->timestamp = frame.timestamp;
    info->is_valid = TRUE;

    if (!nvsipl_buffer_queue_push(pad->buffer_queue, info, 1000)) {
        GST_DEBUG_OBJECT(nvsipl, "Sensor %u: queue push failed (shutting down?)", sensorIdx);
        gst_buffer_unref(nvmm_gst_buffer);
        g_free(info);
    }
}

/* ========================================================================
 * Per-pad push thread (pops from queue → gst_pad_push)
 * ======================================================================== */

static gpointer pad_push_thread_func(gpointer data)
{
    NvSiplPadContext *pad = (NvSiplPadContext *)data;
    GstNvSipl *nvsipl = GST_NVSIPL(gst_pad_get_parent(pad->srcpad));
    guint consecutive_timeouts = 0;
    GstClockTime base_time = GST_ELEMENT_CAST(nvsipl)->base_time;
    GstClock *clock = gst_element_get_clock(GST_ELEMENT_CAST(nvsipl));

    GST_INFO_OBJECT(nvsipl, "Push thread started for src_%u (sensorId=%u)",
                    pad->sensor_id, pad->sensor_id);

    /* Send stream-start event (required before first buffer push) */
    {
        gchar *stream_id = g_strdup_printf("nvsiplsrc-sensor-%u", pad->sensor_id);
        gst_pad_push_event(pad->srcpad, gst_event_new_stream_start(stream_id));
        g_free(stream_id);
    }

    /* Send caps event */
    {
        GstCaps *caps = gst_caps_new_simple("video/x-raw",
            "format", G_TYPE_STRING, "NV12",
            "width", G_TYPE_INT, pad->width,
            "height", G_TYPE_INT, pad->height,
            "framerate", GST_TYPE_FRACTION, pad->fps_n, pad->fps_d,
            NULL);
        GstCapsFeatures *features = gst_caps_features_new("memory:NVMM", NULL);
        gst_caps_set_features(caps, 0, features);
        gst_pad_push_event(pad->srcpad, gst_event_new_caps(caps));
        gst_caps_unref(caps);
    }

    /* Send segment event (required before first buffer push) */
    {
        GstSegment segment;
        gst_segment_init(&segment, GST_FORMAT_TIME);
        gst_pad_push_event(pad->srcpad, gst_event_new_segment(&segment));
    }

    while (g_atomic_int_get(&pad->active)) {
        NvSiplMMBufferInfo *info = nvsipl_buffer_queue_pop(pad->buffer_queue, 2000);
        if (!info) {
            consecutive_timeouts++;
            if (consecutive_timeouts >= (ICP_FRAME_DROP_TIMEOUT_SEC * 1000 / 2000)) {
                GST_WARNING_OBJECT(nvsipl, "src_%u: no frames for %u seconds — possible frame drop or disconnect",
                                   pad->sensor_id, ICP_FRAME_DROP_TIMEOUT_SEC);
            }
            continue;
        }
        consecutive_timeouts = 0;

        GstBuffer *buf = info->gst_buffer;

        /* Set timestamps for downstream muxing/encoding
         * PTS = current clock time - base_time (running time)
         * Duration = 1/fps in nanoseconds */
        if (clock) {
            GstClockTime now = gst_clock_get_time(clock);
            GST_BUFFER_PTS(buf) = now - base_time;
        } else {
            GST_BUFFER_PTS(buf) = GST_CLOCK_TIME_NONE;
        }
        GST_BUFFER_DURATION(buf) = gst_util_uint64_scale_int(GST_SECOND, pad->fps_d, pad->fps_n);

        /* Set auxdata metadata */
        GstMemory *mem = gst_buffer_peek_memory(buf, 0);
        if (mem) {
            GstNvSiplMemory *nvsipl_mem = (GstNvSiplMemory *)mem;
            nvsipl_mem->auxData.frame_num = info->frame_number;
            nvsipl_mem->auxData.timestamp = info->timestamp;
        }

        g_free(info);

        GstFlowReturn ret = gst_pad_push(pad->srcpad, buf);
        if (ret != GST_FLOW_OK) {
            GST_WARNING_OBJECT(nvsipl, "Pad push failed on src_%u: %s",
                              pad->sensor_id, gst_flow_get_name(ret));
            if (ret == GST_FLOW_FLUSHING || ret == GST_FLOW_EOS) break;
        }

        nvsipl->frame_count++;
        pad->pad_frame_count++;

        /* Check per-pad frame limit */
        if (nvsipl->num_buffers > 0 &&
            pad->pad_frame_count >= (guint64)nvsipl->num_buffers) {
            GST_INFO_OBJECT(nvsipl, "src_%u: reached num-buffers limit (%d), sending EOS",
                           pad->sensor_id, nvsipl->num_buffers);
            gst_pad_push_event(pad->srcpad, gst_event_new_eos());
            break;
        }
    }

    if (clock) gst_object_unref(clock);

    GST_INFO_OBJECT(nvsipl, "Push thread exiting for src_%u", pad->sensor_id);
    gst_object_unref(nvsipl);
    return NULL;
}

/* ========================================================================
 * Pad and pool setup
 * ======================================================================== */

/**
 * Create src pads — one per discovered sensor.
 * Called during NULL→READY after sensor discovery.
 */
static gboolean gst_nvsipl_setup_pads(GstNvSipl *nvsipl)
{
    const auto& config = nvsipl->camera_interface->GetSensorSystemConfig();
    auto sensors = discover_sensors(config);
    nvsipl->num_sensors = sensors.size();

    GST_INFO_OBJECT(nvsipl, "Discovered %u sensors across %zu modules",
                    nvsipl->num_sensors, config.modules.size());

    if (nvsipl->num_sensors == 0 || nvsipl->num_sensors > MAX_SENSORS) {
        GST_ERROR_OBJECT(nvsipl, "Invalid sensor count: %u (max %d)",
                         nvsipl->num_sensors, MAX_SENSORS);
        return FALSE;
    }

    for (guint i = 0; i < nvsipl->num_sensors; i++) {
        const auto& ds = sensors[i];
        NvSiplPadContext *pad = &nvsipl->pads[i];
        gchar *pad_name = g_strdup_printf("src_%u", i);

        GST_INFO_OBJECT(nvsipl, "Creating pad %s for sensor %u (%s): %ux%u @ %.1f fps",
                         pad_name, ds.sensorId, ds.name.c_str(),
                         ds.width, ds.height, ds.fps);

        /* Create caps for this pad */
        gint caps_fps_n, caps_fps_d;
        gst_util_double_to_fraction(static_cast<double>(ds.fps), &caps_fps_n, &caps_fps_d);
        GstCaps *pad_caps = gst_caps_new_simple("video/x-raw",
            "format", G_TYPE_STRING, "NV12",
            "width", G_TYPE_INT, (gint)ds.width,
            "height", G_TYPE_INT, (gint)ds.height,
            "framerate", GST_TYPE_FRACTION, caps_fps_n, caps_fps_d,
            NULL);
        GstCapsFeatures *features = gst_caps_features_new("memory:NVMM", NULL);
        gst_caps_set_features(pad_caps, 0, features);

        /* Create pad from template */
        GstPadTemplate *templ = gst_pad_template_new(pad_name, GST_PAD_SRC,
                                                      GST_PAD_ALWAYS, pad_caps);
        pad->srcpad = gst_pad_new_from_template(templ, pad_name);
        gst_pad_set_active(pad->srcpad, TRUE);
        gst_element_add_pad(GST_ELEMENT(nvsipl), pad->srcpad);

        /* Initialize per-pad state */
        pad->sensor_id = ds.sensorId;
        pad->width = ds.width;
        pad->height = ds.height;
        gst_util_double_to_fraction(static_cast<double>(ds.fps), &pad->fps_n, &pad->fps_d);
        pad->buffer_queue = nvsipl_buffer_queue_new(MAX_BUFFERS);
        pad->pool = NULL;
        pad->push_thread = NULL;
        g_atomic_int_set(&pad->active, FALSE);

        g_free(pad_name);
        gst_caps_unref(pad_caps);
        gst_object_unref(templ);
    }

    return TRUE;
}

/**
 * Create per-pad buffer pools and initialize SIPL for all sensors.
 * Called during READY→PAUSED.
 */
static gboolean gst_nvsipl_initialize_and_create_pools(GstNvSipl *nvsipl)
{
    /* Initialize SIPL camera (all sensors) */
    SIPLStatus status = nvsipl->camera_interface->Initialize(*nvsipl->config);
    if (status != NVSIPL_STATUS_OK) {
        GST_ERROR_OBJECT(nvsipl, "Camera Initialize failed: %d", status);
        return FALSE;
    }

    /* Setup buffers, sync, auto-control, callbacks for each sensor */
    for (guint i = 0; i < nvsipl->num_sensors; i++) {
        NvSiplPadContext *pad = &nvsipl->pads[i];

        /* ICP buffers */
        if (nvsipl->config->enableICP) {
            status = nvsipl->camera_interface->SetupICPBuffers(i, 4U);
            if (status != NVSIPL_STATUS_OK) {
                GST_ERROR_OBJECT(nvsipl, "SetupICPBuffers failed for sensor %u: %d", i, status);
                return FALSE;
            }
        }

        /* ISP buffers */
        status = nvsipl->camera_interface->SetupISPBuffers(i, nvsipl->num_allocated_surfaces, nvsipl->bl_output);
        if (status != NVSIPL_STATUS_OK) {
            GST_ERROR_OBJECT(nvsipl, "SetupISPBuffers failed for sensor %u: %d", i, status);
            return FALSE;
        }

        /* Auto-control (AE/AWB) */
        if (nvsipl->config->enableAutoControl) {
            status = nvsipl->camera_interface->RegisterAutoControlPlugin(i);
            if (status != NVSIPL_STATUS_OK) {
                GST_ERROR_OBJECT(nvsipl, "RegisterAutoControlPlugin failed for sensor %u: %d", i, status);
                return FALSE;
            }
        }

        /* Per-sensor frame callback — routes to this pad's queue */
        guint sensorIdx = i;
        nvsipl->camera_interface->SetReadyFrameCallback(i,
            [nvsipl, sensorIdx](const NvSiplFrame& frame) {
                nvsipl_sensor_frame_callback(sensorIdx, frame, nvsipl);
            });

        /* Create buffer pool for this pad */
        pad->pool = (GstBufferPool *)g_object_new(GST_TYPE_NVSIPL_BUFFER_POOL, NULL);
        GstNvSiplBufferPool *nvsipl_pool = GST_NVSIPL_BUFFER_POOL(pad->pool);
        nvsipl_pool->owner = (GstElement *)gst_object_ref(GST_ELEMENT(nvsipl));
        GstNvSiplMemoryAllocator *allocator = (GstNvSiplMemoryAllocator *)nvsipl_pool->allocator;
        allocator->owner = nvsipl;
        allocator->pad_index = i;

        GstCaps *caps = gst_pad_get_current_caps(pad->srcpad);
        if (!caps) {
            caps = gst_caps_new_simple("video/x-raw",
                "format", G_TYPE_STRING, "NV12",
                "width", G_TYPE_INT, pad->width,
                "height", G_TYPE_INT, pad->height,
                "framerate", GST_TYPE_FRACTION, pad->fps_n, pad->fps_d,
                NULL);
            GstCapsFeatures *features = gst_caps_features_new("memory:NVMM", NULL);
            gst_caps_set_features(caps, 0, features);
        }

        GstStructure *pool_config = gst_buffer_pool_get_config(pad->pool);
        gst_buffer_pool_config_set_allocator(pool_config, GST_ALLOCATOR(allocator), NULL);
        gst_buffer_pool_config_set_params(pool_config, caps, sizeof(NvBufSurface),
                                          nvsipl->num_allocated_surfaces,
                                          nvsipl->num_allocated_surfaces);
        gst_buffer_pool_set_config(pad->pool, pool_config);
        gst_buffer_pool_set_active(pad->pool, TRUE);
        gst_caps_unref(caps);

        GST_INFO_OBJECT(nvsipl, "Pool created for pad src_%u (%dx%d)", i, pad->width, pad->height);
    }

    return TRUE;
}

/* ========================================================================
 * State change handler
 * ======================================================================== */

static GstStateChangeReturn
gst_nvsipl_change_state(GstElement *element, GstStateChange transition)
{
    GstNvSipl *nvsipl = GST_NVSIPL(element);
    GstStateChangeReturn ret;

    /* Upward transitions (before chaining to parent) */
    switch (transition) {
    case GST_STATE_CHANGE_NULL_TO_READY:
    {
        GST_INFO_OBJECT(nvsipl, "NULL→READY: Discovering sensors...");

        /* Create camera interface */
        nvsipl->camera_interface = new NvSiplCameraInterface();

        /* Set config from properties */
        nvsipl->config->jsonFilePath = nvsipl->jsonFile ? nvsipl->jsonFile : "";
        nvsipl->config->platformConfigName = nvsipl->config_name ? nvsipl->config_name : "";
        nvsipl->config->linkMasks = parse_link_mask(nvsipl->link_mask_str);
        nvsipl->config->disableAuth = !nvsipl->config->linkMasks.empty();
        nvsipl->config->enableISP0 = TRUE;
        nvsipl->config->enableICP = TRUE;
        nvsipl->config->enableAutoControl = TRUE;
        nvsipl->config->useInternalThreads = TRUE;
        nvsipl->config->maxISP0Buffers = MAX_ISP_BUFFERS;
        nvsipl->config->maxISP1Buffers = MAX_ISP_BUFFERS;
        nvsipl->config->maxISP2Buffers = MAX_ISP_BUFFERS;
        nvsipl->config->maxCaptureBuffers = MAX_CAPTURE_BUFFERS;
        nvsipl->config->captureTimeoutMs = CAPTURE_TIMEOUT_MS;

        nvsipl->camera_interface->SetSiplCameraConfig(*nvsipl->config);

        /* Discover sensors (ParseDatabase → ParseJsonFile → GetSensorSystemConfig → ApplyMask) */
        SIPLStatus status = nvsipl->camera_interface->SetupCameraSystemConfig();
        if (status != NVSIPL_STATUS_OK) {
            GST_ERROR_OBJECT(nvsipl, "SetupCameraSystemConfig failed: %d", status);
            return GST_STATE_CHANGE_FAILURE;
        }

        /* Create pads based on discovered sensors */
        if (!gst_nvsipl_setup_pads(nvsipl)) {
            GST_ERROR_OBJECT(nvsipl, "Failed to setup pads");
            return GST_STATE_CHANGE_FAILURE;
        }

        nvsipl->cameras_discovered = TRUE;
        GST_INFO_OBJECT(nvsipl, "NULL→READY: %u pads created", nvsipl->num_sensors);
        break;
    }

    case GST_STATE_CHANGE_READY_TO_PAUSED:
    {
        GST_INFO_OBJECT(nvsipl, "READY→PAUSED: Initializing SIPL and creating pools...");

        if (!gst_nvsipl_initialize_and_create_pools(nvsipl)) {
            GST_ERROR_OBJECT(nvsipl, "Failed to initialize SIPL and create pools");
            return GST_STATE_CHANGE_FAILURE;
        }

        /* Mark pads active (push threads will be created in PAUSED→PLAYING) */
        for (guint i = 0; i < nvsipl->num_sensors; i++) {
            g_atomic_int_set(&nvsipl->pads[i].active, TRUE);
        }

        GST_INFO_OBJECT(nvsipl, "READY→PAUSED: SIPL initialized, pools active");
        break;
    }

    case GST_STATE_CHANGE_PAUSED_TO_PLAYING:
    {
        GST_INFO_OBJECT(nvsipl, "PAUSED→PLAYING: Starting push threads and capture...");

        /* Start push threads BEFORE capture (so they're ready to consume) */
        for (guint i = 0; i < nvsipl->num_sensors; i++) {
            gchar *name = g_strdup_printf("nvsiplpush_%u", i);
            nvsipl->pads[i].push_thread = g_thread_new(name, pad_push_thread_func,
                                                        &nvsipl->pads[i]);
            g_free(name);
        }

        /* Start SIPL capture — all sensors start together */
        SIPLStatus status = nvsipl->camera_interface->StartCapture();
        if (status != NVSIPL_STATUS_OK) {
            GST_ERROR_OBJECT(nvsipl, "StartCapture failed: %d — stopping push threads", status);
            for (guint i = 0; i < nvsipl->num_sensors; i++) {
                g_atomic_int_set(&nvsipl->pads[i].active, FALSE);
            }
            for (guint i = 0; i < nvsipl->num_sensors; i++) {
                if (nvsipl->pads[i].buffer_queue) {
                    nvsipl_buffer_queue_flush(nvsipl->pads[i].buffer_queue);
                }
            }
            for (guint i = 0; i < nvsipl->num_sensors; i++) {
                if (nvsipl->pads[i].push_thread) {
                    g_thread_join(nvsipl->pads[i].push_thread);
                    nvsipl->pads[i].push_thread = NULL;
                }
            }
            return GST_STATE_CHANGE_FAILURE;
        }

        nvsipl->capture_started = TRUE;
        GST_INFO_OBJECT(nvsipl, "PAUSED→PLAYING: Capture started, %u streams active", nvsipl->num_sensors);
        break;
    }

    default:
        break;
    }

    /* Chain to parent for actual state transition */
    ret = GST_ELEMENT_CLASS(gst_nvsipl_parent_class)->change_state(element, transition);
    if (ret == GST_STATE_CHANGE_FAILURE) return ret;

    /* Live source — tell pipeline not to wait for preroll in PAUSED */
    if (transition == GST_STATE_CHANGE_READY_TO_PAUSED) {
        ret = GST_STATE_CHANGE_NO_PREROLL;
    }

    /* Downward transitions (after chaining to parent) */
    switch (transition) {
    case GST_STATE_CHANGE_PLAYING_TO_PAUSED:
    {
        GST_INFO_OBJECT(nvsipl, "PLAYING→PAUSED: Stopping capture and push threads...");

        /* Step 1: Stop SIPL capture — no more callbacks after this returns */
        if (nvsipl->camera_interface) {
            nvsipl->camera_interface->StopCapture();
        }

        /* Step 2: Signal push threads to stop */
        for (guint i = 0; i < nvsipl->num_sensors; i++) {
            g_atomic_int_set(&nvsipl->pads[i].active, FALSE);
        }

        /* Step 3: Flush queues — wakes blocked push threads */
        for (guint i = 0; i < nvsipl->num_sensors; i++) {
            if (nvsipl->pads[i].buffer_queue) {
                nvsipl_buffer_queue_flush(nvsipl->pads[i].buffer_queue);
            }
        }

        /* Step 4: Join push threads */
        for (guint i = 0; i < nvsipl->num_sensors; i++) {
            if (nvsipl->pads[i].push_thread) {
                g_thread_join(nvsipl->pads[i].push_thread);
                nvsipl->pads[i].push_thread = NULL;
            }
        }

        /* Step 5: Deactivate pools (safe — no threads accessing them) */
        for (guint i = 0; i < nvsipl->num_sensors; i++) {
            if (nvsipl->pads[i].pool && gst_buffer_pool_is_active(nvsipl->pads[i].pool)) {
                gst_buffer_pool_set_active(nvsipl->pads[i].pool, FALSE);
            }
        }

        nvsipl->capture_started = FALSE;
        GST_INFO_OBJECT(nvsipl, "PLAYING→PAUSED: All streams stopped");
        break;
    }

    case GST_STATE_CHANGE_READY_TO_NULL:
    {
        GST_INFO_OBJECT(nvsipl, "READY→NULL: Cleaning up...");

        for (guint i = 0; i < nvsipl->num_sensors; i++) {
            if (nvsipl->pads[i].buffer_queue) {
                nvsipl_buffer_queue_free(nvsipl->pads[i].buffer_queue);
                nvsipl->pads[i].buffer_queue = NULL;
            }
            if (nvsipl->pads[i].pool) {
                gst_object_unref(nvsipl->pads[i].pool);
                nvsipl->pads[i].pool = NULL;
            }
        }

        if (nvsipl->camera_interface) {
            delete nvsipl->camera_interface;
            nvsipl->camera_interface = nullptr;
        }

        GST_INFO_OBJECT(nvsipl, "READY→NULL: Cleanup complete");
        break;
    }

    default:
        break;
    }

    return ret;
}

/* ========================================================================
 * Element init / finalize / class_init
 * ======================================================================== */

static void gst_nvsipl_finalize(GObject *object)
{
    GstNvSipl *nvsipl = GST_NVSIPL(object);

    if (nvsipl->camera_interface) {
        delete nvsipl->camera_interface;
        nvsipl->camera_interface = nullptr;
    }

    delete nvsipl->config;
    nvsipl->config = nullptr;

    g_free(nvsipl->jsonFile);
    g_free(nvsipl->config_name);
    g_free(nvsipl->link_mask_str);

    g_mutex_clear(&nvsipl->cleanup_mutex);
    G_OBJECT_CLASS(gst_nvsipl_parent_class)->finalize(object);
}

static void gst_nvsipl_class_init(GstNvSiplClass* klass)
{
    GObjectClass *gobject_class = (GObjectClass *)klass;
    GstElementClass *gstelement_class = (GstElementClass *)klass;

    gobject_class->set_property = gst_nvsipl_set_property;
    gobject_class->get_property = gst_nvsipl_get_property;
    gobject_class->finalize = gst_nvsipl_finalize;

    /* State changes replace GstBaseSrc start/stop/create */
    gstelement_class->change_state = gst_nvsipl_change_state;

    /* Properties */
    g_object_class_install_property(gobject_class, PROP_BL_OUTPUT,
        g_param_spec_boolean("bl-output", "BL Output",
            "Block Linear output (TRUE) or Pitch Linear (FALSE)", TRUE,
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    g_object_class_install_property(gobject_class, PROP_JSON_FILE,
        g_param_spec_string("json-file", "JSON File",
            "Path to JSON config file (CoE or GMSL). Optional if database has the config.", "",
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    g_object_class_install_property(gobject_class, PROP_NUM_ALLOCATED_SURFACES,
        g_param_spec_uint("num-surfaces", "Number of Allocated Surfaces",
            "Number of NVMM buffers per pad", MIN_BUFFERS, MAX_BUFFERS, DEFAULT_NUM_BUFFERS,
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    g_object_class_install_property(gobject_class, PROP_CONFIG_NAME,
        g_param_spec_string("config-name", "Config Name",
            "Platform config name for GetSensorSystemConfig (e.g., 'NOVA0', 'VB1940'). Required.", "",
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    g_object_class_install_property(gobject_class, PROP_LINK_MASK,
        g_param_spec_string("link-mask", "Link Mask",
            "GMSL link enable mask in hex (e.g., '0001'). Required for GMSL configs. "
            "Space/comma-separated for multiple transports (e.g., '0001 0001').", "",
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    g_object_class_install_property(gobject_class, PROP_NUM_BUFFERS,
        g_param_spec_int("num-buffers", "Number of Buffers",
            "Number of buffers to push per pad before sending EOS (-1 = unlimited)",
            -1, G_MAXINT, -1,
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    gst_element_class_set_details_simple(gstelement_class,
                                         "NVIDIA SIPL Camera Source",
                                         "Source/Video",
                                         "Multi-pad camera source using NVIDIA SIPL (CoE + GMSL). "
                                         "Creates one src pad per discovered sensor.",
                                         "Anuma Rathore <arathore@nvidia.com>");

    /* Pad template — actual pads are created dynamically during NULL→READY */
    GstCaps *template_caps = gst_caps_from_string(CAPTURE_CAPS);
    GstPadTemplate *src_templ = gst_pad_template_new("src_%u", GST_PAD_SRC,
                                                      GST_PAD_SOMETIMES, template_caps);
    gst_element_class_add_pad_template(gstelement_class, src_templ);
    gst_caps_unref(template_caps);
}

static void gst_nvsipl_init(GstNvSipl* nvsipl)
{
    nvsipl->camera_interface = nullptr;
    nvsipl->config = new NvSiplCameraConfig();
    nvsipl->num_allocated_surfaces = DEFAULT_NUM_BUFFERS;
    nvsipl->bl_output = TRUE;
    nvsipl->jsonFile = nullptr;
    nvsipl->config_name = nullptr;
    nvsipl->link_mask_str = nullptr;
    nvsipl->num_sensors = 0;
    nvsipl->cameras_discovered = FALSE;
    nvsipl->capture_started = FALSE;
    nvsipl->frame_count = 0;
    nvsipl->num_buffers = -1;
    nvsipl->cleanup_done = FALSE;
    g_mutex_init(&nvsipl->cleanup_mutex);

    memset(nvsipl->pads, 0, sizeof(nvsipl->pads));
}

/* ========================================================================
 * Plugin registration
 * ======================================================================== */

static gboolean plugin_init(GstPlugin *plugin)
{
    GST_DEBUG_CATEGORY_INIT(gst_nvsipl_debug, "nvsiplsrc", 0, "nvsiplsrc");
    return gst_element_register(plugin, "nvsiplsrc", GST_RANK_PRIMARY, GST_TYPE_NVSIPL);
}

#ifndef PACKAGE
#define PACKAGE "nvsiplsrc"
#endif

GST_PLUGIN_DEFINE(
    GST_VERSION_MAJOR,
    GST_VERSION_MINOR,
    nvsiplsrc,
    "NVIDIA SIPL Multi-Pad Camera Source (CoE + GMSL)",
    plugin_init,
    "1.0",
    "Proprietary",
    "GStreamer",
    "http://nvidia.com/")
