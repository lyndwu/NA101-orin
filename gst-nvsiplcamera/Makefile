###############################################################################
#
# SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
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
# Makefile for gst-nvsiplcamera plugin
#
###############################################################################

SO_NAME := libgstnvsiplsrc.so

CC := g++

# Installation directories
GST_INSTALL_DIR ?= /usr/lib/aarch64-linux-gnu/gstreamer-1.0/
LIB_INSTALL_DIR ?= /usr/lib/aarch64-linux-gnu/tegra/

# Source files for the SIPL GStreamer plugin
SRCS := \
	gstnvsiplplugin.cpp \
	NvSiplCameraInterface.cpp \
	NvNvSciBufHelper.cpp \
	NvSiplCoEUtils.cpp \
	gstnvsipl_queue.cpp

OBJS := $(SRCS:.cpp=.o)

# SIPL installation path detection
# NOTE: jetson_sipl_api.tbz2 installation is a prerequisite for compiling this plugin.
# The jetson_sipl_api.tbz2 package should be extracted to provide the SIPL headers and libraries.
# SIPL_ROOT can be overridden via command line: make SIPL_ROOT=/path/to/sipl
ifeq ($(SIPL_ROOT),)
    SIPL_ROOT := $(shell if [ -d "/usr/src/jetson_sipl_api" ]; then echo "/usr/src/jetson_sipl_api"; else find /usr -name "jetson_sipl_api" -type d 2>/dev/null | head -1; fi)
    ifeq ($(SIPL_ROOT),)
        SIPL_ROOT := /usr/src/jetson_sipl_api/
    endif
endif

# Include paths
INCLUDES += -I./
INCLUDES += -I../

# SIPL-specific include paths
INCLUDES += \
	-I"$(SIPL_ROOT)/sipl/include" \
	-I"$(SIPL_ROOT)/sipl/include/query/include" \
	-I"$(SIPL_ROOT)/sipl/include/nvsci"

# Jetson Multimedia API includes
INCLUDES += -I/usr/src/jetson_multimedia_api/include/

# GStreamer and system includes
PKGS := gstreamer-1.0 \
	gstreamer-base-1.0 \
	gstreamer-video-1.0 \
	gstreamer-allocators-1.0 \
	glib-2.0

# Compilation flags
CFLAGS := -fPIC

# Use C++17 with exceptions and RTTI (required for SIPL)
CFLAGS += -std=c++17 -fexceptions -frtti

# Add GStreamer flags
CFLAGS += `pkg-config --cflags $(PKGS)`

# Warning flags
CFLAGS += -Wall -Wextra

# Optimization and debug flags
ifdef DEBUG
    CFLAGS += -g -O0 -DDEBUG
else
    CFLAGS += -O2 -DNDEBUG
endif

# Linker flags
LDFLAGS = -Wl,--no-undefined -L$(LIB_INSTALL_DIR) -Wl,-rpath,$(LIB_INSTALL_DIR)

# SIPL and NvSci libraries
LIBS := \
	-lnvsipl \
	-lnvsipl_query \
	-lnvscibuf \
	-lnvscisync \
	-lnvbufsurface_nvsci \
	-lnvbufsurface \
	-lnvbufsurftransform \
	-lpthread

# Add library path for SIPL UDDF libraries
LDFLAGS += -L/usr/lib/nvsipl_uddf

# GStreamer libraries
LIBS += `pkg-config --libs $(PKGS)`

# Default target
all: $(SO_NAME)

# Show configuration
config:
	@echo "=== SIPL GStreamer Plugin Build Configuration ==="
	@echo "SIPL_ROOT: $(SIPL_ROOT)"
	@echo "SO_NAME: $(SO_NAME)"
	@echo "GST_INSTALL_DIR: $(GST_INSTALL_DIR)"
	@echo "LIB_INSTALL_DIR: $(LIB_INSTALL_DIR)"
	@echo "CC: $(CC)"
	@echo "SRCS: $(SRCS)"
	@echo "CFLAGS: $(CFLAGS)"
	@echo "LDFLAGS: $(LDFLAGS)"
	@echo "LIBS: $(LIBS)"
	@echo "==============================================="

# Check if SIPL is installed
check-sipl:
	@echo "Checking SIPL installation..."
	@if [ ! -d "$(SIPL_ROOT)" ]; then \
		echo "ERROR: SIPL not found at $(SIPL_ROOT)"; \
		echo "Please install jetson_sipl_api.tbz2 or set SIPL_ROOT=/path/to/sipl"; \
		exit 1; \
	fi
	@if [ ! -f "$(SIPL_ROOT)/sipl/include/NvSIPLCamera.hpp" ]; then \
		echo "ERROR: SIPL headers not found in $(SIPL_ROOT)"; \
		echo "Please check SIPL installation"; \
		exit 1; \
	fi
	@echo "SIPL found at: $(SIPL_ROOT)"

# Compilation rule for object files
%.o: %.cpp
	@echo "Compiling: $<"
	$(CC) -c $< $(CFLAGS) $(INCLUDES) -o $@

# Link the shared library
$(SO_NAME): check-sipl $(OBJS)
	@echo "Linking: $@"
	$(CC) -shared -o $(SO_NAME) $(OBJS) $(LIBS) $(LDFLAGS)
	@echo "Successfully built: $(SO_NAME)"

# Install the plugin
.PHONY: install
install: $(SO_NAME)
	@echo "Installing $(SO_NAME) to $(GST_INSTALL_DIR)"
	sudo mkdir -p $(GST_INSTALL_DIR)
	sudo cp -vp $(SO_NAME) $(GST_INSTALL_DIR)
	@echo "Installation complete. Plugin installed at: $(GST_INSTALL_DIR)$(SO_NAME)"
	@echo ""
	@echo "To verify installation, run:"
	@echo "  gst-inspect-1.0 nvsiplsrc"

# Uninstall the plugin
.PHONY: uninstall
uninstall:
	@echo "Uninstalling $(SO_NAME) from $(GST_INSTALL_DIR)"
	sudo rm -f $(GST_INSTALL_DIR)$(SO_NAME)
	@echo "Uninstallation complete."

# Clean build artifacts
.PHONY: clean
clean:
	@echo "Cleaning build artifacts..."
	rm -rf $(OBJS) $(SO_NAME)
	@echo "Clean complete."

# Clean and rebuild
.PHONY: rebuild
rebuild: clean all

# Development helpers
.PHONY: debug
debug:
	$(MAKE) DEBUG=1

# Test the plugin after build
.PHONY: test
test: $(SO_NAME)
	@echo "Testing plugin registration..."
	GST_PLUGIN_PATH=. gst-inspect-1.0 nvsiplsrc

# Show help
.PHONY: help
help:
	@echo "SIPL GStreamer Plugin Makefile"
	@echo ""
	@echo "Targets:"
	@echo "  all       - Build the plugin (default)"
	@echo "  config    - Show build configuration"
	@echo "  check-sipl- Check SIPL installation"
	@echo "  install   - Install plugin to system GStreamer directory"
	@echo "  uninstall - Remove plugin from system"
	@echo "  clean     - Remove build artifacts"
	@echo "  rebuild   - Clean and rebuild"
	@echo "  debug     - Build with debug symbols"
	@echo "  test      - Test plugin registration"
	@echo "  help      - Show this help message"
	@echo ""
	@echo "Variables:"
	@echo "  SIPL_ROOT=/path/to/sipl    - Override SIPL installation path"
	@echo "  GST_INSTALL_DIR=/path      - Override GStreamer plugin install directory"
	@echo "  LIB_INSTALL_DIR=/path      - Override library install directory"
	@echo "  DEBUG=1                    - Enable debug build"
	@echo ""
	@echo "Examples:"
	@echo "  make                       - Build plugin"
	@echo "  make SIPL_ROOT=/opt/sipl   - Build with custom SIPL path"
	@echo "  make debug install         - Build debug version and install"
	@echo "  make clean rebuild         - Clean rebuild"

.PHONY: all config check-sipl install uninstall clean rebuild debug test help
