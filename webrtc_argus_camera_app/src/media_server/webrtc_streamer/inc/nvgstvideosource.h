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
#include "nvvideoencoder.h"
#include "media_server/media_pipelines/data_source.h"

#include <gst/gst.h>
#include <gst/app/gstappsink.h>

#include <api/media_stream_interface.h>
#include <api/notifier.h>
#include <api/video/video_frame.h>
#include <api/video/video_sink_interface.h>
#include <media/base/video_broadcaster.h>
#include <rtc_base/ref_counted_object.h>

class NvGstVideoSource : public webrtc::Notifier<webrtc::VideoTrackSourceInterface>
{
public:
    static rtc::scoped_refptr<NvGstVideoSource> Create()
    {
        return rtc::make_ref_counted<NvGstVideoSource>();
    }

    NvGstVideoSource()
    {
        m_videoConsumer.reset(new NvEncoderVideoConsumer());
        m_source.reset(new DataSource(m_videoConsumer));
        m_peerid = generate_uuid();
        m_videowebRTCSender.reset(new VideoWebRTCSender());
    }

    virtual ~NvGstVideoSource()
    {
        LOG(info) << "Entry " << __METHOD_NAME__ << " m_peerid = " << m_peerid <<  endl;
        if(m_task != nullptr)
        {
            m_task->join();
            delete m_task;
        }
    }

    /// Implements VideoTrackSourceInterface
    bool is_screencast() const override { return false; }
    absl::optional<bool> needs_denoising() const override { return absl::nullopt; }
    bool GetStats(Stats* stats) override { return false; }

    /// Implements MediaSourceInterface
    SourceState state() const override { return m_state; }
    bool remote() const override { return false; }

    bool SupportsEncodedOutput() const override { return false; }
    void GenerateKeyFrame() override {}
    void AddEncodedSink(rtc::VideoSinkInterface<webrtc::RecordableEncodedFrame>* sink) override {}
    void RemoveEncodedSink(rtc::VideoSinkInterface<webrtc::RecordableEncodedFrame>* sink) override {}

    void startStream()
    {
        m_task = new std::thread([this]() { m_source->pipeline(); } );
    }

    void AddOrUpdateSink(rtc::VideoSinkInterface<webrtc::VideoFrame> *sink, const rtc::VideoSinkWants &wants) override
    {
        LOG(info) << __METHOD_NAME__ << endl;
        m_broadcaster.AddOrUpdateSink(sink, wants);
        {
            if (m_videoConsumer)
            {
                m_videoConsumer->setWebrtcBroadcaster(&m_broadcaster);
                m_videowebRTCSender->appendWebrtcBroacaster(m_peerid, &m_broadcaster);
                m_source->m_targetWidth = m_source->m_sourceWidth;
                m_source->m_targetHeight = m_source->m_sourceHeight;
            }
        }
        OnSinkWantsChanged(m_broadcaster.wants());
    }

    void RemoveSink(rtc::VideoSinkInterface<webrtc::VideoFrame> *sink) override
    {
        LOG(info) << __METHOD_NAME__ << endl;
        {
            m_source->stopPipeline();
            OnSinkWantsChanged(m_broadcaster.wants());
            m_broadcaster.RemoveSink(sink);
        }
    }

    void OnSinkWantsChanged(const rtc::VideoSinkWants& wants)
    {
        LOG(info) << __METHOD_NAME__ << endl;
        {
            unsigned int targetPixelCount = wants.target_pixel_count.value_or(wants.max_pixel_count);
            LOG (info) << "WebRTC asked targetPixel = " << targetPixelCount << " maxPixel = " << wants.max_pixel_count
                    << " maxFps = " << wants.max_framerate_fps << " resAlignment = " << wants.resolution_alignment << endl;

        }
    }


private:
    shared_ptr<VideoWebRTCSender>                  m_videowebRTCSender;
    shared_ptr<NvEncoderVideoConsumer>             m_videoConsumer;
    rtc::VideoBroadcaster                          m_broadcaster;
    std::string                                    m_uri;
    bool                                           m_recordedPlayback;
    bool                                           m_passThrough;
    bool                                           m_livePlayback;
    bool                                           m_hlsPlayback = false;
    std::string                                    m_peerid;
    std::string                                    m_peerIdStreamId {""};
    std::string                                    m_frameRate;
    shared_ptr<DataSource>                         m_source;
    std::thread*                                   m_task;
    SourceState                                    m_state;
};
