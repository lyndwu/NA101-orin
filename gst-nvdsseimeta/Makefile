################################################################################
# SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: BSD-3-Clause
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met:
#
# 1. Redistributions of source code must retain the above copyright notice, this
# list of conditions and the following disclaimer.
#
# 2. Redistributions in binary form must reproduce the above copyright notice,
# this list of conditions and the following disclaimer in the documentation
# and/or other materials provided with the distribution.
#
# 3. Neither the name of the copyright holder nor the names of its
# contributors may be used to endorse or promote products derived from
# this software without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
# AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
# DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
# SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
# CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
# OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
# OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
#
################################################################################

CC := g++
SO_NAME := libgstnvdsseimeta.so
OUT_DIR ?= .
INSTALL_DIR ?= /usr/lib/x86_64-linux-gnu/
TARGET_NAME := $(OUT_DIR)/$(SO_NAME)
SRCS := gstnvdsseimeta.cpp
OBJS :=  $(SRCS:%.cpp=$(OUT_DIR)/%.o)

ifdef CUDA_VER
CUDA_PATH := /usr/local/cuda-$(CUDA_VER)/
else
CUDA_PATH := /usr/local/cuda/
endif
INC_PATHS += -I$(CUDA_PATH)/include/

LIBS := -L$(OUT_DIR)/ -L$(CUDA_PATH)/lib64 -lcudart
CFLAGS := -fPIC
LDFLAGS := -shared

CFLAGS += `pkg-config --cflags gstreamer-1.0`
$(OUT_DIR)/%.o: %.cpp
	@echo "Compiling: $<"
	$(CC) $(INC_PATHS) $(CFLAGS) -c $< -o $@

$(TARGET_NAME): $(OBJS)
	@echo "Linking: $@"
	$(CC) -o $@ $(OBJS) $(LIBS) $(LDFLAGS)

clean:
	rm -rf $(OBJS) $(TARGET_NAME)

install: $(TARGET_NAME)
	install -Dvt $(INSTALL_DIR) $(TARGET_NAME)

all: $(TARGET_NAME)
