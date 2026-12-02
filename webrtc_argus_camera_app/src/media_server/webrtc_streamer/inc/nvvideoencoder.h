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
#include <list>
#include "libnv_encoder.h"
#include "videowebRTCsender.h"
#include "nvbufwrapper.h"
#include <gst/gstsample.h>

typedef enum
{
    EncoderMsgTypeBuffer = 0,
    EncoderMsgTypeExit = 1,
    EncoderMsgTypeReset = 2,
    EncoderMsgTypeLastFrame = 3,
    EncoderMsgTypeInvalid = 0xFFF
} EncoderMsgType;

struct _EncoderFrameData
{
    int         m_fd = -1;
    int         m_index = -1;
    bool        m_isTransformed = false;
    GstSample*  m_sample = nullptr;
    int         m_sourceWidth = 0;
    int         m_sourceHeight = 0;
    int         m_targetWidth = 0;
    int         m_targetHeight = 0;
    EncoderMsgType m_encoderMsgType = EncoderMsgTypeBuffer;
} typedef EncoderFrameData;

typedef std::map  <int, int> FD_Index_Map;
typedef std::map  <int, std::pair <int, EncoderFrameData>> FD_Index_Sample_Map;

class EncoderQueue;
class NvSurfacePool;
class NvEncoderVideoConsumer
{
public:
    NvEncoderVideoConsumer ();
    NvEncoderVideoConsumer (double frame_rate, std::string peerId_streamId);
    ~NvEncoderVideoConsumer ();
    void sendFrameToEncoder(EncoderFrameData frame_data);
    void sendLastFrameToEncoder();
    void resetEncoder();
    void setWebrtcBroadcaster(void*);
    void setSenderFrameRate(double frame_rate);

private:
    FD_Index_Pair resetEncIfRequiredAndGetFreeBuffer(int width, int height, bool do_reset = false);
    void destroyBuffers ();
    int createEncoder(uint32_t width, uint32_t height, string codecString);
    void setRates (unsigned int bitrate);
    void deInitEncoder(bool fast_reset = false);
    void destroyEncoderAndBuffers (bool fast_reset = false);
    void encoderProcessThread();
    bool isEncoderResolutionChanged (int new_width, int new_height);
    void setEncoderResolution (int new_width, int new_height);
    FD_Index_Pair getFreeFd(bool is_drc, int targetWidth, int targetHeight);
    void waitForEncoderReleaseInternal ();
    void resetEncoderInternal();

    std::atomic<bool>                    m_encoderInitDone {false};
    uint32_t                             m_width {0};
    uint32_t                             m_height {0};
    std::map<int, std::pair<int, EncoderFrameData>> m_fdGstSampleMap; // <fd, <index, sample>>
    std::mutex                           m_fdGstSampleMapLock;
    shared_ptr<EncoderQueue>             m_queue;
    shared_ptr<NvSurfacePool>            m_surfacePool;

private:
    std::mutex                           m_videoSinkLock;
    shared_ptr<NvVideoEncoder>           m_nvEncoder;
    shared_ptr<VideoWebRTCSender>        m_videowebRTCSender;
    std::thread                          m_encoderProcessThread;
    std::atomic<bool>                    m_terminatePullLoop{false};
    uint64_t                             m_sentFramesCount = 0;
    double                               m_frameRate = 30;
    std::mutex                           m_lastBufferMonitorMutex;
    std::condition_variable              m_lastBufferMonitorCv;
    std::mutex                           m_encoderReleaseMutex;
    std::condition_variable              m_encoderReleaseCv;
    std::atomic<bool>                    m_encoderReleaseNotified{false};
    std::atomic<bool>                    m_encoderTransformed{false};
    std::string                          m_peerIdStreamId{""};
    int                                  m_prevBitRate {0};
};

class EncoderQueue
{
public:
    EncoderQueue(NvEncoderVideoConsumer* consumer);
    ~EncoderQueue();

    void push(EncoderFrameData frame_data);
    EncoderFrameData pull();
    void clear();
    bool empty();
    void cleanupQueue();
    int size() { return m_queue.size(); };

private:
    NvEncoderVideoConsumer*         m_encoder;
    std::queue<EncoderFrameData>    m_queue;
    std::mutex                      m_queueLock;
    std::condition_variable         m_condVar;
    std::mutex                      m_emptyQLock;
    std::condition_variable         m_emptyQCondVar;
    atomic<bool>                    m_flowData {false};
    atomic<bool>                    m_isEmptyQ = {false};
};

struct _FdIndexInfo
{
    FD_Index_Pair m_fdIndexPair;
    bool        m_isTransformed = false;
} typedef FdIndexInfo;

class NvSurfacePool
{
public:
    NvSurfacePool() {};
    ~NvSurfacePool() {};

    bool allocateSurfaces    (int num_surfaces, int target_width, int target_height, bool need_allocations);
    bool freeSurfacesAndDataStructure        ();

    FD_Index_Pair getFreeSurfaceFromQ ();
    void addFreeSurfaceToQ   (FdIndexInfo);

    bool m_surfacesAllocated = false;

private:
    std::queue<FdIndexInfo> m_fdSurfaceQ;
    std::mutex               m_fdSurfaceQLock;
    int                      m_numSurfaces = 10;
};
