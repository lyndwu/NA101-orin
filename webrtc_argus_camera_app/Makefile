# SPDX-FileCopyrightText: Copyright (c) 2024-2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: MIT
#
# Permission is hereby granted, free of charge, to any person obtaining a
# copy of this software and associated documentation files (the "Software"),
# to deal in the Software without restriction, including without limitation
# the rights to use, copy, modify, merge, publish, distribute, sublicense,
# and/or sell copies of the Software, and to permit persons to whom the
# Software is furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
# THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
# FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
# DEALINGS IN THE SOFTWARE.

TOP := $(abspath $(lastword $(MAKEFILE_LIST))/..)

arch = aarch64

SYSROOT = $(JETSON_ROOTFS)

CXX :=$(CROSS_COMPILE)$(CXX)

APP := launch_nvwebrtc

RELEASE_VERSION = v1.0

SRCS := \
	src/apis/server.cpp \
	src/utilities/logger.cpp \
	src/utilities/utils.cpp \
	src/utilities/event_loop.cpp \
	src/utilities/cmdline_parser.cpp \
	src/utilities/stats.cpp \
	src/media_server/http_server/HttpServerRequestHandler.cpp \
	src/media_server/webrtc_streamer/PeerConnectionManager.cpp \
	src/media_server/webrtc_streamer/PeerConnection.cpp \
	src/media_server/webrtc_streamer/WebrtcCallbacks.cpp \
	src/media_server/webrtc_streamer/libnv_encoder.cpp \
	src/media_server/webrtc_streamer/nvvideoencoder.cpp \
	src/media_server/webrtc_streamer/videowebRTCsender.cpp \
	src/media_server/media_pipelines/data_source.cpp \
	src/utilities/fps_display.cpp

OBJS := $(SRCS:.cpp=.o)
OBJS += src/apis/Main.o
PREBUILT_DIR=prebuilts/$(arch)/
CPPFLAGS := -std=c++17 -fPIC -pthread -DHAVE_JPEG -DWEBRTC_POSIX -DHAVE_TARGET_NV -DWEBRTC_USE_H264 -Wno-attributes \
	-DSAMPLE_RELEASE_VERSION="\"$(RELEASE_VERSION)\"" \
	-DARCH="\"$(arch)\"" \
	-I ./3rdparty/civetweb_headers_v1.16 \
	-I ./3rdparty/webrtc_headers_2023-06-23/src/ \
	-I ./3rdparty/webrtc_headers_2023-06-23/src/third_party/abseil-cpp \
	-I ./3rdparty/webrtc_headers_2023-06-23/src/third_party/jsoncpp/source/include \
	-I ./3rdparty/webrtc_headers_2023-06-23/src/third_party/jsoncpp/generated \
	-I ./3rdparty/webrtc_headers_2023-06-23/src/third_party/libyuv/include \
	-I ./include/ \
	-I ./src/ \
	-I ./src/utilities/ \
	-I ./src/apis \
	-I ${SYSROOT}/usr/include/libxml2 \
	-I $(SYSROOT)/usr/include/gstreamer-1.0 \
	-I $(SYSROOT)/usr/include/glib-2.0/ \
	-I $(SYSROOT)/usr/include/glib-2.0/include \
	-I $(SYSROOT)/usr/lib/$(arch)-linux-gnu/glib-2.0/include \
	-I src/media_server/webrtc_streamer/inc \
	-I src/media_server/http_server \
	-I src/media_server/media_pipelines \
	-O3 -Werror -Wall -Wno-error=varargs

LDFLAGS := -L$(PREBUILT_DIR) -ljsoncpp -luuid\
	-Wl,--disable-new-dtags,-rpath=$(PREBUILT_DIR) -lcivetweb -lwebrtc -ldl -pthread -rdynamic\
	-lglib-2.0 -lgstreamer-1.0 -lgstvideo-1.0 -lgstpbutils-1.0 -lgobject-2.0 -lgstapp-1.0

.EXPORT_ALL_VARIABLES:

# Check if /dev/nvidia0 exists and set T26X_PLATFORM accordingly
ifneq ($(wildcard /dev/nvidia0),)
CPPFLAGS += -DT26X_PLATFORM
endif

CPPFLAGS += --sysroot=$(JETSON_ROOTFS)

all: $(APP)

# "arm64" cross-compiles the sources
arm64: all

debug: CPPFLAGS += -D DEBUG -g
debug: $(APP)

release: CPPFLAGS += -D RELEASE
release: $(APP)

release_package: release package
ifeq ($(MAKECMDGOALS), release_package)
ifeq ($(PROJECT), )
$(error "PROJECT is not set. Run 'PROJECT=<project> make release_package', exiting.")
endif
endif

%.o: %.cpp %.d
	@echo "Compiling: $<"
	$(CXX) $(DEPFLAGS) $(CPPFLAGS) $(GSOAP_CFLAGS) -c $< -o $@

$(APP): $(OBJS)
	@echo "Linking: $@"
	$(CXX) -o $@ $(OBJS) $(CPPFLAGS)  $(LDFLAGS)

include $(TOP)/Makefile.dep
clean:
	$(AT)rm -rf $(APP) $(OBJS)

.PHONY: all clean
