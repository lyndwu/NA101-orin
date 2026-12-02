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

#include <iostream>
#include <memory>
#include <string.h>
#include <vector>
#include <mutex>
#include <queue>
#include <atomic>
#include <condition_variable>
#include "media/base/video_broadcaster.h"

#include "media_consumer.h"
#include "logger.h"
#include "fps_display.h"

#include "common_video/include/video_frame_buffer.h"
#include "api/video/video_frame_buffer.h"

using namespace std;

struct VideoSink
{
    VideoSink(): m_broadcaster(nullptr)  {}
    rtc::VideoBroadcaster* m_broadcaster = nullptr;
    string m_state = "NOT_PLAYING";
};

class VideoWebRTCSender : public IMediaDataConsumer
{
public:
    VideoWebRTCSender (const std::string& uri);
    VideoWebRTCSender (double frame_rate);
    VideoWebRTCSender ();
    ~VideoWebRTCSender ()
    {
        {
            std::lock_guard<std::mutex> lock(m_videoSinkLock);
            m_videoSinkList.clear();
        }
        m_earlyFrameCv.notify_all();
        LOG(info) << "VideoWebRTCSender instance is deleted " << endl;
    }

    void unRefDataStructure(void *ptr);
    void getwebRTCFeedback(int* qp, int* bitrate);
    int  createPassThroughMode();
    void appendWebrtcBroacaster(const std::string& peerid, rtc::VideoBroadcaster* broadcaster);
    void removeWebrtcBroacaster(const std::string& peerid);
    virtual void onFrame(FrameParams& params);
    void checkEarlyFramesAndSynchronize();
    string getPlaybackState(const std::string& peerid);
    void setSenderFrameRate(double frame_rate);
#ifdef DUMP_BITSTREAM
    void dump_input_stream(const unsigned char *buffer, ssize_t size);
#endif

private:
    std::string             m_uri;
    std::mutex              m_videoSinkLock;
    std::mutex              m_encParamsLock;
    int                     m_qp = 0;
    int                     m_targetBps = 0;
    std::unique_ptr<FPSDisplay> m_fpsDisplay = nullptr;

    std::map<std::string, std::shared_ptr<VideoSink>> m_videoSinkList;
    double                          m_frameRate = 30.0;
    int64_t                         m_idealFrameSendInterval = 0;
    int64_t                         m_prevFrameTimestamp = 0;
    std::mutex                      m_earlyFrameMutex;
    std::condition_variable         m_earlyFrameCv;
#ifdef DUMP_BITSTREAM
    int                     m_frameCount = 0;
    ofstream                m_dumpFile;
#endif
};
