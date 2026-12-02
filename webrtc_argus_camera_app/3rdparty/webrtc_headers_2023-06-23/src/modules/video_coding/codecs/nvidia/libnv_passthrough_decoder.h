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

// Adapted from WebRTC sources in fake_decoder.cc

#pragma once

#include <stdint.h>

#include <api/task_queue/task_queue_factory.h>
#include <api/video/encoded_image.h>
#include <api/video_codecs/video_codec.h>
#include <api/video_codecs/video_decoder.h>
#include <modules/video_coding/include/video_codec_interface.h>
#include <rtc_base/task_queue.h>

class NvPassthroughVideoDecoder : public webrtc::VideoDecoder
{
 public:
  NvPassthroughVideoDecoder();
  explicit NvPassthroughVideoDecoder(webrtc::TaskQueueFactory* taskQueueFactory);
  virtual ~NvPassthroughVideoDecoder() {}

  int32_t InitDecode(const webrtc::VideoCodec* config,
                     int32_t numberOfCores);// override;

  int32_t Decode(const webrtc::EncodedImage& input,
                 bool missingFrames,
                 int64_t renderTimeMs);// override;

  int32_t RegisterDecodeCompleteCallback(
      webrtc::DecodedImageCallback* callback);// override;

  int32_t Release();// override;

  const char* ImplementationName() const;// override;

  static const char* kImplementationName;

  void SetDelayedDecoding(int decodeDelayMs);

  virtual bool Configure(const Settings& settings) { return true; }

 private:
  webrtc::DecodedImageCallback* m_callback;
  int m_width;
  int m_height;
  std::unique_ptr<rtc::TaskQueue> m_taskQueue;
  webrtc::TaskQueueFactory* m_taskQueueFactory;
  webrtc::TimeDelta m_decodeDelayMs;
};
