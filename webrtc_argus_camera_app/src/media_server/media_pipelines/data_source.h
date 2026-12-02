/*
 * SPDX-FileCopyrightText: Copyright (c) 2024 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

#pragma once

#include "logger.h"
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <atomic>
#include "media_server/webrtc_streamer/inc/nvvideoencoder.h"

#include <gst/gst.h>
#include <gst/app/gstappsink.h>

#include <api/media_stream_interface.h>
#include <api/notifier.h>
#include <api/video/video_frame.h>
#include <api/video/video_sink_interface.h>
#include <media/base/video_broadcaster.h>

typedef struct FrameSize FrameSize;

struct FrameSize
{
    FrameSize () : m_width(0), m_height(0)
    {}
    FrameSize (uint32_t w, uint32_t h) : m_width(w), m_height(h)
    {}
    void operator=(const FrameSize& size)
    {
        this->m_width = size.m_width;
        this->m_height = size.m_height;
    }
    int getPixels() { return m_width * m_height; }
    uint32_t m_width;
    uint32_t m_height;
};

class DataSource
{
public:
    DataSource(shared_ptr<NvEncoderVideoConsumer> enc) : m_videoEnc(enc) {
        m_sourceWidth = 1920;
        m_sourceHeight = 1080;
    }

    bool pipeline();
    void stopPipeline();

    shared_ptr<NvEncoderVideoConsumer> getEnc() { return m_videoEnc; }

    int m_sourceWidth;
    int m_sourceHeight;
    int m_targetWidth;
    int m_targetHeight;

private:
    shared_ptr<NvEncoderVideoConsumer> m_videoEnc;
    GstElement* m_pipeline;
};
