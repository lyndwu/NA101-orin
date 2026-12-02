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

#include "videowebRTCsender.h"
#include "modules/video_coding/codecs/nvidia/NvVideoFrameBuffer.h"
#include "rtc_base/ref_counted_object.h"
using namespace std;

void VideoWebRTCSender::unRefDataStructure(void *ptr)
{
    if (ptr)
    {
        std::lock_guard<std::mutex> lock(m_encParamsLock);
        encoder_params* params = (encoder_params*) ptr;
        /* Copy encoder feedback params as member variables */
        m_qp        = params->m_qp;
        m_targetBps = params->m_targetBps;
        free (params);
    }
}

VideoWebRTCSender::VideoWebRTCSender (const std::string& uri) :
                    m_uri(uri)
{
    m_fpsDisplay.reset(new FPSDisplay());
    setConsumerMediaType(MediaTypeVideo);
}

VideoWebRTCSender::VideoWebRTCSender (double frame_rate)
    : m_frameRate (frame_rate)
{
    LOG(info) << "VideoWebRTCSender::VideoWebRTCSender m_frameRate:" << m_frameRate << endl;
    m_fpsDisplay.reset(new FPSDisplay());
    setConsumerMediaType(MediaTypeVideo);

    if (frame_rate != 0)
    {
        m_idealFrameSendInterval = (1000/m_frameRate);
    }
}

VideoWebRTCSender::VideoWebRTCSender ()
{
    m_fpsDisplay.reset(new FPSDisplay());
    setConsumerMediaType(MediaTypeVideo);
}

void VideoWebRTCSender::setSenderFrameRate(double frame_rate)
{
    m_frameRate = frame_rate;
    m_idealFrameSendInterval = (1000/m_frameRate);
}

void VideoWebRTCSender::appendWebrtcBroacaster(const std::string& peerid, rtc::VideoBroadcaster* broadcaster)
{
    std::lock_guard<std::mutex> lock(m_videoSinkLock);
    std::map<std::string, std::shared_ptr<VideoSink>>::iterator it = m_videoSinkList.find(peerid);
    if(it == m_videoSinkList.end())
    {
        shared_ptr<VideoSink> sink (new VideoSink);
        sink->m_broadcaster = broadcaster;
        sink->m_state = "PLAYING";
        m_videoSinkList[peerid] = sink;
    }
}

void VideoWebRTCSender::removeWebrtcBroacaster(const std::string& peerid)
{
    std::lock_guard<std::mutex> lock(m_videoSinkLock);
    std::map<std::string, std::shared_ptr<VideoSink>>::iterator it = m_videoSinkList.find(peerid);
    if(it != m_videoSinkList.end())
    {
        m_videoSinkList.erase(it);
    }
}

/* Send the feedback received to caller */
void VideoWebRTCSender::getwebRTCFeedback(int* qp, int* bitrate)
{
    std::lock_guard<std::mutex> lock(m_encParamsLock);
    *qp = m_qp;
    *bitrate = m_targetBps;
}

void VideoWebRTCSender::onFrame(FrameParams& params)
{
    std::vector<uint8_t> content;
    LOG(verbose2) << "onFrame media:"<< params.m_media << ", codec:" << params.m_codec
                  << ", size:" << params.m_size << endl;
    if (params.m_media == "audio")
    {
        return;
    }

    content.insert(content.end(), params.m_buffer, params.m_buffer + params.m_size);

    if (m_idealFrameSendInterval)
    {
        /* Check if Frames are received earlier than expected, synchronize in that case */
        checkEarlyFramesAndSynchronize();
    }

#ifdef DUMP_BITSTREAM
    dump_input_stream(params.m_buffer, params.m_size);
#endif

    std::lock_guard<std::mutex> lock(m_videoSinkLock);
    std::map<std::string, std::shared_ptr<VideoSink>>::iterator it;
    for( it = m_videoSinkList.begin(); it != m_videoSinkList.end(); it++)
    {
        shared_ptr<VideoSink> sink = it->second;
        if(sink->m_state != "PLAYING")
        {
            continue;
        }
        string unique_id = it->first + string("_out");
        m_fpsDisplay->displayFPS(getCurrentUnixTimestampInMs(), unique_id);
        rtc::scoped_refptr<NvVideoFrameBuffer> nv_video_frame_buffer(new rtc::RefCountedObject<NvVideoFrameBuffer>((int)params.m_width, (int)params.m_height));
        NvVideoFrameBuffer* nv_video_frame_buffer_ptr = nv_video_frame_buffer.get();

        /* This is being freed in webRTC stack */
        nv_video_frame_buffer_ptr->m_encodedData = (uint8_t* )malloc( content.size());
        nv_video_frame_buffer_ptr->m_encodedSize =  content.size();
        memcpy(nv_video_frame_buffer_ptr->m_encodedData,  content.data(),  content.size());

        encoder_params* params = (encoder_params*)malloc(sizeof(encoder_params));
        memset(params, 0, sizeof(encoder_params));
        nv_video_frame_buffer_ptr->m_clientBuffer = (void*)params;
        nv_video_frame_buffer_ptr->setPassThrough(true);
        nv_video_frame_buffer_ptr->registerCB([this](void* params) { unRefDataStructure(params); });

        webrtc::VideoFrame decodedImage  = webrtc::VideoFrame::Builder()
                                        .set_video_frame_buffer(nv_video_frame_buffer)
                                        .set_rotation(webrtc::kVideoRotation_0)
                                        .set_timestamp_rtp(0)
                                        .build();
        sink->m_broadcaster->OnFrame(decodedImage);
    }
}

void VideoWebRTCSender::checkEarlyFramesAndSynchronize()
{
    int64_t currentFrameTs = getCurrentUnixTimestampInMs();
    if (m_prevFrameTimestamp != 0)
    {
        int64_t frameDiff = currentFrameTs - m_prevFrameTimestamp;
        m_prevFrameTimestamp = currentFrameTs;
        if (frameDiff < m_idealFrameSendInterval)
        {
            std::unique_lock<std::mutex> earlyFrame_lock(m_earlyFrameMutex);
            int64_t early_time_ms = m_idealFrameSendInterval - frameDiff;
            auto wait_time = std::chrono::system_clock::now() + chrono::milliseconds(early_time_ms);
            m_earlyFrameCv.wait_until(earlyFrame_lock, wait_time);
            m_prevFrameTimestamp = getCurrentUnixTimestampInMs();
        }
    }
    else
    {
        m_prevFrameTimestamp = currentFrameTs;
    }
}

#ifdef DUMP_BITSTREAM
void VideoWebRTCSender::dump_input_stream(const unsigned char *buffer, ssize_t size)
{

    if (m_frameCount > 100)
    {
        return;
    }
    if (m_frameCount == 0)
    {
        auto myid = this_thread::get_id();
        stringstream ss;
        ss << myid;
        string myThread = ss.str();
        string filename = string("encoder_out") + myThread + string(".h264");
        LOG(info) << "Opening out.h264" << endl;

        m_dumpFile.open (filename, ios::out | ios::binary);
        if(!m_dumpFile.is_open())
        {
            m_frameCount = 101;
        }
    }
    if (m_dumpFile.is_open() && (m_frameCount == 100))
    {
        LOG(info) << "Closing out.h264" << endl;
        m_dumpFile.close();
        m_frameCount ++;
    }
    else if (m_dumpFile.is_open())
    {
        m_dumpFile.write((char*)buffer, size);
        LOG(info) << "contant data: " << size << "frame count : " << m_frameCount << endl;
        m_frameCount ++;
    }
}
#endif

string VideoWebRTCSender::getPlaybackState(const std::string& peerid)
{
    std::lock_guard<std::mutex> lock(m_videoSinkLock);
    string state =  "NOT_PLAYING";
    std::map<std::string, std::shared_ptr<VideoSink>>::iterator it = m_videoSinkList.find(peerid);
    if(it != m_videoSinkList.end())
    {
        std::shared_ptr<VideoSink> sink = it->second;
        state = sink->m_state;
    }
    return state;
}
