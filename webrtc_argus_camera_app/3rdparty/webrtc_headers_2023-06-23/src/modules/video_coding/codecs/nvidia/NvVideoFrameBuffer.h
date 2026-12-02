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

#include <api/video/video_frame_buffer.h>
#include <functional>

#pragma once

struct encoder_params
{
    int m_qp;
    unsigned int m_targetBps;
    double       m_frameRate;
};

class NvVideoFrameBuffer : public webrtc::VideoFrameBuffer
{
public:
    NvVideoFrameBuffer(int width, int height);
    ~NvVideoFrameBuffer();

    rtc::scoped_refptr<webrtc::I420BufferInterface> ToI420() override;
    webrtc::VideoFrameBuffer::Type type() const override;

    void AddRef() const override;
    rtc::RefCountReleaseStatus Release() const override;

    int width () const override;
    int height () const override;

    void setPassThrough(bool mode);
    bool getPassThrough();

    std::function<void(void*)> m_callBackFunction;
    void registerCB (std::function <void (void* )> callBackFunction);

    void*    m_clientBuffer;
    int      m_width = 1920;
    int      m_height = 1080;
    uint8_t* m_encodedData;
    size_t   m_encodedSize;

    encoder_params* params;
private:
    bool m_passThroughMode;
};
