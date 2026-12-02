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
#include <vector>

using namespace std;

typedef enum
{
    InvalidMedia = -1,
    MediaTypeVideo
} eMediaType;

inline const char* mediaTypeAsString(eMediaType media_type)
{
    switch (media_type)
    {
        case MediaTypeVideo: return "Video";
        default: return "InvalidMedia";
    }
}

typedef struct _FrameParams
{
    string          m_media;
    string          m_codec;
    unsigned char*  m_buffer;
    ssize_t         m_size;
    bool            m_needParsing;
    uint32_t        m_width;
    uint32_t        m_height;
    struct timeval  m_presentationTime;
    int64_t         m_serverPts;
    int64_t         m_serverFrameId;
    void*           m_extdata;

    _FrameParams()
        : m_media("")
        , m_codec ("")
        , m_buffer (nullptr)
        , m_size (0)
        , m_needParsing (true)
        , m_width (1920)
        , m_height (1080)
        , m_presentationTime ({})
        , m_serverPts (0)
        , m_serverFrameId (-1)
        , m_extdata(nullptr)
        {
        }
}FrameParams;

class IMediaDataConsumer : public std::enable_shared_from_this<IMediaDataConsumer>
{
public:
    shared_ptr<IMediaDataConsumer> getself()
    {
        try
        {
           return shared_from_this();
        }
        catch (const bad_weak_ptr& e)
        {
        }
        return shared_ptr<IMediaDataConsumer>(nullptr);
    }
    virtual void onFrame(FrameParams& frame_params)
    {
    }
    virtual eMediaType getConsumerMediaType() { return m_mediaType; }
    virtual void setConsumerMediaType(eMediaType media_type) { m_mediaType = media_type; }

    bool m_startConsuming = false;
private:
    std::vector<uint8_t>    m_cfg;
    eMediaType m_mediaType {MediaTypeVideo};
};
