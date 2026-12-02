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

#include "nvvideoencoder.h"
#include <chrono>

#define OUTPUT_PLANE_NUM_BUFFERS 19
#define MAX_Q_WAIT_SEC 2

NvEncoderVideoConsumer::NvEncoderVideoConsumer()
{
    m_nvEncoder.reset        (new NvVideoEncoder());
    m_videowebRTCSender.reset(new VideoWebRTCSender());
    m_surfacePool.reset(new NvSurfacePool());
    m_queue = make_shared<EncoderQueue>(this);
    // Start Queue pull thread
    m_encoderProcessThread = std::thread(&NvEncoderVideoConsumer::encoderProcessThread, this);
}

NvEncoderVideoConsumer::NvEncoderVideoConsumer(double frame_rate, string peer_id) : m_frameRate (frame_rate), m_peerIdStreamId (peer_id)
{
    m_nvEncoder.reset        (new NvVideoEncoder());
    m_videowebRTCSender.reset(new VideoWebRTCSender(frame_rate));
    m_surfacePool.reset(new NvSurfacePool());
    m_queue = make_shared<EncoderQueue>(this);
    // Start Queue pull thread
    m_encoderProcessThread = std::thread(&NvEncoderVideoConsumer::encoderProcessThread, this);
}

NvEncoderVideoConsumer::~NvEncoderVideoConsumer ()
{
    LOG(info) << "Enter ~NvEncoderVideoConsumer" << endl;
    m_terminatePullLoop = true;
    EncoderFrameData empty_frame_data;
    empty_frame_data.m_encoderMsgType = EncoderMsgTypeExit;
    m_queue->push(empty_frame_data);
    if (m_encoderProcessThread.joinable())
    {
        LOG(info) << "Waiting for m_encoderProcessThread thread join" << endl;
        m_encoderProcessThread.join();
    }
    LOG(info) << "Exit ~NvEncoderVideoConsumer" << endl;
}

FD_Index_Pair NvEncoderVideoConsumer::resetEncIfRequiredAndGetFreeBuffer(int width, int height, bool do_reset)
{
    FD_Index_Pair fd_index_pair;
    bool fast_reset = false;
    bool change_resolution = isEncoderResolutionChanged (width, height);
    bool reset_encoder = change_resolution || do_reset;
    if (reset_encoder)
    {
        LOG(info) << "=== START ENC RESET ===" << endl;
        destroyEncoderAndBuffers(fast_reset);
        if (createEncoder(width, height, "h264") == -1)
        {
            LOG(error) << "Encoder creation failed" << endl;
            return fd_index_pair;
        }
        setEncoderResolution (width, height);
        LOG(info) << "=== END ENC RESET ===" << endl;
    }
    fd_index_pair = getFreeFd (reset_encoder, width, height);

    return fd_index_pair;
}

void NvEncoderVideoConsumer::resetEncoderInternal()
{
    bool fast_reset = false;
    LOG(info) << "=== START ENC RESET ===" << endl;
    destroyEncoderAndBuffers(fast_reset);
    setEncoderResolution (0, 0);
    LOG(info) << "=== END ENC RESET ===" << endl;

    std::unique_lock<std::mutex> lk(m_encoderReleaseMutex);
    m_encoderReleaseNotified = true;
    m_encoderReleaseCv.notify_all();

    return;
}
void NvEncoderVideoConsumer::setSenderFrameRate(double frame_rate)
{
    LOG(warning) << "Setting sender frame rate = " << frame_rate << endl;
    m_videowebRTCSender->setSenderFrameRate (frame_rate);
}

void NvEncoderVideoConsumer::resetEncoder()
{
    /* To handle closure of encoder in encoderProcessThread */
    EncoderFrameData frame_data;
    frame_data.m_encoderMsgType = EncoderMsgTypeReset;

    sendFrameToEncoder(frame_data);
    waitForEncoderReleaseInternal ();
}

void NvEncoderVideoConsumer::destroyBuffers ()
{
    LOG(info) << "Destroying FDs with the encoder" << endl;
    /* As we are removing consumer, need to destroy fds
    ** corresponding to the consumer
    */
    std::lock_guard<std::mutex> queueLock(m_fdGstSampleMapLock);
    FD_Index_Sample_Map::iterator sample_it;
    for (sample_it = m_fdGstSampleMap.begin(); sample_it != m_fdGstSampleMap.end(); ++sample_it)
    {
        auto frame_data = sample_it->second.second;
        if (frame_data.m_sample)
        {
            LOG(info) << "gst_sample_unref : " << sample_it->first << endl;
            gst_sample_unref ((GstSample *)frame_data.m_sample);
        }
    }
    m_fdGstSampleMap.clear();
    if (m_surfacePool)
    {
        m_surfacePool->freeSurfacesAndDataStructure ();
    }
}

FD_Index_Pair NvEncoderVideoConsumer::getFreeFd(bool is_drc, int target_width, int target_height)
{
    FD_Index_Pair fd_index_pair = make_pair(-3, -3);
    if (m_surfacePool)
    {
        bool reallocate_buffers = false;
        /* Check if surfaces are allocated */
        if (m_surfacePool->m_surfacesAllocated)
        {
            /* Check if DRC occured, we need to reallocate buffers*/
            if (is_drc)
            {
                reallocate_buffers = true;
            }
            /* Get free surface fd */
            fd_index_pair = m_surfacePool->getFreeSurfaceFromQ ();
        }
        if (reallocate_buffers || !m_surfacePool->m_surfacesAllocated)
        {
            /* In case of DRC, we need to free the surfaces */
            if (m_surfacePool->m_surfacesAllocated)
            {
                m_surfacePool->freeSurfacesAndDataStructure();
                m_surfacePool->m_surfacesAllocated = false;
            }
            /* Allocate new surfaces in case of DRC or new instance run */
            LOG(info) << "Allocating Surfaces of resolution = " << target_width << " x " << target_height << endl;
            if (m_surfacePool->allocateSurfaces (OUTPUT_PLANE_NUM_BUFFERS, target_width, target_height, m_encoderTransformed))
            {
                fd_index_pair = m_surfacePool->getFreeSurfaceFromQ ();
            }
            else
            {
                LOG(error) << "Failed to allocate surfaces" << endl;
            }
        }
    }
    return fd_index_pair;
}

void NvEncoderVideoConsumer::sendFrameToEncoder(EncoderFrameData frame_data)
{
    if (frame_data.m_sample)
    {
        gst_sample_ref ((GstSample *)frame_data.m_sample);
    }
    m_queue->push(frame_data);
}

void NvEncoderVideoConsumer::waitForEncoderReleaseInternal()
{
    std::unique_lock<std::mutex> lk(m_encoderReleaseMutex);
    if (m_encoderReleaseNotified == false)
    {
        auto until = std::chrono::system_clock::now() + 5s;
        m_encoderReleaseCv.wait_until(lk, until, [this]{ return m_encoderReleaseNotified.load(); });
    }
    m_encoderReleaseNotified = false;
}

void NvEncoderVideoConsumer::sendLastFrameToEncoder()
{
    LOG(info) << "Sending last buffer to encoder" << endl;
    EncoderFrameData empty_frame_data;
    empty_frame_data.m_encoderMsgType = EncoderMsgTypeLastFrame;
    m_queue->push(empty_frame_data);
}

int NvEncoderVideoConsumer::createEncoder(uint32_t width, uint32_t height, string codecString)
{
    int ret = -1;
    if (m_nvEncoder)
    {
        m_sentFramesCount = 0;
        ret = m_nvEncoder->InitEncode(width, height, codecString);
        if (ret == -1)
        {
            LOG(error) << "Failed to Initialize Encoder" << endl;
        }
        else
        {
            m_encoderInitDone = true;
            /* These are used to check with what resolution
            ** encoder has been initialised
            */
            m_width  = width;
            m_height = height;
        }
    }
    return ret;
}

bool NvEncoderVideoConsumer::isEncoderResolutionChanged (int new_width, int new_height)
{
    if ((uint32_t)new_width != m_width || (uint32_t)new_height != m_height)
    {
        LOG(warning) << "+++++++ Need to execute DRC ++++++++" << endl;
        return true;
    }
    return false;
}

void NvEncoderVideoConsumer::setEncoderResolution (int width, int height)
{
    m_width  = width;
    m_height = height;
}

void NvEncoderVideoConsumer::setRates (unsigned int bitrate)
{
    if (m_nvEncoder)
    {
        m_nvEncoder->SetRates(bitrate);
    }
}

void NvEncoderVideoConsumer::deInitEncoder(bool fast_reset)
{
    if (m_nvEncoder)
    {
        m_nvEncoder->Release(fast_reset);
    }
}

void NvEncoderVideoConsumer::setWebrtcBroadcaster(void* broadcaster)
{
    m_videowebRTCSender->appendWebrtcBroacaster(m_peerIdStreamId, (rtc::VideoBroadcaster*)broadcaster);
}

void NvEncoderVideoConsumer::destroyEncoderAndBuffers (bool fast_reset)
{
    if (m_queue->empty() == false) // Wait for queue to become empty and all queued buffer should be proceesed.
    {
        LOG(warning) << "Buffer queue still has some buffer ..." << endl;
    }
    LOG(info) << "Do fast reset of encoder and free all buffers" << endl;
    m_lastBufferMonitorCv.notify_all();
    deInitEncoder (fast_reset);
    destroyBuffers();
    m_encoderInitDone = false;
}

void NvEncoderVideoConsumer::encoderProcessThread()
{
    /* To stop this thread:
     * 1) Set m_terminatePullLoop = true
     * 2) Push frame_data with fd = -1 in queue
     * Note: Both of these conditions are required to cover all corner cases
     */
    while (!m_terminatePullLoop)
    {
        GstMapInfo map;
        GstBuffer *gstBuffer = nullptr;
        bool software_mode = false;

        unsigned char *output_buffer = nullptr;
        ssize_t output_size = 0;
        EncoderFrameData frame_data;
        FD_Index_Pair fd_index_pair (-1, -1);
        frame_data = m_queue->pull();
        int fd = 0;
        int index = 0;
        if (frame_data.m_encoderMsgType == EncoderMsgTypeExit && m_terminatePullLoop)
        {
            LOG(info) << "Exiting Pull loop" << endl;
            break;
        }
        if (frame_data.m_encoderMsgType == EncoderMsgTypeReset)
        {
            LOG(info) << "Decoder is resetting, need to return buffers" << endl;
            resetEncoderInternal ();
            continue;
        }
        if (frame_data.m_encoderMsgType == EncoderMsgTypeLastFrame) // last buffer handling
        {
            LOG(info) << "Processing last buffer" << endl;
            if (m_nvEncoder->isReleased())
            {
                LOG(warning) << "Encoder is released, not processing last buffer" << endl;
                continue;
            }
            m_nvEncoder->sendLastBuffer();
            bool last_buffer_dq_loop = true;
            while(last_buffer_dq_loop)
            {
                int ret = m_nvEncoder->dqueueLastBuffers(&output_buffer, &output_size);
                if (ret < 0)
                {
                    last_buffer_dq_loop = false;
                    LOG(error) << "Breaking last buffer loop on Error condition" << endl;
                    continue;
                }
                else if (ret == 1)  // LAST BUFFER
                {
                    last_buffer_dq_loop = false;
                    LOG(error) << "Received last buffer from encoder" << endl;
                }
                if (output_size)
                {
                    ++m_sentFramesCount;
                    int width = frame_data.m_targetWidth;
                    int height = frame_data.m_targetHeight;
                    if (width == 0 || height == 0)
                    {
                        width  = m_width;
                        height = m_height;
                    }
                    LOG(info) << "Last buffer : " << output_buffer << " size: " << output_size << endl;

                    /* Broadcast frames as per framerate, otherwise it might corrupt/lost */
                    {
                        std::unique_lock<std::mutex> lastbuffer_lock(m_lastBufferMonitorMutex);
                        auto until = std::chrono::system_clock::now() + std::chrono::milliseconds(1000/(int)m_frameRate);
                        m_lastBufferMonitorCv.wait_until(lastbuffer_lock, until);
                    }
                    /* Send the output_buffer and output_size to webRTC Sender class */
                    FrameParams params;
                    params.m_media          = "video";
                    params.m_codec          = "H264";
                    params.m_buffer         = output_buffer;
                    params.m_size           = output_size;
                    params.m_width          = width;
                    params.m_height         = height;
                    params.m_needParsing    = false;
                    m_videowebRTCSender->onFrame(params);
                    output_size = 0;
                }
                if (output_buffer)
                {
                    free (output_buffer);
                    output_buffer = nullptr;
                }
            }
            LOG(info) << "+++++++++++++ Total frame Sent: " << m_sentFramesCount
                      << " +++++++++++++" << endl;
            m_sentFramesCount = 0;
            continue;
        }

        frame_data.m_isTransformed = (frame_data.m_targetWidth * frame_data.m_targetHeight)
                                     < (frame_data.m_sourceWidth * frame_data.m_sourceHeight);
        int encoder_width = frame_data.m_isTransformed ?
                            frame_data.m_targetWidth : frame_data.m_sourceWidth;
        int encoder_height = frame_data.m_isTransformed ?
                             frame_data.m_targetHeight : frame_data.m_sourceHeight;

        /* Get the buffer from sample */
        gstBuffer = gst_sample_get_buffer (frame_data.m_sample);
        if (gstBuffer == NULL)
        {
            LOG (warning) << "No more buffers available from app sink element" << endl;
            gst_sample_unref (frame_data.m_sample);
            continue;
        }

        /* Map the gst buffer */
        if (gst_buffer_map (gstBuffer, &map, GST_MAP_READ) == false)
        {
            LOG (warning) << "Map the gst buffer Failed" << endl;
            gst_sample_unref (frame_data.m_sample);
            continue;
        }
        if (map.size != 64)
        {
            software_mode = true;
        }
        m_encoderTransformed = frame_data.m_isTransformed;
        fd_index_pair = resetEncIfRequiredAndGetFreeBuffer (encoder_width, encoder_height, false);
        fd  = fd_index_pair.first;
        index  = fd_index_pair.second;
        if (NvBufWrapper::getInstance()->createWebrtcBuffer(map.data, frame_data.m_sourceWidth,
                                                        frame_data.m_sourceHeight,
                                                        frame_data.m_targetWidth,
                                                        frame_data.m_targetHeight,
                                                        software_mode, &fd,
                                                        &frame_data.m_isTransformed) != 0)
        {
            LOG(error) << "createWebrtcBuffer failed" << endl;
            gst_buffer_unmap (gstBuffer, &map);
            gst_sample_unref (frame_data.m_sample);
            continue;
        }
        gst_buffer_unmap (gstBuffer, &map);
        fd_index_pair = make_pair(fd, index);

        if (frame_data.m_isTransformed)
        {
            gst_sample_unref ((GstSample *)frame_data.m_sample);
        }
        else
        {
            std::lock_guard<std::mutex> queueLock(m_fdGstSampleMapLock);
            /* Keep samples in map as we need to return it to decoder by decreasing
             * ref count once they are DQed from Encoder.
             */
            FD_Index_Sample_Map::iterator it = m_fdGstSampleMap.find(fd);
            if(it == m_fdGstSampleMap.end())
            {
                m_fdGstSampleMap[fd] = std::make_pair(index, frame_data);
                fd_index_pair        = std::make_pair(fd, index);
            }
            else
            {
                auto l_frame_data = it->second.second;
                if (l_frame_data.m_sample != nullptr)
                {
                    LOG(warning) << "unreffing stale gst sample for fd = " << fd << " index = " << index << endl;
                    gst_sample_unref ((GstSample *)l_frame_data.m_sample);
                    it->second.second.m_sample = nullptr;
                }
                m_fdGstSampleMap[fd] = std::make_pair(it->second.first, frame_data);
                fd_index_pair        = std::make_pair(fd, it->second.first);
            }
        }
        if (m_surfacePool)
        {
            FdIndexInfo fd_index_info;
            fd_index_info.m_fdIndexPair = fd_index_pair;
            fd_index_info.m_isTransformed = frame_data.m_isTransformed;
            m_surfacePool->addFreeSurfaceToQ (fd_index_info);
        }
        /* Get QP and Bitrate values feedback from webRTCSender Class */
        int qp = 0, bitrate = 0;
        m_videowebRTCSender->getwebRTCFeedback (&qp, &bitrate);
        if (bitrate != 0 && m_prevBitRate != bitrate)
        {
            setRates ((unsigned int)bitrate);
            m_prevBitRate = bitrate;
        }

        FD_Index_Pair free_pair(-1, -1);
        /* 1) IN: Pass the fd and index pair to Encoder class for encoding
        ** 2) IN: Get the output_buffer with encoded data filled in
        ** 3) IN: Get the output_size with encoded data size
        ** 4) Return: Get free buffer processed FD from Encoder class to destroy (if required)
        */
        free_pair = m_nvEncoder->Encode (fd_index_pair, &output_buffer,
                                                &output_size);
        if (output_size)
        {
            ++m_sentFramesCount;
        }

        if (output_size)
        {
            // TODO: Change m_videowebRTCSender onFrame fn to not require ptr parameter
            int width = frame_data.m_targetWidth;
            int height = frame_data.m_targetHeight;
            if (width == 0 || height == 0)
            {
                width  = m_width;
                height = m_height;
            }
            /* Send the output_buffer and output_size to webRTC Sender class */
            FrameParams params;
            params.m_media          = "video";
            params.m_codec          = "H264";
            params.m_buffer         = output_buffer;
            params.m_size           = output_size;
            params.m_width          = width;
            params.m_height         = height;
            params.m_needParsing    = false;
            m_videowebRTCSender->onFrame(params);
        }
        if (output_buffer)
        {
            free (output_buffer);
            output_buffer = nullptr;
        }
        {
            std::lock_guard<std::mutex> queueLock(m_fdGstSampleMapLock);
            FD_Index_Sample_Map::iterator it = m_fdGstSampleMap.find(free_pair.first);
            if(it != m_fdGstSampleMap.end())
            {
                /* Return gst sample */
                auto frame_data = it->second.second;
                if (frame_data.m_sample)
                {
                    gst_sample_unref ((GstSample *)frame_data.m_sample);
                    it->second.second.m_sample = nullptr;
                }
            }
        }
    }
    LOG(warning) << "Size of Q = " << m_queue->size () << endl;
    m_queue->cleanupQueue ();
    destroyEncoderAndBuffers();
    {
        std::unique_lock<std::mutex> lk(m_encoderReleaseMutex);
        m_encoderReleaseNotified = true;
        m_encoderReleaseCv.notify_all();
    }
    m_nvEncoder.reset();
    m_videowebRTCSender.reset();
    if (m_surfacePool)
    {
        m_surfacePool->freeSurfacesAndDataStructure();
        m_surfacePool.reset();
    }
    m_queue.reset();
    LOG(warning) << "Exiting Encoder Process Thread" << endl;
}

EncoderQueue::EncoderQueue(NvEncoderVideoConsumer* encoder) : m_encoder(encoder)
{}

EncoderQueue::~EncoderQueue()
{
    LOG(info) << "Cleaning encoder queue" << endl;
    clear();
}

void EncoderQueue::push(EncoderFrameData frame_data)
{
    std::lock_guard<std::mutex> queueLock(m_queueLock);
    m_queue.push(frame_data);
    m_flowData = true;
    m_condVar.notify_all();
}

EncoderFrameData EncoderQueue::pull()
{
    /* Funtion blocks until data is pushed in queue.
     * To unblock this fn:
     * 1) Push frame_data with fd = -1 in queue
     * 3) Set m_flowData = true and notify m_condVar
     */
    EncoderFrameData frame_data;
    {
        std::unique_lock<std::mutex> lk(m_queueLock);
        while (m_queue.empty())
        {
            m_flowData = false;
            auto until = std::chrono::system_clock::now() + chrono::milliseconds(10000);
            m_condVar.wait_until(lk, until, [this]{ return m_flowData.load(); });
        }
        frame_data = m_queue.front();
        m_queue.pop();
    }
    {
        std::lock_guard<std::mutex> queueLock(m_emptyQLock);
        m_isEmptyQ = true;
        m_emptyQCondVar.notify_all();
    }
    return frame_data;
}

bool EncoderQueue::empty()
{
    std::unique_lock<std::mutex> lk(m_emptyQLock);
    bool ret = true;
    while (m_queue.empty() == false)
    {
        LOG(info) << "In waiting for Queue to become empty : " << m_queue.size() <<endl;
        m_isEmptyQ = false;
        auto until = std::chrono::system_clock::now() + chrono::seconds(MAX_Q_WAIT_SEC);
        if (m_emptyQCondVar.wait_until(lk, until, [this]{ return m_isEmptyQ.load(); })  == false)
        {
            LOG(error) << "Timeout occured: while waiting for Q to be empty: " << endl;
            ret = false;
            break;
        }
        LOG(info) << "Waiting for Queue to become empty DONE : " << m_queue.size() <<endl;
    }
    return ret;
}

void EncoderQueue::clear()
{
    std::unique_lock<std::mutex> lk(m_queueLock);
    std::queue<EncoderFrameData> empty;
    std::swap( m_queue, empty );
}

void EncoderQueue::cleanupQueue()
{
    EncoderFrameData frame_data;
    std::unique_lock<std::mutex> lk(m_queueLock);
    while (m_queue.empty() == false)
    {
        frame_data = m_queue.front();
        if(frame_data.m_isTransformed)
        {
            if(frame_data.m_fd > 0)
            {
                LOG(warning) << "Destroying FD = " << frame_data.m_fd << endl;
                NvBufWrapper::getInstance()->destroyFd(frame_data.m_fd);
            }
        }
        else
        {
            /* Return gst sample */
            void *sample = frame_data.m_sample;
            if (sample)
            {
                LOG(warning) << "Unreffing Sample for FD = " << frame_data.m_fd << endl;
                gst_sample_unref ((GstSample *)sample);
                frame_data.m_sample = nullptr;
            }
        }
        m_queue.pop();
    }
}

bool NvSurfacePool::allocateSurfaces (int num_surfaces, int target_width, int target_height, bool need_allocations)
{
    std::lock_guard<std::mutex> queueLock(m_fdSurfaceQLock);
    NvBufSurfaceCreateParams buf_params       = {0};
    NvBufSurface *op_surf                     = NULL;
    if (need_allocations)
    {
        buf_params.width       = target_width;
        buf_params.height      = target_height;
        buf_params.memType     = NVBUF_MEM_DEFAULT;
        buf_params.colorFormat = NVBUF_COLOR_FORMAT_NV12;
    }
    for (int i = 0; i < num_surfaces; i++)
    {
        int fd = 0;
        if (need_allocations)
        {
            int status = NvBufWrapper::getInstance()->createSurface(&op_surf, 1, &buf_params);
            if (status < 0)
            {
                LOG(error) << "Failed to create surface" << endl;
                return false;
            }
            fd = op_surf->surfaceList->bufferDesc;
        }
        else
        {
            fd = i * -1;
        }
        LOG(info) << "Buffer Allocated, adding this surface to Q, fd = " << fd << " and index = " << i << endl;
        FdIndexInfo fd_index_info;
        FD_Index_Pair fd_index_pair = std::make_pair(fd, i);
        fd_index_info.m_fdIndexPair = fd_index_pair;
        fd_index_info.m_isTransformed = false;
        m_fdSurfaceQ.push(fd_index_info);
    }
    m_surfacesAllocated = true;
    m_numSurfaces       = num_surfaces;
    return true;
}

bool NvSurfacePool::freeSurfacesAndDataStructure ()
{
    std::lock_guard<std::mutex> queueLock(m_fdSurfaceQLock);
    while (!m_fdSurfaceQ.empty())
    {
        FD_Index_Pair fd_index_pair;
        FdIndexInfo fd_index_info = m_fdSurfaceQ.front();
        fd_index_pair = fd_index_info.m_fdIndexPair;

        if (fd_index_pair.first > 0 && fd_index_info.m_isTransformed)
        {
            LOG(info) << "Deleting Fd: " << fd_index_pair.first << " with index = " << fd_index_pair.second << endl;
            NvBufWrapper::getInstance()->destroyFd(fd_index_pair.first);
        }
        m_fdSurfaceQ.pop();
    }
    m_surfacesAllocated = false;
    return true;
}

FD_Index_Pair NvSurfacePool::getFreeSurfaceFromQ ()
{
    std::lock_guard<std::mutex> queueLock(m_fdSurfaceQLock);
    FD_Index_Pair fd_index_pair (-3, -3);

    size_t q_size = m_fdSurfaceQ.size();
    if (q_size)
    {
        FdIndexInfo fd_index_info = m_fdSurfaceQ.front();
        fd_index_pair = fd_index_info.m_fdIndexPair;
        m_fdSurfaceQ.pop();
    }
    return fd_index_pair;
}

void NvSurfacePool::addFreeSurfaceToQ (FdIndexInfo fd_index_info)
{
    std::lock_guard<std::mutex> queueLock(m_fdSurfaceQLock);
    FD_Index_Pair fd_index_pair = fd_index_info.m_fdIndexPair;
    if(fd_index_pair.first > 0)
    {
        m_fdSurfaceQ.push(fd_index_info);
    }
}
