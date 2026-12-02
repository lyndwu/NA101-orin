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

#ifndef MODULES_VIDEO_CODING_CODECS_LIBNV_ENCODER_H_
#define MODULES_VIDEO_CODING_CODECS_LIBNV_ENCODER_H_

#include <memory>
#include <string>
#include <vector>
#include <fstream>

#include "api/video/encoded_image.h"
#include "api/video/video_frame.h"
#include "api/video_codecs/video_encoder.h"
#include "api/video_codecs/vp8_frame_buffer_controller.h"
#include "api/video_codecs/vp8_frame_config.h"
#include "modules/video_coding/include/video_codec_interface.h"
#include "modules/video_coding/utility/framerate_controller_deprecated.h"
#include "rtc_base/experiments/cpu_speed_experiment.h"
#include "rtc_base/experiments/rate_control_settings.h"
#include <linux/videodev2.h>
#include "third_party/libvpx/source/libvpx/vpx/vpx_encoder.h"
#include "api/video/i420_buffer.h"
#include "common_video/h264/h264_bitstream_parser.h"
#include "modules/video_coding/codecs/h264/include/h264.h"
#include "modules/video_coding/utility/quality_scaler.h"
#include "modules/video_coding/codecs/nvidia/include/linux/v4l2_nv_extensions.h"
#include "modules/video_coding/codecs/nvidia/include/nvbufsurface.h"
#include "third_party/openh264/src/codec/api/wels/codec_app_def.h"

#define MAX_PLANES 3

namespace webrtc {

typedef int (*v4l2_ioctl_t) (int , unsigned long int , ...);
typedef int (*v4l2_open_t) (const char *, int, ...);
typedef int (*v4l2_close_t) (int);
/*nvbufsurface APIs*/
typedef int (*Raw2NvBufSurface_t) (unsigned char *, unsigned int, unsigned int, unsigned int, unsigned int, NvBufSurface *);
typedef int (*NvBufSurfaceSyncForDevice_t) (NvBufSurface *, int, int);
typedef int (*NvBufSurfaceFromFd_t) (int, void **);
typedef int (*NvBufSurfaceMap_t) (NvBufSurface *, int, int, NvBufSurfaceMemMapFlags);
typedef int (*NvBufSurfaceUnMap_t) (NvBufSurface *, int, int);

class NvEncoder {
 public:
  static std::unique_ptr<VideoEncoder> Create(const std::string codecName);
};

class NvLibs
{
public:
  static NvLibs* getInstance();

  v4l2_ioctl_t v4l2_ioctl;
  v4l2_open_t v4l2_open;
  v4l2_close_t v4l2_close;
  Raw2NvBufSurface_t Raw2NvBufSurface;
  NvBufSurfaceSyncForDevice_t NvBufSurfaceSyncForDevice;
  NvBufSurfaceFromFd_t NvBufSurfaceFromFd;
  NvBufSurfaceMap_t NvBufSurfaceMap;
  NvBufSurfaceUnMap_t NvBufSurfaceUnMap;

  bool isError() { return error; }

private:
  static NvLibs* _instance;
  bool error;
  void* handle_v4l2;
  void* handle_nvbufsurface;

  NvLibs();

  ~NvLibs();
};

class NvVideoEncoder : public VideoEncoder {
 public:
  NvVideoEncoder();
  explicit NvVideoEncoder(std::string codecName);
  ~NvVideoEncoder() override;

  int Release() override;

  int InitEncode(const VideoCodec* codec_settings,
                 int number_of_cores,
                 size_t max_payload_size) override;

  int Encode(const VideoFrame& input_image,
             const std::vector<VideoFrameType>* frame_types) override;

  int RegisterEncodeCompleteCallback(EncodedImageCallback* callback) override;

  int SetRateAllocation(const VideoBitrateAllocation& bitrate,
                        uint32_t new_framerate);

  void SetRates(const RateControlParameters& parameters) override;

  EncoderInfo GetEncoderInfo() const override;

 private:
  void SetupTemporalLayers(const VideoCodec& codec);
  std::vector<int> m_naluSizes;
  // Get the cpu_speed setting for encoder based on resolution and/or platform.
  int GetCpuSpeed(int width, int height);

  // Determine number of encoder threads to use.
  int NumberOfThreads(int width, int height, int number_of_cores);

  // Call encoder initialize function and set control settings.
  int InitAndSetControlSettings();

  void PopulateCodecSpecific(CodecSpecificInfo* codec_specific,
                             int stream_idx,
                             int encoder_idx,
                             uint32_t timestamp);

  int GetEncodedPartitions(const VideoFrame& input_image, rtc::scoped_refptr<I420BufferInterface> input_image_i420);

  // Set the stream state for stream |stream_idx|.
  void SetStreamState(bool send_stream, int stream_idx);

  uint32_t MaxIntraTarget(uint32_t optimal_buffer_size);

  uint32_t FrameDropThreshold(size_t spatial_idx) const;

  size_t SteadyStateSize(int sid, int tid);

  void SetVBR ();

  const absl::optional<std::vector<CpuSpeedExperiment::Config>>
      experimental_cpu_speed_config_arm_;
  webrtc::H264BitstreamParser h264_bitstream_parser_;
  H264PacketizationMode packetization_mode_;

  EncodedImageCallback* encoded_complete_callback_;
  std::string codecString;
  size_t pics_since_key_;
  bool first_frame_in_picture_;
  bool ss_info_needed_;
  uint8_t num_temporal_layers_;
  uint8_t num_spatial_layers_;
  uint8_t num_active_spatial_layers_;  // Number of actively encoded SLs
  InterLayerPredMode inter_layer_pred_;
  struct RefFrameBuffer {
    RefFrameBuffer(size_t pic_num,
                   size_t spatial_layer_id,
                   size_t temporal_layer_id)
        : pic_num(pic_num),
          spatial_layer_id(spatial_layer_id),
          temporal_layer_id(temporal_layer_id) {}
    RefFrameBuffer() {}

    bool operator==(const RefFrameBuffer& o) {
      return pic_num == o.pic_num && spatial_layer_id == o.spatial_layer_id &&
             temporal_layer_id == o.temporal_layer_id;
    }

    size_t pic_num = 0;
    size_t spatial_layer_id = 0;
    size_t temporal_layer_id = 0;
  };

    typedef struct
    {
        uint32_t width;             /**< Holds the width of the plane in pixels. */
        uint32_t height;            /**< Holds the height of the plane in pixels. */

        uint32_t bytesperpixel;     /**< Holds the bytes used to represent one
                                      pixel in the plane. */
        uint32_t stride;            /**< Holds the stride of the plane in bytes. */
        uint32_t sizeimage;         /**< Holds the size of the plane in bytes. */
    } NvBufferPlaneFormat;

    typedef struct
    {
        NvBufferPlaneFormat fmt;    /**< Holds the format of the plane. */

        unsigned char *data;        /**< Holds a pointer to the plane memory. */
        uint32_t bytesused;         /**< Holds the number of valid bytes in the plane. */

        int fd;                     /**< Holds the file descriptor (FD) of the plane of the
                                      exported buffer, in the case of V4L2 MMAP buffers. */
        uint32_t mem_offset;        /**< Holds the offset of the first valid byte
                                      from the data pointer. */
        uint32_t length;            /**< Holds the size of the buffer in bytes. */
    } NvBufferPlane;

    typedef struct {
        enum v4l2_buf_type buf_type;  /**< Type of the buffer. */
        enum v4l2_memory memory_type; /**< Type of memory associated
                                               with the buffer. */

        uint32_t index;               /**< Holds the buffer index. */

        uint32_t n_planes;            /**< Holds the number of planes in the buffer. */
        NvBufferPlane planes[MAX_PLANES];     /**< Holds the data pointer, plane file
                                                 descriptor (FD), plane format, etc. */
        uint32_t ref_count;             /**< Holds the reference count of the buffer. */
        pthread_mutex_t ref_lock;       /**< Mutex to synchronize increment/
                                             decrement operations of @c ref_count. */

        bool mapped;                    /**< Indicates if the buffer is mapped to
                                             memory. */
        bool allocated;                 /**< Indicates if the buffer is allocated */
    } NvBuffer;

  struct v4l2Planes_{

    const char *plane_name; /**< A pointer to the name of the plane. Could be "Output Plane" or
                                 "Capture Plane". Used only for debug logs. */
    enum v4l2_buf_type buf_type; /**< Speciifes the type of the stream. */

    bool blocking;  /**< Specifies whether the V4l2 element is opened with
                         blocking mode. */

    uint32_t num_buffers;   /**< Holds the number of buffers returned by \c VIDIOC_REQBUFS
                                 IOCTL. */
    NvBuffer **buffers;     /**< A pointer to an array of NvBuffer object pointers. This array is
                                 allocated and initialized in #reqbufs. */

    uint8_t n_planes;       /**< Specifies the number of planes in the buffers. */
    NvBufferPlaneFormat planefmts[MAX_PLANES];
                            /**< Format of the buffer planes. This must be
                                 initialized before calling #reqbufs since this
                                 is required by the \c %NvBuffer constructor. */

    enum v4l2_memory memory_type; /**< Specifies the V4l2 memory type of the buffers. */

    uint32_t num_queued_buffers;  /**< Holds the number of buffers currently queued on the
                                       plane. */
    uint32_t total_queued_buffers;  /**< Holds the total number of buffers queued on the
                                         plane. */
    uint32_t total_dequeued_buffers;  /**< Holds the total number of buffers dequeued from
                                           the plane. */
    uint32_t pixfmt; /**< Holds the pixfmt of the plane. */

    bool streamon;  /**< Specifies whether the plane is streaming. */
 /**< Specifies the callback method used by the DQ Thread. */
    pthread_mutex_t plane_lock; /**< Mutex lock used along with #plane_cond. */
    pthread_cond_t plane_cond; /**< Plane condition that application can wait on
                                    to receive notifications from
                                    #qBuffer/#dqBuffer. */

    void *dqThread_data;    /**< Application supplied pointer provided */
  };

  std::map<size_t, RefFrameBuffer> ref_buf_;
  VideoCodec codec_;
  bool inited_;
  int64_t timestamp_;
  uint32_t buffer_number_;
  bool released_;
  int qp_max_;
  int cpu_speed_default_;
  int number_of_cores_;
  int flags;
  int encoder_fd;
  uint32_t rc_max_intra_target_;
  std::vector<bool> key_frame_request_;
  std::vector<bool> send_stream_;
  std::vector<int> cpu_speed_;
  std::vector<EncodedImage> encoded_images_;
  struct v4l2Planes_ *capturePlane;
  struct v4l2Planes_ *outputPlane;

  //Initialize V4L2 planes
  void InitPlane(struct v4l2Planes_ *currentPlane);
    int setOutputPlaneFormat(uint32_t pixfmt, uint32_t width,
        uint32_t height);

  int setCapturePlaneFormat(uint32_t pixfmt, uint32_t width,
        uint32_t height, uint32_t sizeimage);

  int reqbufs(struct v4l2Planes_ * currentPlane, uint32_t num);

  int queryBuffer(struct v4l2Planes_ * currentPlane, uint32_t i);

  int exportBuffer(struct v4l2Planes_ * currentPlane, uint32_t i);

  int setupPlane(struct v4l2Planes_ * currentPlane, enum v4l2_memory mem_type,
        uint32_t num_buffers, bool map, bool allocate);

  int subscribeEvent(uint32_t type, uint32_t id, uint32_t flags);

  int setStreamStatus(struct v4l2Planes_ * currentPlane, bool status);

  int qBuffer(struct v4l2Planes_ * currentPlane, struct v4l2_buffer &v4l2_buf,
        NvBuffer * shared_buffer);

  int dqBuffer(struct v4l2Planes_ * currentPlane, struct v4l2_buffer &v4l2_buf,
      NvBuffer ** buffer, NvBuffer ** shared_buffer, uint32_t num_retries);

  int fill_buffer_plane_format(uint32_t *num_planes, NvBufferPlaneFormat *planefmts,
      uint32_t width, uint32_t height, uint32_t raw_pixfmt);

  int mapBuffers(NvBuffer *currentBuffer);

  void unmapBuffers(NvBuffer *currentBuffer);

  void InitNvBuffer(NvBuffer *currentBuffer, enum v4l2_buf_type buf_type,
      enum v4l2_memory memory_type, uint32_t n_planes,
      NvBufferPlaneFormat * fmt, uint32_t index);

  // Variable frame-rate screencast related fields and methods.
  const struct VariableFramerateExperiment {
    bool enabled = false;
    // Framerate is limited to this value in steady state.
    float framerate_limit = 5.0;
    // This qp or below is considered a steady state.
    int steady_state_qp = 15;
    // Frames of at least this percentage below ideal for configured bitrate are
    // considered in a steady state.
    int steady_state_undershoot_percentage = 30;
  } variable_framerate_experiment_;
  static VariableFramerateExperiment ParseVariableFramerateConfig(
      std::string group_name);
  int num_steady_state_frames_;
};

}  // namespace webrtc

#endif  // MODULES_VIDEO_CODING_CODECS_LIBNV_ENCODER_H_
