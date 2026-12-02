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

#ifndef API_VIDEO_CODECS_VIDEO_DECODER_FACTORY_TEMPLATE_LIBNV_PASSTHROUGH_ADAPTER_H_
#define API_VIDEO_CODECS_VIDEO_DECODER_FACTORY_TEMPLATE_LIBNV_PASSTHROUGH_ADAPTER_H_

#pragma once

#include <memory>
#include <vector>

#include "modules/video_coding/codecs/nvidia/libnv_passthrough_decoder.h"
#include "absl/strings/match.h"
#include "media/base/codec.h"
#include "api/video_codecs/h264_profile_level_id.h"
#include "media/base/media_constants.h"
#include "rtc_base/checks.h"
#include "rtc_base/logging.h"

namespace webrtc {
struct LibNvPassthroughVideoDecoderTemplateAdapter {

  static webrtc::SdpVideoFormat CreateH264Format(
    webrtc::H264Profile profile,
    webrtc::H264Level level,
    const std::string& packetization_mode) {

      const absl::optional<std::string> profile_string =
        webrtc::H264ProfileLevelIdToString(webrtc::H264ProfileLevelId(profile, level));

      RTC_CHECK(profile_string);

      return webrtc::SdpVideoFormat(
        cricket::kH264CodecName,
        {{cricket::kH264FmtpProfileLevelId, *profile_string},
        {cricket::kH264FmtpLevelAsymmetryAllowed, "1"},
        {cricket::kH264FmtpPacketizationMode, packetization_mode}
        });
  }

  static bool IsFormatSupported(const std::vector<webrtc::SdpVideoFormat>& supported_formats,
                                    const webrtc::SdpVideoFormat& format) {

    for (const webrtc::SdpVideoFormat& supported_format : supported_formats) {
      if (format.IsSameCodec(supported_format)) {
        return true;
      }
    }
    return false;
  }

  static std::vector<webrtc::SdpVideoFormat> SupportedFormats() {
    std::vector<webrtc::SdpVideoFormat> formats {
      CreateH264Format(webrtc::H264Profile::kProfileBaseline, webrtc::H264Level::kLevel4_1, "1"),
      CreateH264Format(webrtc::H264Profile::kProfileBaseline, webrtc::H264Level::kLevel4_1, "0"),
      CreateH264Format(webrtc::H264Profile::kProfileBaseline, webrtc::H264Level::kLevel4_2, "1"),
      CreateH264Format(webrtc::H264Profile::kProfileBaseline, webrtc::H264Level::kLevel4_2, "0"),

      /// these should be what is "really" supported
      CreateH264Format(webrtc::H264Profile::kProfileHigh, webrtc::H264Level::kLevel4_1, "1"),
      CreateH264Format(webrtc::H264Profile::kProfileHigh, webrtc::H264Level::kLevel4_1, "0"),
      CreateH264Format(webrtc::H264Profile::kProfileHigh, webrtc::H264Level::kLevel4_2, "1"),
      CreateH264Format(webrtc::H264Profile::kProfileHigh, webrtc::H264Level::kLevel4_2, "0")
    };
    return formats;
  }

  static std::unique_ptr<VideoDecoder> CreateDecoder(
      const webrtc::SdpVideoFormat& format) {

    if (!IsFormatSupported(SupportedFormats(), format)) {
      auto param = format.parameters.find(cricket::kH264FmtpProfileLevelId);

      if (param != format.parameters.end()) {
        printf("\nTrying to create decoder for unsupported format: %s %s %s\n",
          format.name.c_str(),
          (*param).first.c_str(),
          (*param).second.c_str());
      }
      else {
        printf("\nTrying to create decoder for unsupported format: %s\n", format.name.c_str());
      }

      return nullptr;
    }
    return std::make_unique<NvPassthroughVideoDecoder>();
  }
};
}  // namespace webrtc

#endif // API_VIDEO_CODECS_VIDEO_DECODER_FACTORY_TEMPLATE_LIBNV_PASSTHROUGH_ADAPTER_H_
