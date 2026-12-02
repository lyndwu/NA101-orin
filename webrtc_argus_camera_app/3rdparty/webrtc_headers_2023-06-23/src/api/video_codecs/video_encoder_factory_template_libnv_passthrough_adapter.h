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

#ifndef API_VIDEO_CODECS_VIDEO_ENCODER_FACTORY_TEMPLATE_LIBNV_PASSTHROUGH_ADAPTER_H_
#define API_VIDEO_CODECS_VIDEO_ENCODER_FACTORY_TEMPLATE_LIBNV_PASSTHROUGH_ADAPTER_H_

#include <memory>
#include <vector>

#include "absl/container/inlined_vector.h"
#include "api/video_codecs/sdp_video_format.h"
#include "modules/video_coding/codecs/nvidia/libnv_passthrough_encoder.h"

namespace webrtc {
struct LibNvPassthroughVideoEncoderTemplateAdapter {
  static bool IsFormatSupported(const std::vector<SdpVideoFormat>& supportedFormats,
                       const SdpVideoFormat& format) {
    for (const SdpVideoFormat& supported_format : supportedFormats) {
      if (format.IsSameCodec(supported_format)) {
        return true;
      }
    }
    return false;
  }

  static std::vector<SdpVideoFormat> SupportedFormats() {
    std::vector<SdpVideoFormat> supported_codecs;
    for (const SdpVideoFormat& format : SupportedH264Codecs())
    {
        supported_codecs.push_back(format);
    }
    return supported_codecs;
  }

  static std::unique_ptr<VideoEncoder> CreateEncoder(
      const SdpVideoFormat& format) {
    std::unique_ptr<VideoEncoder> nvEncoder = nullptr;
    if (IsFormatSupported (SupportedFormats(), format))
    {
        nvEncoder = NvPassthroughEncoder::Create(format.name);
    }
    return nvEncoder;
  }

  static bool IsScalabilityModeSupported(ScalabilityMode scalability_mode) {
    return false;
  }
};
}  // namespace webrtc

#endif  // API_VIDEO_CODECS_VIDEO_ENCODER_FACTORY_TEMPLATE_LIBNV_PASSTHROUGH_ADAPTER_H_
